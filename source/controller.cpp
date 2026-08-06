#include "controller.h"
#include "bypass_parameter.h"
#include "paramids.h"
#include "waveform_view.h"
#include "spectrogram_view.h"
#include "harmony_status_view.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstplugview.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

using namespace Steinberg;

namespace AeolianUnderstory {

namespace {

double normFromPlain (double plain, double minV, double maxV)
{
	if (maxV <= minV)
		return 0.0;
	return std::clamp ((plain - minV) / (maxV - minV), 0.0, 1.0);
}

void setUnit (Vst::Parameter* p, Vst::UnitID id)
{
	if (p)
		p->setUnitID (id);
}

} // namespace

//------------------------------------------------------------------------
tresult PLUGIN_API Controller::initialize (FUnknown* context)
{
	tresult result = EditControllerEx1::initialize (context);
	if (result != kResultOk)
		return result;

	Vst::UnitInfo textureUnit {};
	textureUnit.id = kTextureUnitId;
	textureUnit.parentUnitId = Vst::kRootUnitId;
	textureUnit.programListId = Vst::kNoProgramListId;
	UString (textureUnit.name, USTRINGSIZE (textureUnit.name)).assign (STR16 ("Texture"));
	addUnit (new Vst::Unit (textureUnit));

	Vst::UnitInfo harmonyUnit {};
	harmonyUnit.id = kHarmonyUnitId;
	harmonyUnit.parentUnitId = Vst::kRootUnitId;
	harmonyUnit.programListId = Vst::kNoProgramListId;
	UString (harmonyUnit.name, USTRINGSIZE (harmonyUnit.name)).assign (STR16 ("Harmony"));
	addUnit (new Vst::Unit (harmonyUnit));

	parameters.addParameter (new BypassParameter (kBypassId));

	setUnit (parameters.addParameter (STR16 ("Texture Mix"), STR16 ("%"), 0, kMixDefault,
	                                Vst::ParameterInfo::kCanAutomate, kMixId, kTextureUnitId),
	         kTextureUnitId);

	setUnit (parameters.addParameter (new Vst::RangeParameter (
	             STR16 ("Grains"), kGrainCountId, STR16 ("M"),
	             static_cast<Vst::ParamValue> (kGrainCountMin),
	             static_cast<Vst::ParamValue> (kGrainCountMax),
	             static_cast<Vst::ParamValue> (kGrainCountDefault), kGrainCountMax - kGrainCountMin,
	             Vst::ParameterInfo::kCanAutomate, kTextureUnitId)),
	         kTextureUnitId);

	setUnit (parameters.addParameter (new Vst::RangeParameter (
	             STR16 ("Grain Size"), kGrainSizeId, STR16 ("ms"), kGrainSizeMinMs, kGrainSizeMaxMs,
	             kGrainSizeDefaultMs, 0, Vst::ParameterInfo::kCanAutomate, kTextureUnitId)),
	         kTextureUnitId);

	setUnit (parameters.addParameter (new Vst::RangeParameter (
	             STR16 ("Density"), kDensityId, STR16 ("Hz"), kDensityMinHz, kDensityMaxHz,
	             kDensityDefaultHz, 0, Vst::ParameterInfo::kCanAutomate, kTextureUnitId)),
	         kTextureUnitId);

	setUnit (parameters.addParameter (STR16 ("Position"), STR16 ("%"), 0, kPositionDefault,
	                                Vst::ParameterInfo::kCanAutomate, kPositionId, kTextureUnitId),
	         kTextureUnitId);

	setUnit (parameters.addParameter (STR16 ("Jitter"), STR16 ("%"), 0, kJitterDefault,
	                                Vst::ParameterInfo::kCanAutomate, kJitterId, kTextureUnitId),
	         kTextureUnitId);

	setUnit (parameters.addParameter (STR16 ("Envelope"), STR16 ("%"), 0, kEnvelopeDefault,
	                                Vst::ParameterInfo::kCanAutomate, kEnvelopeId, kTextureUnitId),
	         kTextureUnitId);

	setUnit (parameters.addParameter (new Vst::RangeParameter (
	             STR16 ("Smear"), kSmearId, STR16 ("x"), kSmearMin, kSmearMax, kSmearDefault, 0,
	             Vst::ParameterInfo::kCanAutomate, kTextureUnitId)),
	         kTextureUnitId);

	// Harmony / analysis
	setUnit (parameters.addParameter (STR16 ("Tonality"), STR16 ("%"), 0, 0.0,
	                                Vst::ParameterInfo::kIsReadOnly, kTonalityId, kHarmonyUnitId),
	         kHarmonyUnitId);

	setUnit (parameters.addParameter (STR16 ("Gate"), STR16 ("%"), 0, 0.0,
	                                Vst::ParameterInfo::kIsReadOnly, kGateAmountId, kHarmonyUnitId),
	         kHarmonyUnitId);

	setUnit (parameters.addParameter (STR16 ("Tonality Thresh"), STR16 ("%"), 0, kTonalityThreshDefault,
	                                Vst::ParameterInfo::kCanAutomate, kTonalityThreshId,
	                                kHarmonyUnitId),
	         kHarmonyUnitId);

	setUnit (parameters.addParameter (STR16 ("Gate Sens"), STR16 ("%"), 0, kGateSensDefault,
	                                Vst::ParameterInfo::kCanAutomate, kGateSensId, kHarmonyUnitId),
	         kHarmonyUnitId);

	setUnit (parameters.addParameter (STR16 ("Freeze On Gate"), nullptr, 1, 1.0,
	                                Vst::ParameterInfo::kCanAutomate, kFreezeOnGateId,
	                                kHarmonyUnitId),
	         kHarmonyUnitId);

	setUnit (parameters.addParameter (new Vst::RangeParameter (
	             STR16 ("f0 Low"), kF0LowId, STR16 ("Hz"), kF0LowMinHz, kF0LowMaxHz,
	             kF0LowDefaultHz, 0, Vst::ParameterInfo::kCanAutomate, kHarmonyUnitId)),
	         kHarmonyUnitId);

	setUnit (parameters.addParameter (new Vst::RangeParameter (
	             STR16 ("f0 High"), kF0HighId, STR16 ("Hz"), kF0HighMinHz, kF0HighMaxHz,
	             kF0HighDefaultHz, 0, Vst::ParameterInfo::kCanAutomate, kHarmonyUnitId)),
	         kHarmonyUnitId);

	setUnit (parameters.addParameter (new Vst::RangeParameter (
	             STR16 ("Voices"), kHarmonyVoicesId, STR16 ("N"),
	             static_cast<Vst::ParamValue> (kHarmonyVoicesMin),
	             static_cast<Vst::ParamValue> (kHarmonyVoicesMax),
	             static_cast<Vst::ParamValue> (kHarmonyVoicesDefault),
	             kHarmonyVoicesMax - kHarmonyVoicesMin, Vst::ParameterInfo::kCanAutomate,
	             kHarmonyUnitId)),
	         kHarmonyUnitId);

	{
		const double speedDefault =
		    std::log (kChordChangeDefaultSec / kChordChangeMinSec)
		    / std::log (kChordChangeMaxSec / kChordChangeMinSec);
		setUnit (parameters.addParameter (STR16 ("Change Speed"), nullptr, 0, speedDefault,
		                                Vst::ParameterInfo::kCanAutomate, kChordChangeSpeedId,
		                                kHarmonyUnitId),
		         kHarmonyUnitId);
	}

	setUnit (parameters.addParameter (STR16 ("Harmony Mix"), STR16 ("%"), 0, kHarmonyMixDefault,
	                                Vst::ParameterInfo::kCanAutomate, kHarmonyMixId,
	                                kHarmonyUnitId),
	         kHarmonyUnitId);

	setUnit (parameters.addParameter (new Vst::RangeParameter (
	             STR16 ("Out Min"), kOutMinId, STR16 ("Hz"), kOutMinMinHz, kOutMinMaxHz,
	             kOutMinDefaultHz, 0, Vst::ParameterInfo::kCanAutomate, kHarmonyUnitId)),
	         kHarmonyUnitId);

	setUnit (parameters.addParameter (new Vst::RangeParameter (
	             STR16 ("Out Max"), kOutMaxId, STR16 ("Hz"), kOutMaxMinHz, kOutMaxMaxHz,
	             kOutMaxDefaultHz, 0, Vst::ParameterInfo::kCanAutomate, kHarmonyUnitId)),
	         kHarmonyUnitId);

	setUnit (parameters.addParameter (new Vst::RangeParameter (
	             STR16 ("f0 Smooth"), kF0SmoothId, STR16 ("ms"), kF0SmoothMinMs, kF0SmoothMaxMs,
	             kF0SmoothDefaultMs, 0, Vst::ParameterInfo::kCanAutomate, kHarmonyUnitId)),
	         kHarmonyUnitId);

	{
		const double lfoDefault =
		    std::log (kFollowPatternLfoDefaultSec / kFollowPatternLfoMinSec)
		    / std::log (kFollowPatternLfoMaxSec / kFollowPatternLfoMinSec);
		setUnit (parameters.addParameter (STR16 ("Follow↔Pattern LFO"), nullptr, 0, lfoDefault,
		                                Vst::ParameterInfo::kCanAutomate, kFollowPatternLfoId,
		                                kHarmonyUnitId),
		         kHarmonyUnitId);
	}

	setUnit (parameters.addParameter (STR16 ("Freeze Harmony"), nullptr, 1, 0.0,
	                                Vst::ParameterInfo::kCanAutomate, kFreezeHarmonyId,
	                                kHarmonyUnitId),
	         kHarmonyUnitId);

	{
		auto* q = new Vst::StringListParameter (
		    STR16 ("Quantize"), kQuantizeModeId, nullptr,
		    Vst::ParameterInfo::kCanAutomate | Vst::ParameterInfo::kIsList, kHarmonyUnitId);
		q->appendString (STR16 ("none"));
		q->appendString (STR16 ("equal tempered"));
		q->appendString (STR16 ("just"));
		q->appendString (STR16 ("A-432"));
		q->appendString (STR16 ("pythagorean"));
		q->appendString (STR16 ("tertian"));
		q->appendString (STR16 ("schismatic"));
		q->setNormalized (static_cast<Vst::ParamValue> (kQuantizeModeDefault)
		                  / static_cast<Vst::ParamValue> (kQuantizeModeCount - 1));
		setUnit (parameters.addParameter (q), kHarmonyUnitId);
	}

	{
		auto* w = new Vst::StringListParameter (
		    STR16 ("Wave"), kWaveformModeId, nullptr,
		    Vst::ParameterInfo::kCanAutomate | Vst::ParameterInfo::kIsList, kHarmonyUnitId);
		w->appendString (STR16 ("sine"));
		w->appendString (STR16 ("square"));
		w->appendString (STR16 ("sawtooth"));
		w->appendString (STR16 ("midi"));
		w->setNormalized (0.0);
		setUnit (parameters.addParameter (w), kHarmonyUnitId);
	}

	auto addChord = [&] (const Vst::TChar* title, Vst::ParamID id, bool on) {
		setUnit (parameters.addParameter (title, nullptr, 1, on ? 1.0 : 0.0,
		                                Vst::ParameterInfo::kCanAutomate, id, kHarmonyUnitId),
		         kHarmonyUnitId);
	};
	addChord (STR16 ("sus4"), kChordSus4Id, (kDefaultChordMask & (1 << 0)) != 0);
	addChord (STR16 ("add9"), kChordAdd9Id, (kDefaultChordMask & (1 << 1)) != 0);
	addChord (STR16 ("add2"), kChordAdd2Id, (kDefaultChordMask & (1 << 2)) != 0);
	addChord (STR16 ("11"), kChord11Id, (kDefaultChordMask & (1 << 3)) != 0);
	addChord (STR16 ("dim"), kChordDimId, (kDefaultChordMask & (1 << 4)) != 0);
	addChord (STR16 ("maj"), kChordMajId, (kDefaultChordMask & (1 << 5)) != 0);
	addChord (STR16 ("min"), kChordMinId, (kDefaultChordMask & (1 << 6)) != 0);
	addChord (STR16 ("sus7"), kChordSus7Id, (kDefaultChordMask & (1 << 7)) != 0);
	addChord (STR16 ("aug"), kChordAugId, (kDefaultChordMask & (1 << 8)) != 0);

	return result;
}

//------------------------------------------------------------------------
tresult PLUGIN_API Controller::setComponentState (IBStream* state)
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

