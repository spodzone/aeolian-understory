#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace AeolianUnderstory {

enum class QuantizeMode : int
{
	None = 0,
	EqualTempered,
	Just,
	A432,
	Pythagorean,
	Tertian,
	Schismatic,
	kCount
};

enum class WaveformMode : int
{
	Sine = 0,
	Square,
	Saw,
	kCount
};

enum ChordPattern : int
{
	kChordSus4 = 0,
	kChordAdd9,
	kChordAdd2,
	kChord11,
	kChordDim,
	kChordMaj,
	kChordMin,
	kChordSus7,
	kChordAug,
	kChordPatternCount
};

//------------------------------------------------------------------------
// SATB-ish oscillator harmony: one octave per voice, f0 present in chord,
// bass–tenor ≥ P5, clamped to OutMin–OutMax (default E2–E6).
//------------------------------------------------------------------------
class HarmonyEngine
{
public:
	static constexpr int kMaxVoices = 7;
	static constexpr double kPi = 3.14159265358979323846;
	static constexpr double kTwoPi = 2.0 * kPi;
	static constexpr float kFifthRatio = 1.5f;

	void prepare (double sampleRate)
	{
		mSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
		mChangeTimer = 0.0;
		mRootHz = 110.f;
		mDetectedF0 = 220.f;
		mActive = false;
		for (auto& v : mVoices)
		{
			v.phase = 0.0;
			v.freqHz = mRootHz;
			v.targetHz = mRootHz;
			v.amp = 0.f;
			v.targetAmp = 0.f;
		}
		pickNewChord (true);
		rebuildTargets ();
	}

	void reset ()
	{
		mChangeTimer = 0.0;
		mActive = false;
		for (auto& v : mVoices)
		{
			v.phase = 0.0;
			v.amp = 0.f;
			v.targetAmp = 0.f;
		}
	}

	void setParams (int voices, float changeSpeedSec, QuantizeMode quantize, WaveformMode wave,
	                uint32_t chordMask, float outMinHz, float outMaxHz)
	{
		const int newVoices = std::clamp (voices, 1, kMaxVoices);
		const bool voicesChanged = newVoices != mVoiceCount;
		mVoiceCount = newVoices;
		mChangeSpeedSec = std::clamp (changeSpeedSec, 2.f, 120.f);
		const bool quantChanged = quantize != mQuantize;
		mQuantize = quantize;
		mWave = wave;
		const uint32_t mask = chordMask == 0 ? defaultChordMask () : chordMask;
		const bool maskChanged = mask != mChordMask;
		mChordMask = mask;

		float lo = std::max (20.f, outMinHz);
		float hi = std::max (lo * 4.f, outMaxHz);
		const bool rangeChanged = std::fabs (lo - mOutMinHz) > 0.5f || std::fabs (hi - mOutMaxHz) > 0.5f;
		mOutMinHz = lo;
		mOutMaxHz = hi;

		if (voicesChanged || quantChanged || maskChanged || rangeChanged)
			rebuildTargets ();
	}

	void setAnalysis (float f0Hz, const float* /*peaksHz*/, int /*peakCount*/, bool allowSound)
	{
		const bool was = mAllowSound;
		mAllowSound = allowSound;
		if (f0Hz > 20.f)
			mDetectedF0 = f0Hz;
		if (was != mAllowSound)
			rebuildTargets ();
	}

	int currentChord () const { return mCurrentChord; }
	float outMinHz () const { return mOutMinHz; }
	float outMaxHz () const { return mOutMaxHz; }
	float detectedF0Hz () const { return mDetectedF0; }

	static const char* chordPatternName (int pattern)
	{
		switch (pattern)
		{
			case kChordSus4: return "sus4";
			case kChordAdd9: return "add9";
			case kChordAdd2: return "add2";
			case kChord11: return "11";
			case kChordDim: return "dim";
			case kChordMaj: return "maj";
			case kChordMin: return "min";
			case kChordSus7: return "sus7";
			case kChordAug: return "aug";
			default: return "?";
		}
	}

