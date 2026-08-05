#include "controller.h"
#include "paramids.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ustring.h"

using namespace Steinberg;

namespace AeolianUnderstory {

//------------------------------------------------------------------------
tresult PLUGIN_API Controller::initialize (FUnknown* context)
{
	tresult result = EditControllerEx1::initialize (context);
	if (result != kResultOk)
		return result;

	parameters.addParameter (STR16 ("Mix"), STR16 ("%"), 0, 1.0,
	                        Vst::ParameterInfo::kCanAutomate, kMixId);

	parameters.addParameter (STR16 ("Bypass"), nullptr, 1, 0.0,
	                        Vst::ParameterInfo::kCanAutomate | Vst::ParameterInfo::kIsBypass,
	                        kBypassId);

	return result;
}

//------------------------------------------------------------------------
tresult PLUGIN_API Controller::setComponentState (IBStream* state)
{
	if (!state)
		return kResultFalse;

	IBStreamer streamer (state, kLittleEndian);
	float mix = 1.f;
	int32 bypass = 0;
	if (!streamer.readFloat (mix))
		return kResultFalse;
	if (!streamer.readInt32 (bypass))
		return kResultFalse;

	setParamNormalized (kMixId, mix);
	setParamNormalized (kBypassId, bypass != 0 ? 1.0 : 0.0);
	return kResultOk;
}

//------------------------------------------------------------------------
IPlugView* PLUGIN_API Controller::createView (FIDString /*name*/)
{
	// No custom editor yet — Ardour (and other hosts) will show generic controls.
	return nullptr;
}

} // namespace AeolianUnderstory
