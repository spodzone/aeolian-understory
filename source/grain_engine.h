#pragma once

#include "display_bridge.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

namespace AeolianUnderstory {

//------------------------------------------------------------------------
// Stereo ring buffer + pool of texture grains (Milestone 1).
//------------------------------------------------------------------------
class GrainEngine
{
public:
	static constexpr int kMaxGrains = 64;
	static constexpr int kEnvLutSize = 256;
	static constexpr double kPi = 3.14159265358979323846;

	void prepare (double sampleRate, float bufferSeconds)
	{
		mSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
		const int capacity = std::max (1, static_cast<int> (mSampleRate * bufferSeconds));
		mBufferL.assign (static_cast<size_t> (capacity), 0.f);
		mBufferR.assign (static_cast<size_t> (capacity), 0.f);
		mCapacity = capacity;
		mWrite = 0;
		mFilled = 0;
		mSpawnAccumulator = 0.0;
		mActiveCount = 0;
		for (auto& g : mGrains)
			g.active = false;
		rebuildEnvLut ();
	}

	void reset ()
	{
		std::fill (mBufferL.begin (), mBufferL.end (), 0.f);
		std::fill (mBufferR.begin (), mBufferR.end (), 0.f);
		mWrite = 0;
		mFilled = 0;
		mSpawnAccumulator = 0.0;
		mActiveCount = 0;
		for (auto& g : mGrains)
			g.active = false;
	}

	void setParams (int grainCount, float sizeMs, float densityHz, float position,
	                float jitter, float envelope, float smear)
	{
		mGrainCount = std::clamp (grainCount, 1, kMaxGrains);
		mSizeMs = sizeMs;
		mDensityHz = densityHz;
		mPosition = std::clamp (position, 0.f, 1.f);
		mJitter = std::clamp (jitter, 0.f, 1.f);
		const float env = std::clamp (envelope, 0.f, 1.f);
		if (std::fabs (env - mEnvelope) > 1.0e-4f)
		{
			mEnvelope = env;
			rebuildEnvLut ();
		}
		else
			mEnvelope = env;
		mSmear = std::max (1.f, smear);
	}

	void setHarvestEnabled (bool enabled) { mHarvestEnabled = enabled; }
	void setWetScale (float scale) { mWetScale = std::clamp (scale, 0.f, 1.f); }

	/** Write one stereo input frame into the ring, then render wet stereo. */
	void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples)
	{
		if (mCapacity <= 0 || !outL || !outR)
			return;

		const float wetScale = mWetScale;
		for (int i = 0; i < numSamples; ++i)
		{
			const float dryL = inL ? inL[i] : 0.f;
			const float dryR = inR ? inR[i] : dryL;

			mBufferL[static_cast<size_t> (mWrite)] = dryL;
			mBufferR[static_cast<size_t> (mWrite)] = dryR;
			++mWrite;
			if (mWrite >= mCapacity)
				mWrite = 0;
			if (mFilled < mCapacity)
				++mFilled;

			if (mHarvestEnabled)
				maybeSpawn ();

			float wetL = 0.f;
			float wetR = 0.f;
			renderGrains (wetL, wetR);

			outL[i] = wetL * wetScale;
			outR[i] = wetR * wetScale;
		}
	}