	setParamNormalized (kMixId, mix);
	setParamNormalized (kBypassId, bypass != 0 ? 1.0 : 0.0);

	const int steps = kGrainCountMax - kGrainCountMin;
	float grainCountN =
	    static_cast<float> (kGrainCountDefault - kGrainCountMin) / static_cast<float> (steps);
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
	}

	setParamNormalized (kGrainCountId, grainCountN);
	setParamNormalized (kGrainSizeId, grainSizeN);
	setParamNormalized (kDensityId, densityN);
	setParamNormalized (kPositionId, position);
	setParamNormalized (kJitterId, jitter);
	setParamNormalized (kEnvelopeId, envelope);
	setParamNormalized (kSmearId, smearN);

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
	}

	setParamNormalized (kTonalityThreshId, tonalityThresh);
	setParamNormalized (kGateSensId, gateSens);
	setParamNormalized (kFreezeOnGateId, freeze != 0 ? 1.0 : 0.0);
	setParamNormalized (kF0LowId, f0LowN);
	setParamNormalized (kF0HighId, f0HighN);

	const int voiceSteps = kHarmonyVoicesMax - kHarmonyVoicesMin;
	float voicesN = static_cast<float> (kHarmonyVoicesDefault - kHarmonyVoicesMin)
	                / static_cast<float> (voiceSteps);
	float speedN = static_cast<float> (
	    std::log (kChordChangeDefaultSec / kChordChangeMinSec)
	    / std::log (kChordChangeMaxSec / kChordChangeMinSec));
	float quantN = static_cast<float> (kQuantizeModeDefault)
	               / static_cast<float> (kQuantizeModeCount - 1);
	float waveN = 0.f;
	int32 chordMask = kDefaultChordMask;
	float harmonyMix = static_cast<float> (kHarmonyMixDefault);
	float outMinN = static_cast<float> (
	    normFromPlain (kOutMinDefaultHz, kOutMinMinHz, kOutMinMaxHz));
	float outMaxN = static_cast<float> (
	    normFromPlain (kOutMaxDefaultHz, kOutMaxMinHz, kOutMaxMaxHz));
	float f0SmoothN = static_cast<float> (
	    normFromPlain (kF0SmoothDefaultMs, kF0SmoothMinMs, kF0SmoothMaxMs));
	float lfoN = static_cast<float> (
	    std::log (kFollowPatternLfoDefaultSec / kFollowPatternLfoMinSec)
	    / std::log (kFollowPatternLfoMaxSec / kFollowPatternLfoMinSec));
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
	}
	setParamNormalized (kHarmonyVoicesId, voicesN);
	setParamNormalized (kChordChangeSpeedId, speedN);
	setParamNormalized (kQuantizeModeId, quantN);
	setParamNormalized (kWaveformModeId, waveN);
	setParamNormalized (kChordSus4Id, (chordMask & (1 << 0)) ? 1.0 : 0.0);
	setParamNormalized (kChordAdd9Id, (chordMask & (1 << 1)) ? 1.0 : 0.0);
	setParamNormalized (kChordAdd2Id, (chordMask & (1 << 2)) ? 1.0 : 0.0);
	setParamNormalized (kChord11Id, (chordMask & (1 << 3)) ? 1.0 : 0.0);
	setParamNormalized (kChordDimId, (chordMask & (1 << 4)) ? 1.0 : 0.0);
	setParamNormalized (kChordMajId, (chordMask & (1 << 5)) ? 1.0 : 0.0);
	setParamNormalized (kChordMinId, (chordMask & (1 << 6)) ? 1.0 : 0.0);
	setParamNormalized (kChordSus7Id, (chordMask & (1 << 7)) ? 1.0 : 0.0);
	setParamNormalized (kChordAugId, (chordMask & (1 << 8)) ? 1.0 : 0.0);
	setParamNormalized (kHarmonyMixId, harmonyMix);
	setParamNormalized (kOutMinId, outMinN);
	setParamNormalized (kOutMaxId, outMaxN);
	setParamNormalized (kF0SmoothId, f0SmoothN);
	setParamNormalized (kFollowPatternLfoId, lfoN);
	setParamNormalized (kFreezeHarmonyId, freezeHarm != 0 ? 1.0 : 0.0);

	return kResultOk;
}