	void process (float* outL, float* outR, int numSamples)
	{
		if (!outL || !outR || numSamples <= 0)
			return;

		std::fill (outL, outL + numSamples, 0.f);
		if (outR != outL)
			std::fill (outR, outR + numSamples, 0.f);

		const double invSr = 1.0 / mSampleRate;
		// Amplitude fade only — pitches snap on chord change (no glissandi).
		const float ampGlide = static_cast<float> (1.0 - std::exp (-1.0 / (0.05 * mSampleRate)));
		const int n = mVoiceCount;
		const float voiceGain = 0.13f;

		for (int i = 0; i < numSamples; ++i)
		{
			mChangeTimer += invSr;
			if (mChangeTimer >= static_cast<double> (mChangeSpeedSec))
			{
				mChangeTimer -= static_cast<double> (mChangeSpeedSec);
				if (mAllowSound)
				{
					pickNewChord (false);
					rebuildTargets ();
				}
			}

			float wetL = 0.f;
			float wetR = 0.f;
			for (int v = 0; v < kMaxVoices; ++v)
			{
				auto& voice = mVoices[v];
				voice.freqHz = voice.targetHz; // hard step to chord tones
				voice.amp += (voice.targetAmp - voice.amp) * ampGlide;

				if (v >= n || voice.amp < 1.0e-4f)
					continue;

				const double freq = std::max (20.0, static_cast<double> (voice.freqHz));
				voice.phase += freq * invSr;
				if (voice.phase >= 1.0)
					voice.phase -= std::floor (voice.phase);

				const float s = oscSample (voice.phase) * voice.amp * voiceGain;
				const float pan =
				    n <= 1 ? 0.f
				           : (static_cast<float> (v) / static_cast<float> (n - 1)) * 2.f - 1.f;
				const float angle = (pan * 0.5f + 0.5f) * static_cast<float> (0.5 * kPi);
				wetL += s * std::cos (angle);
				wetR += s * std::sin (angle);
			}

			outL[i] = std::tanh (wetL);
			outR[i] = std::tanh (wetR);
		}
	}

	static uint32_t defaultChordMask ()
	{
		return (1u << kChordSus4) | (1u << kChordAdd9) | (1u << kChordMaj) | (1u << kChordMin);
	}

private:
	struct Voice
	{
		double phase = 0.0;
		float freqHz = 220.f;
		float targetHz = 220.f;
		float amp = 0.f;
		float targetAmp = 0.f;
	};

	float oscSample (double phase) const
	{
		switch (mWave)
		{
			case WaveformMode::Square:
				return phase < 0.5 ? 0.7f : -0.7f;
			case WaveformMode::Saw:
				return static_cast<float> (2.0 * phase - 1.0) * 0.7f;
			case WaveformMode::Sine:
			default:
				return static_cast<float> (std::sin (kTwoPi * phase));
		}
	}

	void pickNewChord (bool force)
	{
		std::vector<int> enabled;
		enabled.reserve (kChordPatternCount);
		for (int i = 0; i < kChordPatternCount; ++i)
			if (mChordMask & (1u << i))
				enabled.push_back (i);

		if (enabled.empty ())
		{
			mCurrentChord = kChordMaj;
			mActive = true;
			return;
		}

		int choice = enabled[static_cast<size_t> (mDist (mRng) * enabled.size ())];
		if (!force && enabled.size () > 1)
		{
			int guard = 0;
			while (choice == mCurrentChord && guard++ < 8)
				choice = enabled[static_cast<size_t> (mDist (mRng) * enabled.size ())];
		}
		mCurrentChord = choice;
		mActive = true;
	}

	void chordIntervals (int pattern, int* semis, int& count) const
	{
		count = 0;
		auto push = [&] (int s) {
			if (count < 8)
				semis[count++] = s;
		};

		switch (pattern)
		{
			case kChordSus4:
				push (0); push (5); push (7); break;
			case kChordAdd9:
				push (0); push (4); push (7); push (14); break;
			case kChordAdd2:
				push (0); push (2); push (4); push (7); break;
			case kChord11:
				push (0); push (4); push (7); push (10); push (14); push (17); break;
			case kChordDim:
				push (0); push (3); push (6); break;
			case kChordMaj:
				push (0); push (4); push (7); break;
			case kChordMin:
				push (0); push (3); push (7); break;
			case kChordSus7:
				push (0); push (5); push (7); push (10); break;
			case kChordAug:
				push (0); push (4); push (8); break;
			default:
				push (0); push (7); break;
		}
	}

