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

int voicesFromNorm (double norm)
{
	const int steps = kHarmonyVoicesMax - kHarmonyVoicesMin;
	return kHarmonyVoicesMin
	       + static_cast<int> (std::lround (std::clamp (norm, 0.0, 1.0) * steps));
}

double voicesToNorm (int count)
{
	const int steps = kHarmonyVoicesMax - kHarmonyVoicesMin;
	return static_cast<double> (std::clamp (count, kHarmonyVoicesMin, kHarmonyVoicesMax)
	                            - kHarmonyVoicesMin)
	       / static_cast<double> (steps);
}

int listIndexFromNorm (double norm, int count)
{
	if (count <= 1)
		return 0;
	return static_cast<int> (
	    std::lround (std::clamp (norm, 0.0, 1.0) * static_cast<double> (count - 1)));
}

double listIndexToNorm (int index, int count)
{
	if (count <= 1)
		return 0.0;
	return static_cast<double> (std::clamp (index, 0, count - 1))
	       / static_cast<double> (count - 1);
}

/** Map normalized 0..1 → seconds with log curve (slow end of travel dominates). */
double changeSpeedSecFromNorm (double norm)
{
	const double t = std::clamp (norm, 0.0, 1.0);
	return kChordChangeMinSec
	       * std::pow (kChordChangeMaxSec / kChordChangeMinSec, t);
}

double changeSpeedNormFromSec (double sec)
{
	const double s = std::clamp (sec, kChordChangeMinSec, kChordChangeMaxSec);
	return std::log (s / kChordChangeMinSec) / std::log (kChordChangeMaxSec / kChordChangeMinSec);
}

double followPatternLfoSecFromNorm (double norm)
{
	const double t = std::clamp (norm, 0.0, 1.0);
	return kFollowPatternLfoMinSec
	       * std::pow (kFollowPatternLfoMaxSec / kFollowPatternLfoMinSec, t);
}

