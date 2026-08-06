#pragma once

#include "grain_engine.h"
#include "harmony_engine.h"
#include "midi_out.h"
#include "spectral_analyzer.h"
#include "display_bridge.h"
#include "paramids.h"
#include "public.sdk/source/vst/vstaudioeffect.h"

#include <cstdint>
#include <vector>

namespace AeolianUnderstory {

class Processor : public Steinberg::Vst::AudioEffect
{
public:
	Processor ();
	~Processor () SMTG_OVERRIDE = default;

	static Steinberg::FUnknown* createInstance (void* /*context*/)
	{
		return (Steinberg::Vst::IAudioProcessor*)new Processor;
	}

	Steinberg::tresult PLUGIN_API initialize (Steinberg::FUnknown* context) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API setActive (Steinberg::TBool state) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API setupProcessing (Steinberg::Vst::ProcessSetup& newSetup) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API canProcessSampleSize (Steinberg::int32 symbolicSampleSize) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API process (Steinberg::Vst::ProcessData& data) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API setState (Steinberg::IBStream* state) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API getState (Steinberg::IBStream* state) SMTG_OVERRIDE;

	Steinberg::tresult PLUGIN_API connect (Steinberg::Vst::IConnectionPoint* other) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API notify (Steinberg::Vst::IMessage* message) SMTG_OVERRIDE;

protected:
	void applyEngineParams ();
	void applyAnalysisParams ();
	void applyHarmonyParams ();
	void sendDisplayBridgeToPeer ();
	void publishDisplaySnapshot ();
	void pushOutputMeters (Steinberg::Vst::ProcessData& data);
	uint32_t chordMaskFromParams () const;

	Steinberg::Vst::ParamValue mMix = kMixDefault;
	Steinberg::Vst::ParamValue mHarmonyMix = kHarmonyMixDefault;
	bool mBypass = false;

	Steinberg::Vst::ParamValue mGrainCountN = 0;
	Steinberg::Vst::ParamValue mGrainSizeN = 0;
	Steinberg::Vst::ParamValue mDensityN = 0;
	Steinberg::Vst::ParamValue mPosition = kPositionDefault;
	Steinberg::Vst::ParamValue mJitter = kJitterDefault;
	Steinberg::Vst::ParamValue mEnvelope = kEnvelopeDefault;
	Steinberg::Vst::ParamValue mSmearN = 0;

	Steinberg::Vst::ParamValue mTonalityThresh = kTonalityThreshDefault;
	Steinberg::Vst::ParamValue mGateSens = kGateSensDefault;
	bool mFreezeOnGate = true;
	Steinberg::Vst::ParamValue mF0LowN = 0;
	Steinberg::Vst::ParamValue mF0HighN = 0;
	Steinberg::Vst::ParamValue mF0SmoothN = 0;

	Steinberg::Vst::ParamValue mHarmonyVoicesN = 0;
	Steinberg::Vst::ParamValue mChordChangeSpeedN = 0;
	Steinberg::Vst::ParamValue mQuantizeModeN = 0;
	Steinberg::Vst::ParamValue mWaveformModeN = 0;
	Steinberg::Vst::ParamValue mOutMinN = 0;
	Steinberg::Vst::ParamValue mOutMaxN = 0;
	Steinberg::Vst::ParamValue mFollowPatternLfoN = 0;
	bool mFreezeHarmony = false;
	bool mChordEnabled[kChordPatternCount] {};

	GrainEngine mEngine;
	HarmonyEngine mHarmony;
	SpectralAnalyzer mAnalysis;
	MidiOut mMidiOut;
	DisplayBridge mDisplay;
	std::vector<float> mWetL;
	std::vector<float> mWetR;
	std::vector<float> mHarmL;
	std::vector<float> mHarmR;
	std::vector<float> mMonoScratch;
	int mDisplayPublishCounter = 0;
};

} // namespace AeolianUnderstory