	/** Update waveform + grain fields; preserves spectrogram columns already in snap. */
	void fillDisplaySnapshot (DisplaySnapshot& snap) const
	{
		snap.numBins = 0;
		snap.numGrains = 0;
		snap.filledHint = 0;
		if (mCapacity <= 0 || mFilled <= 0)
			return;

		const int bins = DisplaySnapshot::kBins;
		snap.numBins = bins;
		snap.filledHint = mFilled;

		const int latest = (mWrite - 1 + mCapacity) % mCapacity;
		const int filled = mFilled;

		for (int b = 0; b < bins; ++b)
		{
			const int ageMax = filled - 1;
			const int age0 = ageMax - (b * ageMax) / (bins - 1);
			const int age1 = (b + 1 < bins) ? (ageMax - ((b + 1) * ageMax) / (bins - 1)) : age0;
			const int aLo = std::min (age0, age1);
			const int aHi = std::max (age0, age1);

			float peak = 0.f;
			for (int age = aLo; age <= aHi; ++age)
			{
				const int idx = (latest - age + mCapacity) % mCapacity;
				const float l = mBufferL[static_cast<size_t> (idx)];
				const float r = mBufferR[static_cast<size_t> (idx)];
				peak = std::max (peak, std::max (std::fabs (l), std::fabs (r)));
			}
			snap.bins[b] = peak;
		}

		int gCount = 0;
		for (const auto& g : mGrains)
		{
			if (!g.active || gCount >= DisplaySnapshot::kMaxGrains)
				continue;

			const double t = std::clamp (g.age / g.length, 0.0, 1.0);
			const float env = envAt (static_cast<float> (t));
			const float amp = env * g.gain;

			const float xCentre = ringIndexToNormX (g.srcPos, latest, filled);
			const double srcWindow = std::max (8.0, (mSizeMs * 0.001) * mSampleRate);
			const float halfNorm = static_cast<float> (srcWindow * 0.5 / static_cast<double> (filled));
			float x0 = std::clamp (xCentre - halfNorm, 0.f, 1.f);
			float x1 = std::clamp (xCentre + halfNorm, 0.f, 1.f);
			if (x1 < x0)
				std::swap (x0, x1);

			snap.grains[gCount].x0 = x0;
			snap.grains[gCount].x1 = std::max (x1, x0 + 0.002f);
			snap.grains[gCount].amp = amp;
			snap.grains[gCount].progress = static_cast<float> (t);
			++gCount;
		}
		snap.numGrains = gCount;
	}

private:
	struct Grain
	{
		bool active = false;
		double age = 0.0;
		double length = 1.0;
		double srcPos = 0.0;
		double srcInc = 1.0;
		float gain = 1.f;
		float panL = 0.7071f;
		float panR = 0.7071f;
	};

	void maybeSpawn ()
	{
		if (mFilled < 64 || mActiveCount >= mGrainCount)
			return;

		mSpawnAccumulator += mDensityHz / mSampleRate;
		while (mSpawnAccumulator >= 1.0 && mActiveCount < mGrainCount)
		{
			mSpawnAccumulator -= 1.0;
			spawnGrain ();
		}
	}

	void spawnGrain ()
	{
		Grain* slot = nullptr;
		for (auto& g : mGrains)
		{
			if (!g.active)
			{
				slot = &g;
				break;
			}
		}
		if (!slot)
			return;

		const double sizeSamples = std::max (8.0, (mSizeMs * 0.001) * mSampleRate);
		const double length = sizeSamples * static_cast<double> (mSmear);
		const double srcSpan = sizeSamples;

		const double maxLookback = static_cast<double> (mFilled - 1);
		const double centreLookback = mPosition * maxLookback;
		const double jitterSpan = mJitter * maxLookback;
		const double lookback =
		    std::clamp (centreLookback + (nextRand () * 2.0 - 1.0) * jitterSpan, 0.0, maxLookback);

		const double latest = static_cast<double> ((mWrite - 1 + mCapacity) % mCapacity);
		double start = latest - lookback;
		while (start < 0.0)
			start += mCapacity;

		{
			const double earliestAllowed = latest - maxLookback + 1.0;
			start = std::clamp (start, earliestAllowed, latest);
		}

		while (start < 0.0)
			start += mCapacity;
		start = std::fmod (start, static_cast<double> (mCapacity));

		slot->active = true;
		slot->age = 0.0;
		slot->length = length;
		slot->srcPos = start;
		slot->srcInc = srcSpan / length;
		slot->gain = 0.6f + 0.4f * static_cast<float> (nextRand ());

		const float pan = static_cast<float> (nextRand () * 2.0 - 1.0);
		const float angle = (pan * 0.5f + 0.5f) * static_cast<float> (0.5 * kPi);
		slot->panL = std::cos (angle);
		slot->panR = std::sin (angle);
		++mActiveCount;
	}