double followPatternLfoNormFromSec (double sec)
{
	const double s = std::clamp (sec, kFollowPatternLfoMinSec, kFollowPatternLfoMaxSec);
	return std::log (s / kFollowPatternLfoMinSec)
	       / std::log (kFollowPatternLfoMaxSec / kFollowPatternLfoMinSec);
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
	mF0SmoothN = normFromPlain (kF0SmoothDefaultMs, kF0SmoothMinMs, kF0SmoothMaxMs);
	mHarmonyVoicesN = voicesToNorm (kHarmonyVoicesDefault);
	mChordChangeSpeedN = changeSpeedNormFromSec (kChordChangeDefaultSec);
	mQuantizeModeN = listIndexToNorm (kQuantizeModeDefault, kQuantizeModeCount);
	mWaveformModeN = listIndexToNorm (kWaveformModeDefault, kWaveformModeCount);
	mOutMinN = normFromPlain (kOutMinDefaultHz, kOutMinMinHz, kOutMinMaxHz);
	mOutMaxN = normFromPlain (kOutMaxDefaultHz, kOutMaxMinHz, kOutMaxMaxHz);
	mFollowPatternLfoN = followPatternLfoNormFromSec (kFollowPatternLfoDefaultSec);

	for (int i = 0; i < kChordPatternCount; ++i)
		mChordEnabled[i] = (kDefaultChordMask & (1 << i)) != 0;
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::initialize (FUnknown* context)
{
	tresult result = AudioEffect::initialize (context);
	if (result != kResultOk)
		return result;

	addAudioInput (STR16 ("Stereo In"), Vst::SpeakerArr::kStereo);
	addAudioOutput (STR16 ("Stereo Out"), Vst::SpeakerArr::kStereo);
	// Event bus: 16 MIDI channels; Ardour maps this to one track MIDI port.
	// kDefaultActive so hosts enable it without an extra pin-activation step.
	addEventOutput (STR16 ("Harmony MIDI"), 16, Vst::kMain, Vst::BusInfo::kDefaultActive);
	return kResultOk;
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::setActive (TBool state)
{
	if (state)
	{
		mEngine.prepare (processSetup.sampleRate, kRingBufferSeconds);
		mHarmony.prepare (processSetup.sampleRate);
		mAnalysis.prepare (processSetup.sampleRate);
		applyEngineParams ();
		applyAnalysisParams ();
		applyHarmonyParams ();
		mWetL.clear ();
		mWetR.clear ();
		mHarmL.clear ();
		mHarmR.clear ();
		mMonoScratch.clear ();
		mDisplay.working () = {};
	}
	else
	{
		mEngine.reset ();
		mHarmony.reset ();
		mAnalysis.reset ();
		mMidiOut.reset ();
	}
	return AudioEffect::setActive (state);
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::setupProcessing (Vst::ProcessSetup& newSetup)
{
	tresult result = AudioEffect::setupProcessing (newSetup);
	mEngine.prepare (newSetup.sampleRate, kRingBufferSeconds);
	mHarmony.prepare (newSetup.sampleRate);
	mAnalysis.prepare (newSetup.sampleRate);
	applyEngineParams ();
	applyAnalysisParams ();
	applyHarmonyParams ();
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
	    static_cast<float> (plainFromNorm (mF0HighN, kF0HighMinHz, kF0HighMaxHz)), mFreezeOnGate,
	    static_cast<float> (plainFromNorm (mF0SmoothN, kF0SmoothMinMs, kF0SmoothMaxMs)));
}

//------------------------------------------------------------------------
uint32_t Processor::chordMaskFromParams () const
{
	uint32_t mask = 0;
	for (int i = 0; i < kChordPatternCount; ++i)
		if (mChordEnabled[i])
			mask |= (1u << i);
	return mask;
}

//------------------------------------------------------------------------
void Processor::applyHarmonyParams ()
{
	mHarmony.setParams (
	    voicesFromNorm (mHarmonyVoicesN),
	    static_cast<float> (changeSpeedSecFromNorm (mChordChangeSpeedN)),
	    static_cast<QuantizeMode> (listIndexFromNorm (mQuantizeModeN, kQuantizeModeCount)),
	    static_cast<WaveformMode> (listIndexFromNorm (mWaveformModeN, kWaveformModeCount)),
	    chordMaskFromParams (),
	    static_cast<float> (plainFromNorm (mOutMinN, kOutMinMinHz, kOutMinMaxHz)),
	    static_cast<float> (plainFromNorm (mOutMaxN, kOutMaxMinHz, kOutMaxMaxHz)),
	    static_cast<float> (followPatternLfoSecFromNorm (mFollowPatternLfoN)), mFreezeHarmony);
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
						case kHarmonyMixId: mHarmonyMix = value; break;
						case kOutMinId: mOutMinN = value; break;
						case kOutMaxId: mOutMaxN = value; break;
						case kFollowPatternLfoId: mFollowPatternLfoN = value; break;
						case kFreezeHarmonyId: mFreezeHarmony = value > 0.5; break;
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
						case kF0SmoothId: mF0SmoothN = value; analysisChanged = true; break;
						case kHarmonyVoicesId: mHarmonyVoicesN = value; break;
						case kChordChangeSpeedId:
							mChordChangeSpeedN = value;
							break;
						case kQuantizeModeId: mQuantizeModeN = value; break;
						case kWaveformModeId: mWaveformModeN = value; break;
						case kChordSus4Id:
							mChordEnabled[kChordSus4] = value > 0.5;
							break;
						case kChordAdd9Id:
							mChordEnabled[kChordAdd9] = value > 0.5;
							break;
						case kChordAdd2Id:
							mChordEnabled[kChordAdd2] = value > 0.5;
							break;
						case kChord11Id:
							mChordEnabled[kChord11] = value > 0.5;
							break;
						case kChordDimId:
							mChordEnabled[kChordDim] = value > 0.5;
							break;
						case kChordMajId:
							mChordEnabled[kChordMaj] = value > 0.5;
							break;
						case kChordMinId:
							mChordEnabled[kChordMin] = value > 0.5;
							break;
						case kChordSus7Id:
							mChordEnabled[kChordSus7] = value > 0.5;
							break;
						case kChordAugId:
							mChordEnabled[kChordAug] = value > 0.5;
							break;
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
	// Always push harmony params so Voices / Speed stay in sync even if a host
	// drops a change notification.
	applyHarmonyParams ();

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
		mHarmL.resize (static_cast<size_t> (n));
		mHarmR.resize (static_cast<size_t> (n));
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
	mEngine.setWetScale (1.f); // texture level handled by Texture Mix below
	mEngine.process (inL, inR, mWetL.data (), mWetR.data (), n);

	// Gate ducks audio bed. MIDI mode keeps voicing alive unless applause is hard-on
	// (so a silent MIDI path is almost certainly an Ardour routing problem).
	const bool gated = mAnalysis.gate () > 0.3f;
	const bool allowHarmony =
	    mHarmony.midiMode ()
	        ? (mAnalysis.gate () < 0.85f)
	        : (!gated && mAnalysis.tonality () > mAnalysis.tonalityThresh () * 0.35f);
	mHarmony.setAnalysis (mAnalysis.f0Hz (), mAnalysis.peakHz (), mAnalysis.peakCount (),
	                      allowHarmony);
	mHarmony.process (mHarmL.data (), mHarmR.data (), n);

	// MIDI out when Wave = midi (internal oscillators already silent).
	mMidiOut.process (data.outputEvents, mHarmony, mBypass);

	const float gateScale = mAnalysis.wetScale ();
	const float texMix = mBypass ? 0.f : static_cast<float> (mMix);
	const float harmMix =
	    (mBypass || mHarmony.midiMode ()) ? 0.f : static_cast<float> (mHarmonyMix);

	if (++mDisplayPublishCounter >= 2)
	{
		mDisplayPublishCounter = 0;
		publishDisplaySnapshot ();
	}

	for (int32 s = 0; s < n; ++s)
	{
		const float dL = inL[s];
		const float dR = inR ? inR[s] : dL;
		const float tL = mWetL[static_cast<size_t> (s)] * texMix * gateScale;
		const float tR = mWetR[static_cast<size_t> (s)] * texMix * gateScale;
		const float hL = mHarmL[static_cast<size_t> (s)] * harmMix * gateScale;
		const float hR = mHarmR[static_cast<size_t> (s)] * harmMix * gateScale;
		outL[s] = dL * (1.f - texMix) + tL + hL;
		if (outR)
			outR[s] = dR * (1.f - texMix) + tR + hR;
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

	float voicesN = static_cast<float> (voicesToNorm (kHarmonyVoicesDefault));
	float speedN = static_cast<float> (changeSpeedNormFromSec (kChordChangeDefaultSec));
	float quantN = static_cast<float> (listIndexToNorm (kQuantizeModeDefault, kQuantizeModeCount));
	float waveN = static_cast<float> (listIndexToNorm (kWaveformModeDefault, kWaveformModeCount));
	int32 chordMask = kDefaultChordMask;
	float harmonyMix = static_cast<float> (kHarmonyMixDefault);
	float outMinN = static_cast<float> (normFromPlain (kOutMinDefaultHz, kOutMinMinHz, kOutMinMaxHz));
	float outMaxN = static_cast<float> (normFromPlain (kOutMaxDefaultHz, kOutMaxMinHz, kOutMaxMaxHz));
	float f0SmoothN =
	    static_cast<float> (normFromPlain (kF0SmoothDefaultMs, kF0SmoothMinMs, kF0SmoothMaxMs));
	float lfoN = static_cast<float> (followPatternLfoNormFromSec (kFollowPatternLfoDefaultSec));
	int32 freezeHarm = 0;
	if (streamer.readFloat (voicesN))
	{
		streamer.readFloat (speedN);
		streamer.readFloat (quantN);
		streamer.readFloat (waveN);
		streamer.readInt32 (chordMask);
		streamer.readFloat (harmonyMix);
		streamer.readFloat (outMinN);
		streamer.readFloat (outMaxN);
		streamer.readFloat (f0SmoothN);
		streamer.readFloat (lfoN);
		streamer.readInt32 (freezeHarm);
		mHarmonyVoicesN = voicesN;
		mChordChangeSpeedN = speedN;
		mQuantizeModeN = quantN;
		mWaveformModeN = waveN;
		mHarmonyMix = harmonyMix;
		mOutMinN = outMinN;
		mOutMaxN = outMaxN;
		mF0SmoothN = f0SmoothN;
		mFollowPatternLfoN = lfoN;
		mFreezeHarmony = freezeHarm != 0;
		for (int i = 0; i < kChordPatternCount; ++i)
			mChordEnabled[i] = (chordMask & (1 << i)) != 0;
	}

	applyEngineParams ();
	applyAnalysisParams ();
	applyHarmonyParams ();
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
	streamer.writeFloat (static_cast<float> (mHarmonyVoicesN));
	streamer.writeFloat (static_cast<float> (mChordChangeSpeedN));
	streamer.writeFloat (static_cast<float> (mQuantizeModeN));
	streamer.writeFloat (static_cast<float> (mWaveformModeN));
	streamer.writeInt32 (static_cast<int32> (chordMaskFromParams ()));
	streamer.writeFloat (static_cast<float> (mHarmonyMix));
	streamer.writeFloat (static_cast<float> (mOutMinN));
	streamer.writeFloat (static_cast<float> (mOutMaxN));
	streamer.writeFloat (static_cast<float> (mF0SmoothN));
	streamer.writeFloat (static_cast<float> (mFollowPatternLfoN));
	streamer.writeInt32 (mFreezeHarmony ? 1 : 0);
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
	work.outMinHz = mHarmony.outMinHz ();
	work.outMaxHz = mHarmony.outMaxHz ();
	work.chordPattern = mHarmony.currentChord ();
	work.followPatternBlend = mHarmony.followPatternBlend ();
	work.freezeHarmony = mHarmony.freezeHarmony ();
	work.midiMode = mHarmony.midiMode ();
	work.voiceCount = mHarmony.voiceCount ();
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
