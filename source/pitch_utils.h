#pragma once

#include <cmath>
#include <cstdio>

namespace AeolianUnderstory {

//------------------------------------------------------------------------
// Shared pitch ↔ MIDI helpers (audio-safe except hzToNoteName).
//------------------------------------------------------------------------

static constexpr double kA440 = 440.0;

inline double hzToMidi (double hz, double aRef = kA440)
{
	return 69.0 + 12.0 * std::log2 (hz / aRef);
}

inline double midiToHz (double midi, double aRef = kA440)
{
	return aRef * std::pow (2.0, (midi - 69.0) / 12.0);
}

/** Snap Hz to equal temperament for reference pitch aRef (Hz). */
inline float snapEqualTemperament (float hz, float aRef)
{
	const double midi = hzToMidi (static_cast<double> (hz), static_cast<double> (aRef));
	return static_cast<float> (midiToHz (std::round (midi), static_cast<double> (aRef)));
}

/** MIDI note number 0..127, or -1 if out of range / too low. */
inline int hzToMidiPitch (float hz, double aRef = kA440)
{
	if (hz < 20.f)
		return -1;
	const int p = static_cast<int> (std::lround (hzToMidi (static_cast<double> (hz), aRef)));
	if (p < 0 || p > 127)
		return -1;
	return p;
}

/** UI helper — not for the audio thread. */
inline void hzToNoteName (float hz, char* out, size_t n)
{
	if (!out || n == 0)
		return;
	if (hz < 20.f)
	{
		std::snprintf (out, n, "--");
		return;
	}
	static const char* kNames[12] = {"C",  "C#", "D",  "D#", "E",  "F",
	                                 "F#", "G",  "G#", "A",  "A#", "B"};
	const int m = static_cast<int> (std::lround (hzToMidi (static_cast<double> (hz))));
	const int pc = ((m % 12) + 12) % 12;
	const int oct = m / 12 - 1;
	std::snprintf (out, n, "%s%d", kNames[pc], oct);
}

} // namespace AeolianUnderstory