	static float pcRatio (int semis)
	{
		const int pc = ((semis % 12) + 12) % 12;
		return std::pow (2.f, static_cast<float> (pc) / 12.f);
	}

	float quantizeHz (float hz, float rootHz) const
	{
		if (hz < 20.f)
			return hz;

		switch (mQuantize)
		{
			case QuantizeMode::None:
				return hz;
			case QuantizeMode::EqualTempered:
				return snapEqual (hz, 440.f);
			case QuantizeMode::Just:
				return snapJust (hz, rootHz);
			case QuantizeMode::A432:
				return snapEqual (hz, 432.f);
			case QuantizeMode::Pythagorean:
				return snapPythagorean (hz, rootHz);
			case QuantizeMode::Tertian:
				return snapTertian (hz, rootHz);
			case QuantizeMode::Schismatic:
				return snapSchismatic (hz, rootHz);
			default:
				return hz;
		}
	}

	static float snapEqual (float hz, float aRef)
	{
		const double midi = 69.0 + 12.0 * std::log2 (static_cast<double> (hz) / aRef);
		return static_cast<float> (aRef * std::pow (2.0, (std::round (midi) - 69.0) / 12.0));
	}

	static float ratioFromSemisJust (int semis)
	{
		static const float kRatios[12] = {
		    1.f,       16.f / 15.f, 9.f / 8.f,  6.f / 5.f, 5.f / 4.f, 4.f / 3.f,
		    45.f / 32.f, 3.f / 2.f,  8.f / 5.f, 5.f / 3.f, 9.f / 5.f, 15.f / 8.f};
		const int oct = semis >= 0 ? semis / 12 : (semis - 11) / 12;
		const int pc = ((semis % 12) + 12) % 12;
		return kRatios[pc] * std::pow (2.f, static_cast<float> (oct));
	}

	static float snapJust (float hz, float root)
	{
		float best = hz;
		float bestErr = 1.e9f;
		for (int s = -24; s <= 36; ++s)
		{
			const float cand = root * ratioFromSemisJust (s);
			const float err = std::fabs (std::log2 (cand / hz));
			if (err < bestErr)
			{
				bestErr = err;
				best = cand;
			}
		}
		return best;
	}

	static float snapPythagorean (float hz, float root)
	{
		float best = hz;
		float bestErr = 1.e9f;
		for (int fifths = -11; fifths <= 11; ++fifths)
		{
			double r = std::pow (1.5, fifths);
			while (r >= 2.0)
				r *= 0.5;
			while (r < 1.0)
				r *= 2.0;
			for (int oct = -2; oct <= 3; ++oct)
			{
				const float cand = root * static_cast<float> (r * std::pow (2.0, oct));
				const float err = std::fabs (std::log2 (cand / hz));
				if (err < bestErr)
				{
					bestErr = err;
					best = cand;
				}
			}
		}
		return best;
	}

	static float snapTertian (float hz, float root)
	{
		float best = hz;
		float bestErr = 1.e9f;
		const float thirds[2] = {5.f / 4.f, 6.f / 5.f};
		for (int steps = -6; steps <= 8; ++steps)
		{
			double r = 1.0;
			const int absSteps = std::abs (steps);
			for (int i = 0; i < absSteps; ++i)
				r *= (steps >= 0 ? thirds[i & 1] : 1.0 / thirds[i & 1]);
			while (r >= 2.0)
				r *= 0.5;
			while (r < 0.5)
				r *= 2.0;
			for (int oct = -1; oct <= 2; ++oct)
			{
				const float cand = root * static_cast<float> (r * std::pow (2.0, oct));
				const float err = std::fabs (std::log2 (cand / hz));
				if (err < bestErr)
				{
					bestErr = err;
					best = cand;
				}
			}
		}
		return best;
	}

	static float snapSchismatic (float hz, float root)
	{
		const double fifth = std::pow (2.0, 701.955 / 1200.0);
		float best = hz;
		float bestErr = 1.e9f;
		for (int n = -11; n <= 11; ++n)
		{
			double r = std::pow (fifth, n);
			while (r >= 2.0)
				r *= 0.5;
			while (r < 1.0)
				r *= 2.0;
			for (int oct = -2; oct <= 3; ++oct)
			{
				const float cand = root * static_cast<float> (r * std::pow (2.0, oct));
				const float err = std::fabs (std::log2 (cand / hz));
				if (err < bestErr)
				{
					bestErr = err;
					best = cand;
				}
			}
		}
		return best;
	}

