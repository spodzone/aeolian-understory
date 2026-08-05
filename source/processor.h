#pragma once

#include "grain_engine.h"
#include "display_bridge.h"
#include "paramids.h"
#include "public.sdk/source/vst/vstaudioeffect.h"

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

	DisplayBridge& displayBridge () { return mDisplay; }

protected:
	void applyEngineParams ();
	void sendDisplayBridgeToPeer ();
	void publishDisplaySnapshot ();

	Steinberg::Vst::ParamValue mMix = kMixDefault;
	bool mBypass = false;

	Steinberg::Vst::ParamValue mGrainCountN = 0;
	Steinberg::Vst::ParamValue mGrainSizeN = 0;
	Steinberg::Vst::ParamValue mDensityN = 0;
	Steinberg::Vst::ParamValue mPosition = kPositionDefault;
	Steinberg::Vst::ParamValue mJitter = kJitterDefault;
	Steinberg::Vst::ParamValue mEnvelope = kEnvelopeDefault;
	Steinberg::Vst::ParamValue mSmearN = 0;

	GrainEngine mEngine;
	DisplayBridge mDisplay;
	std::vector<float> mWetL;
	std::vector<float> mWetR;
	int mDisplayPublishCounter = 0;
};

} // namespace AeolianUnderstory
