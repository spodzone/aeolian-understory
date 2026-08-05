#include "processor.h"
#include "cids.h"
#include "paramids.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstmessage.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdint>

using namespace Steinberg;

namespace AeolianUnderstory {

namespace {

double normFromPlain (double plain, double minV, double maxV)
{
	if (maxV <= minV)
		return 0.0;
	return std::clamp ((plain - minV) / (maxV - minV), 0.0, 1.0);
}

double plainFromNorm (double norm, double minV, double maxV)
{
	return minV + std::clamp (norm, 0.0, 1.0) * (maxV - minV);
}

int grainCountFromNorm (double norm)
{
	const int steps = kGrainCountMax - kGrainCountMin;
	return kGrainCountMin + static_cast<int> (std::lround (std::clamp (norm, 0.0, 1.0) * steps));
}

double grainCountToNorm (int count)
{
	const int steps = kGrainCountMax - kGrainCountMin;
	return static_cast<double> (std::clamp (count, kGrainCountMin, kGrainCountMax) - kGrainCountMin)
	       / static_cast<double> (steps);
}

} // namespace

//------------------------------------------------------------------------
Processor::Processor ()
{
	setControllerClass (kControllerUID);
	mGrainCountN = grainCountToNorm (kGrainCountDefault);
	mGrainSizeN = normFromPlain (kGrainSizeDefaultMs, kGrainSizeMinMs, kGrainSizeMaxMs);
	mDensityN = normFromPlain (kDensityDefaultHz, kDensityMinHz, kDensityMaxHz);
	mSmearN = normFromPlain (kSmearDefault, kSmearMin, kSmearMax);
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::initialize (FUnknown* context)
{
	tresult result = AudioEffect::initialize (context);
	if (result != kResultOk)
		return result;

	addAudioInput (STR16 ("Stereo In"), Vst::SpeakerArr::kStereo);
	addAudioOutput (STR16 ("Stereo Out"), Vst::SpeakerArr::kStereo);

	return kResultOk;
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::setActive (TBool state)
{
	if (state)
	{
		mEngine.prepare (processSetup.sampleRate, kRingBufferSeconds);
		applyEngineParams ();
		mWetL.clear ();
		mWetR.clear ();
	}
	else
	{
		mEngine.reset ();
	}
	return AudioEffect::setActive (state);
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::setupProcessing (Vst::ProcessSetup& newSetup)
{
	tresult result = AudioEffect::setupProcessing (newSetup);
	mEngine.prepare (newSetup.sampleRate, kRingBufferSeconds);
	applyEngineParams ();
	return result;
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::canProcessSampleSize (int32 symbolicSampleSize)
{
	if (symbolicSampleSize == Vst::kSample32)
		return kResultTrue;
	return kResultFalse;
}

//------------------------------------------------------------------------
void Processor::applyEngineParams ()
{
	mEngine.setParams (grainCountFromNorm (mGrainCountN),
	                   static_cast<float> (plainFromNorm (mGrainSizeN, kGrainSizeMinMs, kGrainSizeMaxMs)),
	                   static_cast<float> (plainFromNorm (mDensityN, kDensityMinHz, kDensityMaxHz)),
	                   static_cast<float> (mPosition), static_cast<float> (mJitter),
	                   static_cast<float> (mEnvelope),
	                   static_cast<float> (plainFromNorm (mSmearN, kSmearMin, kSmearMax)));
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::process (Vst::ProcessData& data)
{
	bool paramsChanged = false;
	if (data.inputParameterChanges)
	{
		int32 numParamsChanged = data.inputParameterChanges->getParameterCount ();
		for (int32 i = 0; i < numParamsChanged; ++i)
		{
			if (auto* queue = data.inputParameterChanges->getParameterData (i))
			{
				Vst::ParamValue value = 0;
				int32 sampleOffset = 0;
				int32 numPoints = queue->getPointCount ();
				if (numPoints > 0 && queue->getPoint (numPoints - 1, sampleOffset, value) == kResultTrue)
				{
					switch (queue->getParameterId ())
					{
						case kMixId:
							mMix = value;
							break;
						case kBypassId:
							mBypass = (value > 0.5);
							break;
						case kGrainCountId:
							mGrainCountN = value;
							paramsChanged = true;
							break;
						case kGrainSizeId:
							mGrainSizeN = value;
							paramsChanged = true;
							break;
						case kDensityId:
							mDensityN = value;
							paramsChanged = true;
							break;
						case kPositionId:
							mPosition = value;
							paramsChanged = true;
							break;
						case kJitterId:
							mJitter = value;
							paramsChanged = true;
							break;
						case kEnvelopeId:
							mEnvelope = value;
							paramsChanged = true;
							break;
						case kSmearId:
							mSmearN = value;
							paramsChanged = true;
							break;
					}
				}
			}
		}
	}

	if (paramsChanged)
		applyEngineParams ();

	if (data.numInputs == 0 || data.numOutputs == 0 || data.numSamples <= 0)
		return kResultOk;

	Vst::AudioBusBuffers& inBus = data.inputs[0];
	Vst::AudioBusBuffers& outBus = data.outputs[0];
	if (!inBus.channelBuffers32 || !outBus.channelBuffers32)
		return kResultOk;

	const int32 n = data.numSamples;
	float* inL = inBus.numChannels > 0 ? inBus.channelBuffers32[0] : nullptr;
	float* inR = inBus.numChannels > 1 ? inBus.channelBuffers32[1] : inL;
	float* outL = outBus.numChannels > 0 ? outBus.channelBuffers32[0] : nullptr;
	float* outR = outBus.numChannels > 1 ? outBus.channelBuffers32[1] : outL;

	if (!inL || !outL)
		return kResultOk;

	// Keep harvesting into the ring even while bypassed so re-enable isn't empty.
	if (static_cast<int> (mWetL.size ()) < n)
	{
		mWetL.resize (static_cast<size_t> (n));
		mWetR.resize (static_cast<size_t> (n));
	}

	mEngine.process (inL, inR, mWetL.data (), mWetR.data (), n);

	// Publish display data ~every other block to keep UI load light
	if (++mDisplayPublishCounter >= 2)
	{
		mDisplayPublishCounter = 0;
		publishDisplaySnapshot ();
	}

	// Bypass ⇒ full dry (Mix forced to 0). Host Off / Bypass param both use this.
	const float mix = mBypass ? 0.f : static_cast<float> (mMix);
	const float dryGain = 1.f - mix;
	const float wetGain = mix;

	for (int32 s = 0; s < n; ++s)
	{
		const float dL = inL[s];
		const float dR = inR ? inR[s] : dL;
		outL[s] = dL * dryGain + mWetL[static_cast<size_t> (s)] * wetGain;
		if (outR)
			outR[s] = dR * dryGain + mWetR[static_cast<size_t> (s)] * wetGain;
	}

	outBus.silenceFlags = 0;
	return kResultOk;
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::setState (IBStream* state)
{
	if (!state)
		return kResultFalse;

	IBStreamer streamer (state, kLittleEndian);
	float mix = static_cast<float> (kMixDefault);
	int32 bypass = 0;
	if (!streamer.readFloat (mix))
		return kResultFalse;
	if (!streamer.readInt32 (bypass))
		return kResultFalse;

	mMix = mix;
	mBypass = bypass != 0;

	// Optional Milestone 1 block (absent in Milestone 0 states).
	float grainCountN = static_cast<float> (grainCountToNorm (kGrainCountDefault));
	float grainSizeN =
	    static_cast<float> (normFromPlain (kGrainSizeDefaultMs, kGrainSizeMinMs, kGrainSizeMaxMs));
	float densityN =
	    static_cast<float> (normFromPlain (kDensityDefaultHz, kDensityMinHz, kDensityMaxHz));
	float position = static_cast<float> (kPositionDefault);
	float jitter = static_cast<float> (kJitterDefault);
	float envelope = static_cast<float> (kEnvelopeDefault);
	float smearN = static_cast<float> (normFromPlain (kSmearDefault, kSmearMin, kSmearMax));

	if (streamer.readFloat (grainCountN))
	{
		streamer.readFloat (grainSizeN);
		streamer.readFloat (densityN);
		streamer.readFloat (position);
		streamer.readFloat (jitter);
		streamer.readFloat (envelope);
		streamer.readFloat (smearN);

		mGrainCountN = grainCountN;
		mGrainSizeN = grainSizeN;
		mDensityN = densityN;
		mPosition = position;
		mJitter = jitter;
		mEnvelope = envelope;
		mSmearN = smearN;
	}

	applyEngineParams ();
	return kResultOk;
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::getState (IBStream* state)
{
	if (!state)
		return kResultFalse;

	IBStreamer streamer (state, kLittleEndian);
	streamer.writeFloat (static_cast<float> (mMix));
	streamer.writeInt32 (mBypass ? 1 : 0);
	streamer.writeFloat (static_cast<float> (mGrainCountN));
	streamer.writeFloat (static_cast<float> (mGrainSizeN));
	streamer.writeFloat (static_cast<float> (mDensityN));
	streamer.writeFloat (static_cast<float> (mPosition));
	streamer.writeFloat (static_cast<float> (mJitter));
	streamer.writeFloat (static_cast<float> (mEnvelope));
	streamer.writeFloat (static_cast<float> (mSmearN));
	return kResultOk;
}

//------------------------------------------------------------------------
void Processor::publishDisplaySnapshot ()
{
	DisplaySnapshot snap;
	mEngine.fillDisplaySnapshot (snap);
	mDisplay.publish (snap);
}

//------------------------------------------------------------------------
void Processor::sendDisplayBridgeToPeer ()
{
	if (auto msg = owned (allocateMessage ()))
	{
		msg->setMessageID (kMsgDisplayBridge);
		const int64 ptr = static_cast<int64> (reinterpret_cast<intptr_t> (&mDisplay));
		msg->getAttributes ()->setInt ("ptr", ptr);
		sendMessage (msg);
	}
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::connect (Vst::IConnectionPoint* other)
{
	const tresult result = AudioEffect::connect (other);
	if (result == kResultOk)
		sendDisplayBridgeToPeer ();
	return result;
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::notify (Vst::IMessage* message)
{
	if (message && FIDStringsEqual (message->getMessageID (), kMsgRequestDisplayBridge))
	{
		sendDisplayBridgeToPeer ();
		return kResultOk;
	}
	return AudioEffect::notify (message);
}

} // namespace AeolianUnderstory