	/** Choose chord root so detected f0 is a chord tone; prefer near previous root. */
	void chooseRootFromF0 (const int* semis, int nInt)
	{
		const float f0 = mDetectedF0 > 20.f ? mDetectedF0 : mRootHz;
		float bestRoot = mRootHz;
		float bestScore = 1.e9f;
		for (int i = 0; i < nInt; ++i)
		{
			const float cand = f0 / std::pow (2.f, static_cast<float> (semis[i]) / 12.f);
			if (cand < 20.f)
				continue;
			// Continuity vs previous root (octave-invariant-ish)
			float cont = std::fabs (std::log2 (cand / std::max (20.f, mRootHz)));
			cont = std::fmod (cont, 1.f);
			cont = std::min (cont, 1.f - cont);
			float score = cont * 4.f;
			// Prefer roots that can sit as bass near outMin
			float bassGuess = cand;
			while (bassGuess >= mOutMinHz * 2.f)
				bassGuess *= 0.5f;
			while (bassGuess < mOutMinHz)
				bassGuess *= 2.f;
			if (bassGuess < mOutMinHz || bassGuess > mOutMaxHz * 0.5f)
				score += 1.5f;
			if (score < bestScore)
			{
				bestScore = score;
				bestRoot = cand;
			}
		}
		mRootHz = bestRoot;
	}

	float foldIntoOctave (float hz, float lo, float hi) const
	{
		if (hi <= lo * 1.01f)
			return std::clamp (hz, mOutMinHz, mOutMaxHz);
		while (hz < lo)
			hz *= 2.f;
		while (hz >= hi)
			hz *= 0.5f;
		return hz;
	}

	float nearestChordToneInBand (float lo, float hi, float preferAbove) const
	{
		int semis[8] {};
		int nInt = 0;
		chordIntervals (mCurrentChord, semis, nInt);
		float best = -1.f;
		float bestErr = 1.e9f;
		for (int i = 0; i < nInt; ++i)
		{
			float hz = mRootHz * pcRatio (semis[i]);
			hz = foldIntoOctave (hz, lo, hi);
			if (hz < preferAbove - 1.f)
			{
				float bumped = hz;
				while (bumped < preferAbove && bumped * 2.f < hi * 1.01f)
					bumped *= 2.f;
				if (bumped >= preferAbove && bumped < hi)
					hz = bumped;
			}
			if (hz < lo || hz >= hi)
				continue;
			const float err = std::fabs (std::log2 (hz / std::max (preferAbove, lo)));
			if (err < bestErr)
			{
				bestErr = err;
				best = hz;
			}
		}
		if (best < 0.f)
		{
			best = std::max (preferAbove, lo * 1.01f);
			best = std::min (best, hi * 0.99f);
		}
		return best;
	}

