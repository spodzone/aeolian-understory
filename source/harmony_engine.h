#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>

#include "paramids.h"
#include "pitch_utils.h"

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
	Midi,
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
	kChordSus2,
	kChordMaj7,
	kChord6,
	kChordMin6,
	kChordHalfDim,
	kChordPower,
	kChordCirc4,
	kChordCirc5,
	kChordNeapolitan,
	kChordPatternCount
};

static_assert (kChordPatternCount == kNumChordPatterns,
               "ChordPattern count must match kNumChordPatterns in paramids.h");

//------------------------------------------------------------------------
// Persistent N-voice oscillator harmony: chord pitch-classes fitted into
// OutMin–OutMax, nearest-tone voice-leading with limited leaps, voices kept
// sorted, bass–tenor ≥ P5 (wider spacing at the low end).
//------------------------------------------------------------------------
class HarmonyEngine
{
public:
	static constexpr int kMaxVoices = 7;
	static constexpr double kPi = 3.14159265358979323846;
	static constexpr double kTwoPi = 2.0 * kPi;
	static constexpr float kFifthRatio = 1.5f;
	/** Prefer target leaps within this many semitones (discrete retarget, no glide). */
	static constexpr float kMaxPreferredLeapSemis = 7.f;
	/** Soft “colour” floor above the bass register (~200 Hz). */
	static constexpr float kLowRegisterHz = 200.f;

	void prepare (double sampleRate)
	{
		mSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
		mChangeTimer = 0.0;
		mRootHz = 110.f;
		mDetectedF0 = 220.f;
		mDetectedF1 = 0.f;
		mActive = false;
		for (auto& v : mVoices)
		{
			v.phase = 0.0;
			v.freqHz = mRootHz;
			v.targetHz = mRootHz;
			v.amp = 0.f;
			v.targetAmp = 0.f;
		}
		buildSinTable ();
		updatePanGains ();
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
	                uint32_t chordMask, float outMinHz, float outMaxHz, float followPatternLfoSec,
	                bool freezeHarmony)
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

		mLfoPeriodSec = std::clamp (followPatternLfoSec, 4.f, 240.f);
		const bool freezeChanged = freezeHarmony != mFreezeHarmony;
		mFreezeHarmony = freezeHarmony;

		if (voicesChanged)
			updatePanGains ();

		if (voicesChanged || quantChanged || maskChanged || rangeChanged || freezeChanged)
			rebuildTargets ();
	}

	void setAnalysis (float f0Hz, float f1Hz, const float* /*peaksHz*/, int /*peakCount*/,
	                  bool allowSound)
	{
		const bool was = mAllowSound;
		mAllowSound = allowSound;
		if (f0Hz > 20.f)
			mDetectedF0 = f0Hz;
		if (f1Hz > 20.f)
			mDetectedF1 = f1Hz;
		else if (f0Hz < 20.f)
			mDetectedF1 = 0.f;
		if (was != mAllowSound)
			rebuildTargets ();
	}

	int currentChord () const { return mCurrentChord; }
	float outMinHz () const { return mOutMinHz; }
	float outMaxHz () const { return mOutMaxHz; }
	float detectedF0Hz () const { return mDetectedF0; }
	float detectedF1Hz () const { return mDetectedF1; }
	/** 0 = Follow (A), 1 = Pattern (B). */
	float followPatternBlend () const { return mFollowPatternBlend; }
	bool freezeHarmony () const { return mFreezeHarmony; }
	int voiceCount () const { return mVoiceCount; }
	bool midiMode () const { return mWave == WaveformMode::Midi; }
	/** Target pitch for voice v (sorted low→high); 0 if inactive. */
	float voiceTargetHz (int v) const
	{
		if (v < 0 || v >= mVoiceCount)
			return 0.f;
		return mVoices[v].targetHz;
	}
	/** True when harmony is allowed to sound (not gated / muted). */
	bool voicesSounding () const { return mAllowSound && mActive; }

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
			case kChordSus2: return "sus2";
			case kChordMaj7: return "maj7";
			case kChord6: return "6";
			case kChordMin6: return "min6";
			case kChordHalfDim: return "hdim";
			case kChordPower: return "5";
			case kChordCirc4: return "circ4";
			case kChordCirc5: return "circ5";
			case kChordNeapolitan: return "nap6";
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
		// Amplitude fade only — pitches hard-step to chord tones (no glissandi).
		const float ampGlide = static_cast<float> (1.0 - std::exp (-1.0 / (0.05 * mSampleRate)));
		const int n = mVoiceCount;
		const float voiceGain = 0.13f;
		const bool renderAudio = (mWave != WaveformMode::Midi);

		for (int i = 0; i < numSamples; ++i)
		{
			if (!mFreezeHarmony)
			{
				// Triangle LFO 0→1→0 over mLfoPeriodSec (Follow↔Pattern↔Follow)
				mLfoPhase += invSr / static_cast<double> (mLfoPeriodSec);
				if (mLfoPhase >= 1.0)
					mLfoPhase -= std::floor (mLfoPhase);
				const float t = static_cast<float> (mLfoPhase);
				mFollowPatternBlend = (t < 0.5f) ? (t * 2.f) : (2.f - t * 2.f);

				// Restep voicing as blend moves (discrete chord-tone retarget)
				const float blendStep = std::round (mFollowPatternBlend * 5.f) / 5.f;
				if (std::fabs (blendStep - mLastBlendStep) > 0.01f)
				{
					mLastBlendStep = blendStep;
					if (mAllowSound)
						rebuildTargets ();
				}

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
			}

			// Amp glide always (MIDI notes track voice amps via processor)
			for (int v = 0; v < kMaxVoices; ++v)
			{
				auto& voice = mVoices[v];
				voice.freqHz = voice.targetHz; // hard step — never glide pitch
				voice.amp += (voice.targetAmp - voice.amp) * ampGlide;
			}

			if (!renderAudio)
				continue;

			float wetL = 0.f;
			float wetR = 0.f;
			for (int v = 0; v < n; ++v)
			{
				auto& voice = mVoices[v];
				if (voice.amp < 1.0e-4f)
					continue;

				const double freq = std::max (20.0, static_cast<double> (voice.freqHz));
				voice.phase += freq * invSr;
				if (voice.phase >= 1.0)
					voice.phase -= std::floor (voice.phase);

				const float s = oscSample (voice.phase) * voice.amp * voiceGain;
				wetL += s * mPanL[v];
				wetR += s * mPanR[v];
			}

			outL[i] = softClip (wetL);
			outR[i] = softClip (wetR);
		}
	}

	static uint32_t defaultChordMask ()
	{
		return static_cast<uint32_t> (kDefaultChordMask);
	}

