#pragma once

#include "public.sdk/source/vst/vsteditcontroller.h"

namespace AeolianUnderstory {

class Controller : public Steinberg::Vst::EditControllerEx1
{
public:
	Controller () = default;
	~Controller () SMTG_OVERRIDE = default;

	static Steinberg::FUnknown* createInstance (void* /*context*/)
	{
		return (Steinberg::Vst::IEditController*)new Controller;
	}

	Steinberg::tresult PLUGIN_API initialize (Steinberg::FUnknown* context) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API setComponentState (Steinberg::IBStream* state) SMTG_OVERRIDE;
	Steinberg::IPlugView* PLUGIN_API createView (Steinberg::FIDString name) SMTG_OVERRIDE;
};

} // namespace AeolianUnderstory
