#pragma once

#include "public.sdk/source/vst/vstparameters.h"
#include "pluginterfaces/base/ustring.h"

namespace AeolianUnderstory {

/** Bypass param: value 1 = bypassed. Labels say Active/Bypassed (not On/Off). */
class BypassParameter : public Steinberg::Vst::Parameter
{
public:
	explicit BypassParameter (Steinberg::Vst::ParamID tag)
	: Parameter (STR16 ("Bypass"), tag, nullptr, 0.0, 1,
	             Steinberg::Vst::ParameterInfo::kCanAutomate |
	                 Steinberg::Vst::ParameterInfo::kIsBypass)
	{
	}

	void toString (Steinberg::Vst::ParamValue normValue,
	               Steinberg::Vst::String128 string) const SMTG_OVERRIDE
	{
		Steinberg::UString wrapper (string, 128);
		if (normValue >= 0.5)
			wrapper.assign (STR16 ("Bypassed"));
		else
			wrapper.assign (STR16 ("Active"));
	}

	bool fromString (const Steinberg::Vst::TChar* string,
	                 Steinberg::Vst::ParamValue& normValue) const SMTG_OVERRIDE
	{
		if (!string || string[0] == 0)
			return false;

		// Match common host / user strings without relying on UString==
		Steinberg::UString128 lower;
		lower.assign (string);
		Steinberg::char8 ascii[64] {};
		lower.toAscii (ascii, 64);

		if (ascii[0] == 'B' || ascii[0] == 'b' || ascii[0] == '1') // Bypassed
		{
			normValue = 1.0;
			return true;
		}
		if (ascii[0] == 'A' || ascii[0] == 'a' || ascii[0] == '0') // Active
		{
			normValue = 0.0;
			return true;
		}
		if (ascii[0] == 'O' || ascii[0] == 'o')
		{
			// On → bypassed, Off → active (legacy SDK labels)
			normValue = (ascii[1] == 'n' || ascii[1] == 'N') ? 1.0 : 0.0;
			return true;
		}
		return Parameter::fromString (string, normValue);
	}
};

} // namespace AeolianUnderstory
