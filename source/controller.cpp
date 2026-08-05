#include "controller.h"
#include "bypass_parameter.h"
#include "paramids.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstplugview.h"

#include <algorithm>
#include <cmath>

using namespace Steinberg;

namespace AeolianUnderstory {

namespace {

double normFromPlain (double plain, double minV, double maxV)
{
	if (maxV <= minV)
		return 0.0;
	return std::clamp ((plain - minV) / (maxV - minV), 0.0, 1.0);
}

void setTextureUnit (Vst::Parameter* p)
{
	if (p)
		p->setUnitID (kTextureUnitId);
}

} // namespace

//------------------------------------------------------------------------
tresult PLUGIN_API Controller::initialize (FUnknown* context)
{
	tresult result = EditControllerEx1::initialize (context);
	if (result != kResultOk)
		return result;

	// Texture unit groups grain params (room for more sections later — not now)
	Vst::UnitInfo textureUnit {};
	textureUnit.id = kTextureUnitId;
	textureUnit.parentUnitId = Vst::kRootUnitId;
	textureUnit.programListId = Vst::kNoProgramListId;
	UString (textureUnit.name, USTRINGSIZE (textureUnit.name)).assign (STR16 ("Texture"));
	addUnit (new Vst::Unit (textureUnit));

	// Global (root unit)
	parameters.addParameter (STR16 ("Mix"), STR16 ("%"), 0, kMixDefault,
	                        Vst::ParameterInfo::kCanAutomate, kMixId);

	parameters.addParameter (new BypassParameter (kBypassId));

	// Texture grain pool
	setTextureUnit (parameters.addParameter (new Vst::RangeParameter (
	    STR16 ("Grains"), kGrainCountId, STR16 ("M"), static_cast<Vst::ParamValue> (kGrainCountMin),
	    static_cast<Vst::ParamValue> (kGrainCountMax),
	    static_cast<Vst::ParamValue> (kGrainCountDefault), kGrainCountMax - kGrainCountMin,
	    Vst::ParameterInfo::kCanAutomate, kTextureUnitId)));

	setTextureUnit (parameters.addParameter (new Vst::RangeParameter (
	    STR16 ("Grain Size"), kGrainSizeId, STR16 ("ms"), kGrainSizeMinMs, kGrainSizeMaxMs,
	    kGrainSizeDefaultMs, 0, Vst::ParameterInfo::kCanAutomate, kTextureUnitId)));

	setTextureUnit (parameters.addParameter (new Vst::RangeParameter (
	    STR16 ("Density"), kDensityId, STR16 ("Hz"), kDensityMinHz, kDensityMaxHz,
	    kDensityDefaultHz, 0, Vst::ParameterInfo::kCanAutomate, kTextureUnitId)));

	setTextureUnit (parameters.addParameter (STR16 ("Position"), STR16 ("%"), 0, kPositionDefault,
	                                        Vst::ParameterInfo::kCanAutomate, kPositionId,
	                                        kTextureUnitId));

	setTextureUnit (parameters.addParameter (STR16 ("Jitter"), STR16 ("%"), 0, kJitterDefault,
	                                        Vst::ParameterInfo::kCanAutomate, kJitterId,
	                                        kTextureUnitId));

	setTextureUnit (parameters.addParameter (STR16 ("Envelope"), STR16 ("%"), 0, kEnvelopeDefault,
	                                        Vst::ParameterInfo::kCanAutomate, kEnvelopeId,
	                                        kTextureUnitId));

	setTextureUnit (parameters.addParameter (new Vst::RangeParameter (
	    STR16 ("Smear"), kSmearId, STR16 ("x"), kSmearMin, kSmearMax, kSmearDefault, 0,
	    Vst::ParameterInfo::kCanAutomate, kTextureUnitId)));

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

	return kResultOk;
}

//------------------------------------------------------------------------
IPlugView* PLUGIN_API Controller::createView (FIDString name)
{
	if (FIDStringsEqual (name, Vst::ViewType::kEditor))
	{
		auto* view = new VSTGUI::VST3Editor (this, "view", "editor.uidesc");
		return view;
	}
	return nullptr;
}

} // namespace AeolianUnderstory