	void renderGrains (float& wetL, float& wetR)
	{
		if (mActiveCount <= 0)
			return;

		const int cap = mCapacity;
		for (auto& g : mGrains)
		{
			if (!g.active)
				continue;

			const double t = g.age / g.length;
			if (t >= 1.0)
			{
				g.active = false;
				--mActiveCount;
				continue;
			}

			const float env = envAt (static_cast<float> (t));
			float sL = 0.f;
			float sR = 0.f;
			readInterpolated (g.srcPos, sL, sR);

			const float a = env * g.gain;
			wetL += sL * a * g.panL;
			wetR += sR * a * g.panR;

			g.age += 1.0;
			g.srcPos += g.srcInc;
			if (g.srcPos >= cap)
				g.srcPos -= cap;
		}

		wetL = softClip (wetL * 0.85f);
		wetR = softClip (wetR * 0.85f);
	}

	/** Cheaper than tanh; similar soft ceiling for dense grain clouds. */
	static float softClip (float x)
	{
		const float ax = std::fabs (x);
		return x * (27.f + ax) / (27.f + 9.f * ax);
	}

	static float softRect (float t)
	{
		constexpr float edge = 0.1f;
		if (t < edge)
			return 0.5f * (1.f - std::cos (static_cast<float> (kPi) * (t / edge)));
		if (t > 1.f - edge)
			return 0.5f * (1.f - std::cos (static_cast<float> (kPi) * ((1.f - t) / edge)));
		return 1.f;
	}

	void rebuildEnvLut ()
	{
		for (int i = 0; i < kEnvLutSize; ++i)
		{
			const float t = static_cast<float> (i) / static_cast<float> (kEnvLutSize - 1);
			const float hann = static_cast<float> (0.5 * (1.0 - std::cos (2.0 * kPi * t)));
			mEnvLut[static_cast<size_t> (i)] =
			    (1.f - mEnvelope) * softRect (t) + mEnvelope * hann;
		}
	}

	float envAt (float t) const
	{
		t = std::clamp (t, 0.f, 1.f);
		const float x = t * static_cast<float> (kEnvLutSize - 1);
		const int i0 = static_cast<int> (x);
		const int i1 = std::min (i0 + 1, kEnvLutSize - 1);
		const float frac = x - static_cast<float> (i0);
		return mEnvLut[static_cast<size_t> (i0)]
		       + (mEnvLut[static_cast<size_t> (i1)] - mEnvLut[static_cast<size_t> (i0)]) * frac;
	}

	void readInterpolated (double pos, float& l, float& r) const
	{
		int i0 = static_cast<int> (pos);
		if (i0 >= mCapacity)
			i0 %= mCapacity;
		else if (i0 < 0)
			i0 = (i0 % mCapacity + mCapacity) % mCapacity;
		int i1 = i0 + 1;
		if (i1 >= mCapacity)
			i1 = 0;
		const float frac = static_cast<float> (pos - std::floor (pos));
		const float a0 = mBufferL[static_cast<size_t> (i0)];
		const float a1 = mBufferL[static_cast<size_t> (i1)];
		const float b0 = mBufferR[static_cast<size_t> (i0)];
		const float b1 = mBufferR[static_cast<size_t> (i1)];
		l = a0 + (a1 - a0) * frac;
		r = b0 + (b1 - b0) * frac;
	}

	float ringIndexToNormX (double pos, int latest, int filled) const
	{
		if (filled <= 1)
			return 1.f;
		int idx = static_cast<int> (std::floor (pos)) % mCapacity;
		if (idx < 0)
			idx += mCapacity;
		int age = (latest - idx + mCapacity) % mCapacity;
		if (age >= filled)
			age = filled - 1;
		return 1.f - static_cast<float> (age) / static_cast<float> (filled - 1);
	}

	double nextRand () { return mDist (mRng); }

	double mSampleRate = 44100.0;
	int mCapacity = 0;
	int mWrite = 0;
	int mFilled = 0;
	std::vector<float> mBufferL;
	std::vector<float> mBufferR;

	Grain mGrains[kMaxGrains] {};
	int mActiveCount = 0;
	int mGrainCount = 20;
	float mSizeMs = 80.f;
	float mDensityHz = 12.f;
	float mPosition = 0.35f;
	float mJitter = 0.25f;
	float mEnvelope = 1.f;
	float mSmear = 1.5f;
	float mEnvLut[kEnvLutSize] {};
	double mSpawnAccumulator = 0.0;
	bool mHarvestEnabled = true;
	float mWetScale = 1.f;

	std::mt19937 mRng {0xAE01U};
	std::uniform_real_distribution<double> mDist {0.0, 1.0};
};

} // namespace AeolianUnderstory