	void rebuildTargets ()
	{
		const float ampTarget = (mAllowSound && mActive) ? 1.f : 0.f;
		int semis[8] {};
		int nInt = 0;
		chordIntervals (mCurrentChord, semis, nInt);
		if (nInt <= 0)
		{
			for (int v = 0; v < kMaxVoices; ++v)
				mVoices[v].targetAmp = 0.f;
			return;
		}

		chooseRootFromF0 (semis, nInt);

		const int n = mVoiceCount;
		const float outMin = mOutMinHz;
		const float outMax = mOutMaxHz;

		// Bass alone in the low register.
		float bass = mRootHz * pcRatio (0);
		while (bass >= outMin * 2.f)
			bass *= 0.5f;
		while (bass < outMin)
			bass *= 2.f;
		// Leave room for a two-octave upper cluster above the bass.
		while (bass * 8.f > outMax && bass > outMin)
			bass *= 0.5f;
		bass = std::clamp (bass, outMin, outMax);

		float targets[kMaxVoices] {};
		targets[0] = quantizeHz (bass, mRootHz);
		targets[0] = std::clamp (targets[0], outMin, outMax);

		// Upper voices share two octaves away from the bass: [2×bass, 8×bass].
		const float shareLo = std::max (targets[0] * 2.f, outMin);
		const float shareHi = std::min (targets[0] * 8.f, outMax);
		const float upperBandLo = std::min (shareLo, shareHi * 0.5f);
		const float upperBandHi = std::max (shareHi, upperBandLo * 1.5f);

		for (int v = 1; v < n; ++v)
		{
			const int deg = semis[v % nInt];
			float hz = mRootHz * pcRatio (deg);
			hz = foldIntoOctave (hz, upperBandLo, upperBandHi);
			if (v == 1 && hz < targets[0] * kFifthRatio)
				hz = nearestChordToneInBand (upperBandLo, upperBandHi, targets[0] * kFifthRatio);
			targets[v] = quantizeHz (hz, mRootHz);
			targets[v] = std::clamp (targets[v], outMin, outMax);
		}

		// Spread upper voices across the shared band (sorted, mild gaps — not full octaves).
		if (n > 2)
		{
			std::sort (targets + 1, targets + n);
			const float minGap = std::pow (2.f, 2.f / 12.f); // ≥ major second between upper parts
			for (int v = 2; v < n; ++v)
			{
				if (targets[v] < targets[v - 1] * minGap)
					targets[v] = std::min (outMax, targets[v - 1] * minGap);
			}
		}

		// Enforce bass–tenor ≥ P5
		if (n >= 2 && targets[1] < targets[0] * kFifthRatio)
		{
			targets[1] = nearestChordToneInBand (upperBandLo, upperBandHi, targets[0] * kFifthRatio);
			targets[1] = quantizeHz (targets[1], mRootHz);
			targets[1] = std::clamp (std::max (targets[1], targets[0] * kFifthRatio), outMin, outMax);
		}

		// Ensure detected f0 (quantized) is present in some voice
		const float f0q = quantizeHz (mDetectedF0 > 20.f ? mDetectedF0 : targets[0], mRootHz);
		const float f0c = std::clamp (f0q, outMin, outMax);
		bool hasF0 = false;
		for (int v = 0; v < n; ++v)
		{
			if (std::fabs (std::log2 (targets[v] / f0c)) < 0.03f)
			{
				hasF0 = true;
				break;
			}
		}
		if (!hasF0 && n > 0)
		{
			int bestV = 0;
			float bestErr = 1.e9f;
			for (int v = 0; v < n; ++v)
			{
				const float err = std::fabs (std::log2 (targets[v] / f0c));
				if (err < bestErr)
				{
					bestErr = err;
					bestV = v;
				}
			}
			if (f0c >= upperBandLo && f0c < upperBandHi && n > 1)
				bestV = std::clamp (bestV, 1, n - 1);
			targets[bestV] = f0c;
			if (bestV == 0 && n >= 2 && targets[1] < targets[0] * kFifthRatio)
				targets[1] = std::min (outMax, std::max (targets[1], targets[0] * kFifthRatio));
		}

		// Keep ascending order without forcing octave gaps between upper voices.
		std::sort (targets, targets + n);
		if (n >= 2 && targets[1] < targets[0] * kFifthRatio)
			targets[1] = std::min (outMax, targets[0] * kFifthRatio);

		for (int v = 0; v < n; ++v)
		{
			mVoices[v].targetHz = targets[v];
			mVoices[v].freqHz = targets[v]; // snap — no glide into the new chord
			mVoices[v].targetAmp = ampTarget;
		}
		for (int v = n; v < kMaxVoices; ++v)
			mVoices[v].targetAmp = 0.f;
	}

	double mSampleRate = 44100.0;
	int mVoiceCount = 4;
	float mChangeSpeedSec = 20.f;
	QuantizeMode mQuantize = QuantizeMode::EqualTempered;
	WaveformMode mWave = WaveformMode::Sine;
	uint32_t mChordMask = 0;
	int mCurrentChord = kChordSus4;
	double mChangeTimer = 0.0;

	float mRootHz = 110.f;
	float mDetectedF0 = 220.f;
	float mOutMinHz = 82.41f;
	float mOutMaxHz = 1318.51f;
	bool mAllowSound = false;
	bool mActive = false;

	Voice mVoices[kMaxVoices] {};
	std::mt19937 mRng {0xAE04U};
	std::uniform_real_distribution<double> mDist {0.0, 1.0};
};

} // namespace AeolianUnderstory