private:
	static constexpr int kSinTableSize = 2048;

	struct Voice
	{
		double phase = 0.0;
		float freqHz = 220.f;
		float targetHz = 220.f;
		float amp = 0.f;
		float targetAmp = 0.f;
	};

	/** Same rational soft-clip as grains — cheaper than tanh. */
	static float softClip (float x)
	{
		const float ax = std::fabs (x);
		return x * (27.f + ax) / (27.f + 9.f * ax);
	}

	void buildSinTable ()
	{
		for (int i = 0; i <= kSinTableSize; ++i)
		{
			const double t = static_cast<double> (i) / static_cast<double> (kSinTableSize);
			mSinTable[static_cast<size_t> (i)] = static_cast<float> (std::sin (kTwoPi * t));
		}
	}

	void updatePanGains ()
	{
		const int n = mVoiceCount;
		for (int v = 0; v < kMaxVoices; ++v)
		{
			const float pan =
			    n <= 1 ? 0.f
			           : (static_cast<float> (v) / static_cast<float> (n - 1)) * 2.f - 1.f;
			const float angle = (pan * 0.5f + 0.5f) * static_cast<float> (0.5 * kPi);
			mPanL[v] = std::cos (angle);
			mPanR[v] = std::sin (angle);
		}
	}

	float sinLookup (double phase) const
	{
		const double x = phase * static_cast<double> (kSinTableSize);
		int i0 = static_cast<int> (x);
		const float frac = static_cast<float> (x - static_cast<double> (i0));
		i0 &= (kSinTableSize - 1);
		const int i1 = (i0 + 1) & (kSinTableSize - 1);
		return mSinTable[static_cast<size_t> (i0)]
		       + (mSinTable[static_cast<size_t> (i1)] - mSinTable[static_cast<size_t> (i0)]) * frac;
	}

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
				return sinLookup (phase);
		}
	}

	void pickNewChord (bool force)
	{
		int enabled[kChordPatternCount] {};
		int nEnabled = 0;
		for (int i = 0; i < kChordPatternCount; ++i)
			if (mChordMask & (1u << i))
				enabled[nEnabled++] = i;

		if (nEnabled <= 0)
		{
			mCurrentChord = kChordMaj;
			mActive = true;
			return;
		}

		// Restrict to patterns that can contain both quantized f0 and f1.
		int pool[kChordPatternCount] {};
		int nPool = 0;
		for (int i = 0; i < nEnabled; ++i)
		{
			if (patternFitsDetectedDyad (enabled[i]))
				pool[nPool++] = enabled[i];
		}
		const int* choices = nPool > 0 ? pool : enabled;
		const int nChoices = nPool > 0 ? nPool : nEnabled;

		int choice = choices[static_cast<size_t> (mDist (mRng) * nChoices)];
		if (!force && nChoices > 1)
		{
			int guard = 0;
			while (choice == mCurrentChord && guard++ < 8)
				choice = choices[static_cast<size_t> (mDist (mRng) * nChoices)];
		}
		mCurrentChord = choice;
		mActive = true;
	}

	/**
	 * True if quantized f0 & f1 pitch-classes can both sit as chord tones
	 * (some root). Missing f1 → unrestricted. Unison/octave dyad → ok.
	 */
	bool patternFitsDetectedDyad (int pattern) const
	{
		if (mDetectedF0 < 20.f || mDetectedF1 < 20.f)
			return true;

		const float q0 = quantizeHz (mDetectedF0, mDetectedF0);
		const float q1 = quantizeHz (mDetectedF1, mDetectedF0);
		const int p0 = hzToMidiPitch (q0);
		const int p1 = hzToMidiPitch (q1);
		if (p0 < 0 || p1 < 0)
			return true;

		const int pc0 = ((p0 % 12) + 12) % 12;
		const int pc1 = ((p1 % 12) + 12) % 12;
		const int interval = (pc1 - pc0 + 12) % 12;
		if (interval == 0)
			return true;

		int semis[8] {};
		int nInt = 0;
		chordIntervals (pattern, semis, nInt);
		int pcs[8] {};
		int nPc = 0;
		chordPitchClasses (semis, nInt, pcs, nPc);
		if (nPc < 2)
			return false;

		for (int i = 0; i < nPc; ++i)
		{
			for (int j = 0; j < nPc; ++j)
			{
				if (i == j)
					continue;
				if (((pcs[j] - pcs[i] + 12) % 12) == interval)
					return true;
			}
		}
		return false;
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
			case kChordSus2:
				push (0); push (2); push (7); break;
			case kChordMaj7:
				push (0); push (4); push (7); push (11); break;
			case kChord6:
				push (0); push (4); push (7); push (9); break;
			case kChordMin6:
				push (0); push (3); push (7); push (9); break;
			case kChordHalfDim:
				push (0); push (3); push (6); push (10); break;
			case kChordPower:
				push (0); push (7); break;
			case kChordCirc4:
				// Stack of P4s → PCs 0,5,10,3
				push (0); push (5); push (10); push (15); break;
			case kChordCirc5:
				// Stack of P5s → PCs 0,7,2,9
				push (0); push (7); push (14); push (21); break;
			case kChordNeapolitan:
				// ♭II⁶ relative to root-as-tonic: ♭2, 4, ♭6
				push (1); push (5); push (8); break;
			default:
				push (0); push (7); break;
		}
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
		return snapEqualTemperament (hz, aRef);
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

	/** Mode A Follow: detected f0 ≈ root. */
	float chooseFollowRoot () const
	{
		const float f0 = mDetectedF0 > 20.f ? mDetectedF0 : mRootHz;
		float root = f0;
		while (root >= mOutMinHz * 2.f)
			root *= 0.5f;
		while (root < mOutMinHz)
			root *= 2.f;
		while (root * 8.f > mOutMaxHz && root > mOutMinHz)
			root *= 0.5f;
		return std::clamp (root, mOutMinHz, mOutMaxHz);
	}

	/** Mode B Pattern: progression root; f0 pitch-class must be a chord tone. */
	float choosePatternRoot (const int* semis, int nInt) const
	{
		const float f0 = mDetectedF0 > 20.f ? mDetectedF0 : mRootHz;
		float bestRoot = mRootHz;
		float bestScore = 1.e9f;
		for (int i = 0; i < nInt; ++i)
		{
			const float cand = f0 / std::pow (2.f, static_cast<float> (semis[i]) / 12.f);
			if (cand < 20.f)
				continue;
			float cont = std::fabs (std::log2 (cand / std::max (20.f, mRootHz)));
			cont = std::fmod (cont, 1.f);
			cont = std::min (cont, 1.f - cont);
			float score = cont * 8.f;
			if (semis[i] == 0)
				score += 0.35f;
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
		return bestRoot;
	}

	/** Unique pitch-classes (0–11) implied by the chord pattern. */
	void chordPitchClasses (const int* semis, int nInt, int* pcs, int& nPc) const
	{
		nPc = 0;
		bool seen[12] {};
		for (int i = 0; i < nInt; ++i)
		{
			const int pc = ((semis[i] % 12) + 12) % 12;
			if (seen[pc])
				continue;
			seen[pc] = true;
			pcs[nPc++] = pc;
		}
	}

	/** All chord-tone frequencies in OutMin–OutMax (sorted ascending). */
	void collectChordTonesInRange (float rootHz, const int* semis, int nInt,
	                               float* tones, int& nTones) const
	{
		nTones = 0;
		int pcs[8] {};
		int nPc = 0;
		chordPitchClasses (semis, nInt, pcs, nPc);
		if (nPc <= 0)
			return;

		bool pcMask[12] {};
		for (int i = 0; i < nPc; ++i)
			pcMask[pcs[i]] = true;

		const double midiLo = hzToMidi (static_cast<double> (mOutMinHz));
		const double midiHi = hzToMidi (static_cast<double> (mOutMaxHz));
		const int m0 = static_cast<int> (std::floor (midiLo));
		const int m1 = static_cast<int> (std::ceil (midiHi));

		for (int m = m0; m <= m1; ++m)
		{
			const int pc = ((m % 12) + 12) % 12;
			if (!pcMask[pc])
				continue;
			float hz = static_cast<float> (midiToHz (static_cast<double> (m)));
			hz = quantizeHz (hz, rootHz);
			if (hz < mOutMinHz - 0.5f || hz > mOutMaxHz + 0.5f)
				continue;
			hz = std::clamp (hz, mOutMinHz, mOutMaxHz);
			if (nTones > 0 && std::fabs (std::log2 (hz / tones[nTones - 1])) < 0.02f)
				continue;
			if (nTones < 64)
				tones[nTones++] = hz;
		}
	}

	float minGapAbove (float belowHz, int voiceIndex) const
	{
		// Bottom interval always ≥ P5; stay wide through the low register.
		if (voiceIndex == 1)
			return kFifthRatio;
		if (belowHz < kLowRegisterHz)
			return kFifthRatio;
		// Tighter colour above ~200 Hz (minor third).
		return std::pow (2.f, 3.f / 12.f);
	}

	/**
	 * Persistent parts: assign n sorted chord tones from the pool, preferring
	 * nearest previous pitch with limited vertical leaps. Bass spacing ≥ P5.
	 */
	void assignPersistentVoices (float rootHz, const float* pool, int nPool, int n,
	                             const float* prev, float* out) const
	{
		if (n <= 0)
			return;

		auto snapToPool = [&] (float hz, float minHz) -> float {
			if (nPool <= 0)
				return std::clamp (hz, mOutMinHz, mOutMaxHz);
			float best = pool[0];
			float bestErr = 1.e9f;
			for (int i = 0; i < nPool; ++i)
			{
				if (pool[i] + 0.5f < minHz)
					continue;
				const float err = std::fabs (std::log2 (pool[i] / std::max (20.f, hz)));
				if (err < bestErr)
				{
					bestErr = err;
					best = pool[i];
				}
			}
			if (best + 0.5f < minHz)
				best = quantizeHz (minHz, rootHz);
			return std::clamp (best, mOutMinHz, mOutMaxHz);
		};

		if (nPool <= 0)
		{
			out[0] = std::clamp (prev[0] > 20.f ? prev[0] : mOutMinHz, mOutMinHz, mOutMaxHz);
			for (int v = 1; v < n; ++v)
			{
				const float minHz = out[v - 1] * minGapAbove (out[v - 1], v);
				const float guess = prev[v] > 20.f ? prev[v] : minHz;
				out[v] = std::clamp (std::max (guess, minHz), mOutMinHz, mOutMaxHz);
			}
			return;
		}

		float seed[kMaxVoices] {};
		for (int v = 0; v < n; ++v)
		{
			if (prev[v] > 20.f)
				seed[v] = prev[v];
			else
			{
				const float t = n <= 1 ? 0.f : static_cast<float> (v) / static_cast<float> (n - 1);
				const int idx = std::clamp (static_cast<int> (std::lround (t * (nPool - 1))), 0,
				                            nPool - 1);
				seed[v] = pool[idx];
			}
		}

		int used = 0;
		for (int v = 0; v < n; ++v)
		{
			const int needAbove = n - v - 1;
			const float minHz = (v == 0) ? mOutMinHz : out[v - 1] * minGapAbove (out[v - 1], v);
			float bestCost = 1.e9f;
			int bestIdx = -1;

			for (int i = used; i < nPool; ++i)
			{
				if (nPool - i - 1 < needAbove)
					break;
				if (pool[i] + 0.5f < minHz)
					continue;

				const float semis = 12.f * std::fabs (std::log2 (pool[i] / std::max (20.f, seed[v])));
				float cost = semis;
				if (semis > kMaxPreferredLeapSemis)
					cost += (semis - kMaxPreferredLeapSemis) * 1.5f;
				if (semis > 12.f)
					cost += (semis - 12.f) * 3.f;
				if (v == n - 1 && n > 1)
					cost *= 1.4f;
				if (v == 0)
					cost += 0.12f * 12.f * std::fabs (std::log2 (pool[i] / mOutMinHz));

				if (cost < bestCost)
				{
					bestCost = cost;
					bestIdx = i;
				}
			}

			if (bestIdx >= 0)
			{
				out[v] = pool[bestIdx];
				used = bestIdx + 1;
			}
			else
			{
				out[v] = snapToPool (std::max (seed[v], minHz), minHz);
				while (used < nPool && pool[used] <= out[v] * 1.001f)
					++used;
			}
		}

		std::sort (out, out + n);
		for (int v = 1; v < n; ++v)
		{
			const float minHz = out[v - 1] * minGapAbove (out[v - 1], v);
			if (out[v] < minHz)
				out[v] = snapToPool (minHz, minHz);
		}
		std::sort (out, out + n);
		for (int v = 1; v < n; ++v)
		{
			const float minHz = out[v - 1] * minGapAbove (out[v - 1], v);
			if (out[v] < minHz)
				out[v] = std::min (mOutMaxHz, minHz);
		}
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

		const int n = mVoiceCount;
		const float w = std::clamp (mFollowPatternBlend, 0.f, 1.f);

		const float followRoot = chooseFollowRoot ();
		const float patternRoot = choosePatternRoot (semis, nInt);
		const float rootHz = std::pow (
		    2.f, (1.f - w) * std::log2 (std::max (20.f, followRoot))
		             + w * std::log2 (std::max (20.f, patternRoot)));
		mRootHz = rootHz;

		float pool[64] {};
		int nPool = 0;
		collectChordTonesInRange (rootHz, semis, nInt, pool, nPool);

		float prev[kMaxVoices] {};
		for (int v = 0; v < n; ++v)
			prev[v] = mVoices[v].targetHz > 20.f ? mVoices[v].targetHz : mVoices[v].freqHz;

		float targets[kMaxVoices] {};
		assignPersistentVoices (rootHz, pool, nPool, n, prev, targets);

		// Ensure f0 pitch-class is represented when possible (Follow bias).
		if (mDetectedF0 > 20.f && nPool > 0 && w < 0.85f)
		{
			const float f0cl = std::clamp (quantizeHz (mDetectedF0, rootHz), mOutMinHz, mOutMaxHz);
			bool has = false;
			for (int v = 0; v < n; ++v)
			{
				if (std::fabs (std::log2 (targets[v] / f0cl)) < 0.04f)
				{
					has = true;
					break;
				}
			}
			if (!has)
			{
				int bestV = (n > 1) ? 1 : 0;
				float bestErr = 1.e9f;
				for (int v = (n > 1 ? 1 : 0); v < n; ++v)
				{
					const float err = std::fabs (std::log2 (targets[v] / f0cl));
					if (err < bestErr)
					{
						bestErr = err;
						bestV = v;
					}
				}
				targets[bestV] = f0cl;
				std::sort (targets, targets + n);
				for (int v = 1; v < n; ++v)
				{
					const float minHz = targets[v - 1] * minGapAbove (targets[v - 1], v);
					if (targets[v] < minHz)
						targets[v] = std::min (mOutMaxHz, minHz);
				}
			}
		}

		for (int v = 0; v < n; ++v)
		{
			mVoices[v].targetHz = targets[v];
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
	float mDetectedF1 = 0.f;
	float mOutMinHz = 82.41f;
	float mOutMaxHz = 1318.51f;
	bool mAllowSound = false;
	bool mActive = false;

	float mLfoPeriodSec = 48.f;
	double mLfoPhase = 0.0;
	float mFollowPatternBlend = 0.f; // 0 Follow … 1 Pattern
	float mLastBlendStep = -1.f;
	bool mFreezeHarmony = false;

	Voice mVoices[kMaxVoices] {};
	float mPanL[kMaxVoices] {};
	float mPanR[kMaxVoices] {};
	float mSinTable[kSinTableSize + 1] {};
	std::mt19937 mRng {0xAE04U};
	std::uniform_real_distribution<double> mDist {0.0, 1.0};
};

} // namespace AeolianUnderstory