//------------------------------------------------------------------------
void Controller::requestDisplayBridge ()
{
	if (auto msg = owned (allocateMessage ()))
	{
		msg->setMessageID (kMsgRequestDisplayBridge);
		sendMessage (msg);
	}
}

//------------------------------------------------------------------------
void Controller::bindDisplayViews ()
{
	if (mWaveformView)
		mWaveformView->setBridge (mBridge);
	if (mSpectrogramView)
		mSpectrogramView->setBridge (mBridge);
	if (mHarmonyStatusView)
		mHarmonyStatusView->setBridge (mBridge);
}

//------------------------------------------------------------------------
tresult PLUGIN_API Controller::connect (Vst::IConnectionPoint* other)
{
	const tresult result = EditControllerEx1::connect (other);
	if (result == kResultOk)
		requestDisplayBridge ();
	return result;
}

//------------------------------------------------------------------------
tresult PLUGIN_API Controller::notify (Vst::IMessage* message)
{
	if (message && FIDStringsEqual (message->getMessageID (), kMsgDisplayBridge))
	{
		int64 ptr = 0;
		if (message->getAttributes ()->getInt ("ptr", ptr) == kResultOk && ptr != 0)
		{
			mBridge = reinterpret_cast<DisplayBridge*> (static_cast<intptr_t> (ptr));
			bindDisplayViews ();
			return kResultOk;
		}
	}
	return EditControllerEx1::notify (message);
}

