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
	mF0LowN = normFromPlain (kF0LowDefaultHz, kF0LowMinHz, kF0LowMaxHz);
	mF0HighN = normFromPlain (kF0HighDefaultHz, kF0HighMinHz, kF0HighMaxHz);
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
		mAnalysis.prepare (processSetup.sampleRate);
		applyEngineParams ();
		applyAnalysisParams ();
		mWetL.clear ();
		mWetR.clear ();
		mMonoScratch.clear ();
		mDisplay.working () = {};
	}
	else
	{
		mEngine.reset ();
		mAnalysis.reset ();
	}
	return AudioEffect::setActive (state);
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::setupProcessing (Vst::ProcessSetup& newSetup)
{
	tresult result = AudioEffect::setupProcessing (newSetup);
	mEngine.prepare (newSetup.sampleRate, kRingBufferSeconds);
	mAnalysis.prepare (newSetup.sampleRate);
	applyEngineParams ();
	applyAnalysisParams ();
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
void Processor::applyAnalysisParams ()
{
	mAnalysis.setParams (
	    static_cast<float> (mTonalityThresh), static_cast<float> (mGateSens),
	    static_cast<float> (plainFromNorm (mF0LowN, kF0LowMinHz, kF0LowMaxHz)),
	    static_cast<float> (plainFromNorm (mF0HighN, kF0HighMinHz, kF0HighMaxHz)), mFreezeOnGate);
}

//------------------------------------------------------------------------
void Processor::pushOutputMeters (Vst::ProcessData& data)
{
	if (!data.outputParameterChanges)
		return;

	auto push = [&] (Vst::ParamID id, Vst::ParamValue v) {
		int32 index = 0;
		if (auto* q = data.outputParameterChanges->addParameterData (id, index))
		{
			int32 pointIndex = 0;
			q->addPoint (0, std::clamp (v, 0.0, 1.0), pointIndex);
		}
	};

	push (kTonalityId, mAnalysis.tonality ());
	push (kGateAmountId, mAnalysis.gate ());
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::process (Vst::ProcessData& data)
{
	bool engineChanged = false;
	bool analysisChanged = false;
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
						case kMixId: mMix = value; break;
						case kBypassId: mBypass = (value > 0.5); break;
						case kGrainCountId: mGrainCountN = value; engineChanged = true; break;
						case kGrainSizeId: mGrainSizeN = value; engineChanged = true; break;
						case kDensityId: mDensityN = value; engineChanged = true; break;
						case kPositionId: mPosition = value; engineChanged = true; break;
						case kJitterId: mJitter = value; engineChanged = true; break;
						case kEnvelopeId: mEnvelope = value; engineChanged = true; break;
						case kSmearId: mSmearN = value; engineChanged = true; break;
						case kTonalityThreshId: mTonalityThresh = value; analysisChanged = true; break;
						case kGateSensId: mGateSens = value; analysisChanged = true; break;
						case kFreezeOnGateId: mFreezeOnGate = value > 0.5; analysisChanged = true; break;
						case kF0LowId: mF0LowN = value; analysisChanged = true; break;
						case kF0HighId: mF0HighN = value; analysisChanged = true; break;
						default: break;
					}
				}
			}
		}
	}

	if (engineChanged)
		applyEngineParams ();
	if (analysisChanged)
		applyAnalysisParams ();

	if (data.numInputs == 0 || data.numOutputs == 0 || data.numSamples <= 0)
	{
		pushOutputMeters (data);
		return kResultOk;
	}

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

	if (static_cast<int> (mWetL.size ()) < n)
	{
		mWetL.resize (static_cast<size_t> (n));
		mWetR.resize (static_cast<size_t> (n));
		mMonoScratch.resize (static_cast<size_t> (n));
	}

	for (int32 s = 0; s < n; ++s)
	{
		const float dL = inL[s];
		const float dR = inR ? inR[s] : dL;
		mMonoScratch[static_cast<size_t> (s)] = 0.5f * (dL + dR);
	}

	mAnalysis.process (mMonoScratch.data (), n, mDisplay.working ());
	mEngine.setHarvestEnabled (mAnalysis.shouldHarvest ());
	mEngine.setWetScale (mAnalysis.wetScale ());
	mEngine.process (inL, inR, mWetL.data (), mWetR.data (), n);

	if (++mDisplayPublishCounter >= 2)
	{
		mDisplayPublishCounter = 0;
		publishDisplaySnapshot ();
	}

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
	pushOutputMeters (data);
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

	float tonalityThresh = static_cast<float> (kTonalityThreshDefault);
	float gateSens = static_cast<float> (kGateSensDefault);
	int32 freeze = 1;
	float f0LowN = static_cast<float> (normFromPlain (kF0LowDefaultHz, kF0LowMinHz, kF0LowMaxHz));
	float f0HighN = static_cast<float> (normFromPlain (kF0HighDefaultHz, kF0HighMinHz, kF0HighMaxHz));
	if (streamer.readFloat (tonalityThresh))
	{
		streamer.readFloat (gateSens);
		streamer.readInt32 (freeze);
		streamer.readFloat (f0LowN);
		streamer.readFloat (f0HighN);
		mTonalityThresh = tonalityThresh;
		mGateSens = gateSens;
		mFreezeOnGate = freeze != 0;
		mF0LowN = f0LowN;
		mF0HighN = f0HighN;
	}

	applyEngineParams ();
	applyAnalysisParams ();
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
	streamer.writeFloat (static_cast<float> (mTonalityThresh));
	streamer.writeFloat (static_cast<float> (mGateSens));
	streamer.writeInt32 (mFreezeOnGate ? 1 : 0);
	streamer.writeFloat (static_cast<float> (mF0LowN));
	streamer.writeFloat (static_cast<float> (mF0HighN));
	return kResultOk;
}

//------------------------------------------------------------------------
void Processor::publishDisplaySnapshot ()
{
	DisplaySnapshot& work = mDisplay.working ();
	mEngine.fillDisplaySnapshot (work);
	work.tonality = mAnalysis.tonality ();
	work.gate = mAnalysis.gate ();
	work.f0Hz = mAnalysis.f0Hz ();
	work.flatness = mAnalysis.flatness ();
	mDisplay.publish (work);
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
