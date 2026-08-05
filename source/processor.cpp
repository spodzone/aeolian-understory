#include "processor.h"
#include "cids.h"
#include "paramids.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <cstring>

using namespace Steinberg;

namespace AeolianUnderstory {

//------------------------------------------------------------------------
Processor::Processor ()
{
	setControllerClass (kControllerUID);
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
	return AudioEffect::setActive (state);
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::setupProcessing (Vst::ProcessSetup& newSetup)
{
	return AudioEffect::setupProcessing (newSetup);
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::canProcessSampleSize (int32 symbolicSampleSize)
{
	if (symbolicSampleSize == Vst::kSample32)
		return kResultTrue;
	return kResultFalse;
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::process (Vst::ProcessData& data)
{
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
							mBypass = value >= 0.5;
							break;
					}
				}
			}
		}
	}

	if (data.numInputs == 0 || data.numOutputs == 0 || data.numSamples <= 0)
		return kResultOk;

	Vst::AudioBusBuffers& inBus = data.inputs[0];
	Vst::AudioBusBuffers& outBus = data.outputs[0];
	const int32 numChannels = std::min (inBus.numChannels, outBus.numChannels);
	const float mix = mBypass ? 1.f : static_cast<float> (mMix);

	for (int32 c = 0; c < numChannels; ++c)
	{
		float* in = inBus.channelBuffers32[c];
		float* out = outBus.channelBuffers32[c];
		if (!in || !out)
			continue;

		if (in == out && mix >= 0.999f)
			continue;

		for (int32 s = 0; s < data.numSamples; ++s)
			out[s] = in[s] * mix;
	}

	outBus.silenceFlags = inBus.silenceFlags;
	return kResultOk;
}

//------------------------------------------------------------------------
tresult PLUGIN_API Processor::setState (IBStream* state)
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

	mMix = mix;
	mBypass = bypass != 0;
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
	return kResultOk;
}

} // namespace AeolianUnderstory