//------------------------------------------------------------------------
IPlugView* PLUGIN_API Controller::createView (FIDString name)
{
	if (FIDStringsEqual (name, Vst::ViewType::kEditor))
	{
		requestDisplayBridge ();
		return new VSTGUI::VST3Editor (this, "view", "editor.uidesc");
	}
	return nullptr;
}

//------------------------------------------------------------------------
VSTGUI::CView* Controller::createCustomView (VSTGUI::UTF8StringPtr name,
                                             const VSTGUI::UIAttributes& /*attributes*/,
                                             const VSTGUI::IUIDescription* /*description*/,
                                             VSTGUI::VST3Editor* /*editor*/)
{
	if (name && std::strcmp (name, "WaveformView") == 0)
	{
		auto* view = new WaveformView (VSTGUI::CRect (0, 0, 448, 130));
		mWaveformView = view;
		view->setBridge (mBridge);
		return view;
	}
	if (name && std::strcmp (name, "SpectrogramView") == 0)
	{
		auto* view = new SpectrogramView (VSTGUI::CRect (0, 0, 448, 130));
		mSpectrogramView = view;
		view->setBridge (mBridge);
		return view;
	}
	if (name && std::strcmp (name, "HarmonyStatusView") == 0)
	{
		auto* view = new HarmonyStatusView (VSTGUI::CRect (0, 0, 420, 16));
		mHarmonyStatusView = view;
		view->setBridge (mBridge);
		return view;
	}
	return nullptr;
}

//------------------------------------------------------------------------
void Controller::willClose (VSTGUI::VST3Editor* /*editor*/)
{
	mWaveformView = nullptr;
	mSpectrogramView = nullptr;
	mHarmonyStatusView = nullptr;
}

} // namespace AeolianUnderstory
