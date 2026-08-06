#pragma once

#include "harmony_engine.h"
#include "paramids.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace AeolianUnderstory {

//------------------------------------------------------------------------
// Harmony → MIDI event output: one channel per voice (0..N-1), sustained
// notes, GM string programs (contrabass / cello / violin by register).
//------------------------------------------------------------------------
class MidiOut
{
public:
	void reset ()
	{
		for (auto& v : mVoices)
			v = {};
		mArmed = false;
	}

	/** Call once per process() after harmony has updated targets. */
	void process (Steinberg::Vst::IEventList* events, const HarmonyEngine& harmony, bool bypass)
	{
		using namespace Steinberg;
		using namespace Steinberg::Vst;

		const bool want = !bypass && harmony.midiMode ();
		const int n = want ? harmony.voiceCount () : 0;
		const bool sounding = want && harmony.voicesSounding ();

		if (!events)
		{
			// Host ignored MIDI out — still track logical state so we don't
			// flood when it becomes available.
			if (!want)
				silenceAll (nullptr, n);
			return;
		}

		if (!want)
		{
			if (mArmed)
				silenceAll (events, mLastVoiceCount);
			mArmed = false;
			return;
		}

		// Program changes when first entering MIDI mode or voice count changes.
		if (!mArmed || n != mLastVoiceCount)
		{
			if (mArmed)
				silenceAll (events, mLastVoiceCount);
			for (int v = 0; v < n; ++v)
			{
				const int prog = gmProgramForVoice (v, n);
				sendProgram (events, static_cast<int8> (v), static_cast<int8> (prog));
				mVoices[v].program = prog;
				mVoices[v].pitch = -1;
				mVoices[v].on = false;
			}
			for (int v = n; v < HarmonyEngine::kMaxVoices; ++v)
				mVoices[v] = {};
			mLastVoiceCount = n;
			mArmed = true;
		}

		if (!sounding)
		{
			silenceAll (events, n);
			return;
		}

		for (int v = 0; v < n; ++v)
		{
			const float hz = harmony.voiceTargetHz (v);
			const int pitch = hzToMidiPitch (hz);
			if (pitch < 0)
			{
				if (mVoices[v].on)
					noteOff (events, static_cast<int16> (v), mVoices[v].pitch);
				continue;
			}

			const int wantProg = gmProgramForVoice (v, n);
			if (mVoices[v].program != wantProg)
			{
				if (mVoices[v].on)
					noteOff (events, static_cast<int16> (v), mVoices[v].pitch);
				sendProgram (events, static_cast<int8> (v), static_cast<int8> (wantProg));
				mVoices[v].program = wantProg;
			}

			if (!mVoices[v].on || mVoices[v].pitch != pitch)
			{
				if (mVoices[v].on)
					noteOff (events, static_cast<int16> (v), mVoices[v].pitch);
				noteOn (events, static_cast<int16> (v), pitch);
			}
		}
		for (int v = n; v < HarmonyEngine::kMaxVoices; ++v)
		{
			if (mVoices[v].on)
				noteOff (events, static_cast<int16> (v), mVoices[v].pitch);
		}
	}

	static int gmProgramForVoice (int voiceIndex, int voiceCount)
	{
		if (voiceCount <= 1)
			return kGmViolin;
		if (voiceIndex <= 0)
			return kGmContrabass;
		// Mid band → cello; upper half → violin
		if (voiceIndex * 2 < voiceCount)
			return kGmCello;
		return kGmViolin;
	}

	static int hzToMidiPitch (float hz)
	{
		if (hz < 20.f)
			return -1;
		const double midi = 69.0 + 12.0 * std::log2 (static_cast<double> (hz) / 440.0);
		const int p = static_cast<int> (std::lround (midi));
		if (p < 0 || p > 127)
			return -1;
		return p;
	}

private:
	struct VoiceState
	{
		int pitch = -1;
		int program = -1;
		bool on = false;
	};

	static void sendProgram (Steinberg::Vst::IEventList* events, Steinberg::int8 channel,
	                         Steinberg::int8 program)
	{
		using namespace Steinberg::Vst;
		Event e {};
		e.busIndex = 0;
		e.sampleOffset = 0;
		e.type = Event::kLegacyMIDICCOutEvent;
		e.midiCCOut.controlNumber = kCtrlProgramChange;
		e.midiCCOut.channel = channel;
		e.midiCCOut.value = program;
		e.midiCCOut.value2 = 0;
		events->addEvent (e);
	}

	void noteOn (Steinberg::Vst::IEventList* events, Steinberg::int16 channel, int pitch)
	{
		using namespace Steinberg::Vst;
		Event e {};
		e.busIndex = 0;
		e.sampleOffset = 0;
		e.type = Event::kNoteOnEvent;
		e.noteOn.channel = channel;
		e.noteOn.pitch = static_cast<Steinberg::int16> (pitch);
		e.noteOn.tuning = 0.f;
		e.noteOn.velocity = 0.72f;
		e.noteOn.length = 0;
		e.noteOn.noteId = noteIdFor (channel, pitch);
		events->addEvent (e);
		mVoices[channel].on = true;
		mVoices[channel].pitch = pitch;
	}

	void noteOff (Steinberg::Vst::IEventList* events, Steinberg::int16 channel, int pitch)
	{
		using namespace Steinberg::Vst;
		if (pitch < 0)
		{
			mVoices[channel].on = false;
			mVoices[channel].pitch = -1;
			return;
		}
		if (events)
		{
			Event e {};
			e.busIndex = 0;
			e.sampleOffset = 0;
			e.type = Event::kNoteOffEvent;
			e.noteOff.channel = channel;
			e.noteOff.pitch = static_cast<Steinberg::int16> (pitch);
			e.noteOff.velocity = 0.f;
			e.noteOff.noteId = noteIdFor (channel, pitch);
			e.noteOff.tuning = 0.f;
			events->addEvent (e);
		}
		mVoices[channel].on = false;
		mVoices[channel].pitch = -1;
	}

	void silenceAll (Steinberg::Vst::IEventList* events, int n)
	{
		using namespace Steinberg::Vst;
		const int lim = std::max (n, HarmonyEngine::kMaxVoices);
		for (int v = 0; v < lim && v < HarmonyEngine::kMaxVoices; ++v)
		{
			if (mVoices[v].on)
				noteOff (events, static_cast<Steinberg::int16> (v), mVoices[v].pitch);
			if (events)
			{
				Event e {};
				e.busIndex = 0;
				e.sampleOffset = 0;
				e.type = Event::kLegacyMIDICCOutEvent;
				e.midiCCOut.controlNumber = kCtrlAllNotesOff;
				e.midiCCOut.channel = static_cast<Steinberg::int8> (v);
				e.midiCCOut.value = 0;
				e.midiCCOut.value2 = 0;
				events->addEvent (e);
			}
		}
	}

	static Steinberg::int32 noteIdFor (Steinberg::int16 channel, int pitch)
	{
		return 2000 + static_cast<Steinberg::int32> (channel) * 128 + pitch;
	}

	VoiceState mVoices[HarmonyEngine::kMaxVoices] {};
	int mLastVoiceCount = 0;
	bool mArmed = false;
};

} // namespace AeolianUnderstory
