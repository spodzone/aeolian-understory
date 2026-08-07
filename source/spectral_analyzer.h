#pragma once

#include "display_bridge.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace AeolianUnderstory {

//------------------------------------------------------------------------
// Hopped FFT analysis: tonality, f0/f1 in-band peaks, applause/noise gate.
//------------------------------------------------------------------------
class SpectralAnalyzer
{
public:
	static constexpr int kFftSize = 2048;
	static constexpr int kHopSize = 512;
	static constexpr int kMaxPeaks = 8;
	static constexpr double kPi = 3.14159265358979323846;

	void prepare (double sampleRate)
	{
		mSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
		mFifo.assign (kFftSize, 0.f);
		mFifoPos = 0;
		mHopCounter = 0;
		mWindow.resize (kFftSize);
		for (int i = 0; i < kFftSize; ++i)
			mWindow[static_cast<size_t> (i)] =
			    static_cast<float> (0.5 * (1.0 - std::cos (2.0 * kPi * i / (kFftSize - 1))));
		mTime.resize (kFftSize);
		mMag.resize (kFftSize / 2);
		buildTwiddles ();
		buildSpecBinMap ();
		mTonality = 0.f;
		mGate = 0.f;
		mF0Hz = 0.f;
		mF0Log = 0.f;
		mF1Hz = 0.f;
		mF1Log = 0.f;
		mLoudness = 0.f;
		mFlatness = 1.f;
		mPeakCount = 0;
	}

	void reset ()
	{
		std::fill (mFifo.begin (), mFifo.end (), 0.f);
		mFifoPos = 0;
		mHopCounter = 0;
		mTonality = 0.f;
		mGate = 0.f;
		mF0Hz = 0.f;
		mF0Log = 0.f;
		mF1Hz = 0.f;
		mF1Log = 0.f;
		mPeakCount = 0;
	}

	void setParams (float tonalityThresh, float gateSens, float f0LowHz, float f0HighHz,
	                bool freezeOnGate, float f0SmoothMs)
	{
		mTonalityThresh = std::clamp (tonalityThresh, 0.f, 1.f);
		mGateSens = std::clamp (gateSens, 0.f, 1.f);
		mF0LowHz = std::max (20.f, f0LowHz);
		mF0HighHz = std::max (mF0LowHz + 10.f, f0HighHz);
		mFreezeOnGate = freezeOnGate;
		mF0SmoothMs = std::clamp (f0SmoothMs, 10.f, 500.f);
	}

	/** Push mono (or mid) samples; runs analysis on hops. */
	void process (const float* mono, int numSamples, DisplaySnapshot& snapForSpectrum)
	{
		if (!mono || numSamples <= 0)
			return;

		for (int i = 0; i < numSamples; ++i)
		{
			mFifo[static_cast<size_t> (mFifoPos)] = mono[i];
			mFifoPos = (mFifoPos + 1) & (kFftSize - 1); // kFftSize is power of two
			if (++mHopCounter >= kHopSize)
			{
				mHopCounter = 0;
				analyzeFrame (snapForSpectrum);
			}
		}
	}

	float tonality () const { return mTonality; }
	float gate () const { return mGate; }
	float f0Hz () const { return mF0Hz; }
	/** Second most prominent in-band peak (0 if none). */
	float f1Hz () const { return mF1Hz; }
	float loudness () const { return mLoudness; }
	float flatness () const { return mFlatness; }
	bool freezeOnGate () const { return mFreezeOnGate; }
	bool shouldHarvest () const { return !(mFreezeOnGate && mGate > 0.5f); }
	float wetScale () const { return 1.f - mGate; } // fade bed toward silence when gated
	float tonalityThresh () const { return mTonalityThresh; }

	int peakCount () const { return mPeakCount; }
	const float* peakHz () const { return mPeakHz; }

private:
	void buildTwiddles ()
	{
		mTwiddles.clear ();
		for (int len = 2; len <= kFftSize; len <<= 1)
		{
			std::vector<std::complex<float>> stage (static_cast<size_t> (len / 2));
			const float ang = static_cast<float> (-2.0 * kPi / len);
			const std::complex<float> wlen (std::cos (ang), std::sin (ang));
			std::complex<float> w (1.f, 0.f);
			for (int j = 0; j < len / 2; ++j)
			{
				stage[static_cast<size_t> (j)] = w;
				w *= wlen;
			}
			mTwiddles.push_back (std::move (stage));
		}
	}

	void buildSpecBinMap ()
	{
		const int rows = DisplaySnapshot::kSpecRows;
		const float minHz = 40.f;
		const float maxHz = std::min (8000.f, static_cast<float> (mSampleRate * 0.45));
		mSpecMinHz = minHz;
		mSpecMaxHz = maxHz;
		for (int r = 0; r < rows; ++r)
		{
			const float t = static_cast<float> (r) / static_cast<float> (rows - 1);
			const float hz = minHz * std::pow (maxHz / minHz, t);
			mSpecBin[static_cast<size_t> (r)] =
			    std::clamp (static_cast<int> (hz * kFftSize / mSampleRate), 1, kFftSize / 2 - 1);
		}
	}

	void analyzeFrame (DisplaySnapshot& snap)
	{
		// Unwind FIFO into time buffer with window (in-place FFT target)
		double energy = 0.0;
		for (int i = 0; i < kFftSize; ++i)
		{
			const int idx = (mFifoPos + i) & (kFftSize - 1);
			const float x = mFifo[static_cast<size_t> (idx)];
			energy += static_cast<double> (x) * static_cast<double> (x);
			mTime[static_cast<size_t> (i)] =
			    std::complex<float> (x * mWindow[static_cast<size_t> (i)], 0.f);
		}
		mRms = static_cast<float> (std::sqrt (energy / kFftSize));

		fftInPlace (mTime);

		double sum = 0.0;
		double logSum = 0.0;
		int logCount = 0;
		float peakMag = 0.f;
		for (int k = 1; k < kFftSize / 2; ++k)
		{
			const float re = mTime[static_cast<size_t> (k)].real ();
			const float im = mTime[static_cast<size_t> (k)].imag ();
			// Avoid sqrt for peak search / flatness: store |z|, but compute via hypot once
			const float mag = std::sqrt (re * re + im * im);
			mMag[static_cast<size_t> (k)] = mag;
			sum += mag;
			if (mag > 1.0e-12f)
			{
				logSum += std::log (static_cast<double> (mag));
				++logCount;
			}
			peakMag = std::max (peakMag, mag);
		}

		const float mean = static_cast<float> (sum / (kFftSize / 2 - 1));
		mLoudness = mean;
		if (logCount > 0 && mean > 1.0e-12f)
		{
			const float geo = static_cast<float> (std::exp (logSum / logCount));
			mFlatness = std::clamp (geo / mean, 0.f, 1.f);
		}
		else
			mFlatness = 1.f;

		// Tonality ~ peakiness (inverse flatness), smoothed
		const float peakiness = 1.f - mFlatness;
		mTonality += 0.15f * (peakiness - mTonality);

		// Band-limited peak search for f0 (strongest) and f1 (second)
		const int binLow =
		    std::max (1, static_cast<int> (mF0LowHz * kFftSize / mSampleRate));
		const int binHigh =
		    std::min (kFftSize / 2 - 1, static_cast<int> (mF0HighHz * kFftSize / mSampleRate));
		float bestMag = 0.f;
		int bestBin = 0;
		for (int k = binLow; k <= binHigh; ++k)
		{
			if (mMag[static_cast<size_t> (k)] > bestMag)
			{
				bestMag = mMag[static_cast<size_t> (k)];
				bestBin = k;
			}
		}

		// Second peak: local max, away from f0 (~1 semitone+), next-loudest
		constexpr int kMinBinGap = 4;
		float secondMag = 0.f;
		int secondBin = 0;
		for (int k = binLow + 1; k < binHigh; ++k)
		{
			const float m = mMag[static_cast<size_t> (k)];
			if (m < mean * 1.8f || m <= secondMag)
				continue;
			if (m < mMag[static_cast<size_t> (k - 1)] || m <= mMag[static_cast<size_t> (k + 1)])
				continue;
			if (bestBin > 0 && std::abs (k - bestBin) < kMinBinGap)
				continue;
			secondMag = m;
			secondBin = k;
		}

		const float hopSec = static_cast<float> (kHopSize / mSampleRate);
		const float tau = std::max (0.001f, mF0SmoothMs * 0.001f);
		const float a = 1.f - std::exp (-hopSec / tau);
		const float aHold = 1.f - std::exp (-hopSec / (tau * 4.f));

		if (bestBin > 0 && bestMag > mean * 2.5f && mTonality > mTonalityThresh * 0.5f)
		{
			const float instant = static_cast<float> (bestBin * mSampleRate / kFftSize);
			if (mF0Hz < 20.f)
			{
				mF0Hz = instant;
				mF0Log = std::log2 (instant);
			}
			else
			{
				const float targetLog = std::log2 (instant);
				mF0Log += a * (targetLog - mF0Log);
				mF0Hz = std::pow (2.f, mF0Log);
			}
		}
		else if (mF0Hz > 20.f)
		{
			mF0Hz *= (1.f - 0.15f * aHold);
			if (mF0Hz > 20.f)
				mF0Log = std::log2 (mF0Hz);
			else
			{
				mF0Hz = 0.f;
				mF0Log = 0.f;
			}
		}

		// f1: require a real second peak and a locked f0
		if (secondBin > 0 && secondMag > mean * 2.0f && mF0Hz > 20.f
		    && mTonality > mTonalityThresh * 0.5f)
		{
			const float instant = static_cast<float> (secondBin * mSampleRate / kFftSize);
			if (mF1Hz < 20.f)
			{
				mF1Hz = instant;
				mF1Log = std::log2 (instant);
			}
			else
			{
				const float targetLog = std::log2 (instant);
				mF1Log += a * (targetLog - mF1Log);
				mF1Hz = std::pow (2.f, mF1Log);
			}
		}
		else if (mF1Hz > 20.f)
		{
			mF1Hz *= (1.f - 0.2f * aHold);
			if (mF1Hz > 20.f)
				mF1Log = std::log2 (mF1Hz);
			else
			{
				mF1Hz = 0.f;
				mF1Log = 0.f;
			}
		}
		if (mF0Hz < 20.f)
		{
			mF1Hz = 0.f;
			mF1Log = 0.f;
		}

		extractTopPeaks (binLow, binHigh, mean);

		// Applause / mush gate: loud + spectrally flat
		const float loudNorm = std::clamp (mRms * 6.f, 0.f, 1.f);
		const float flatness = mFlatness;
		// Higher Gate Sens → easier to trip
		const float applause = loudNorm * flatness;
		const float thresh = 0.55f - 0.45f * mGateSens; // sens 0→0.55, sens 1→0.10
		const float targetGate = (applause > thresh && flatness > (0.45f - 0.25f * mGateSens))
		                             ? 1.f
		                             : 0.f;
		const float coeff = targetGate > mGate ? 0.12f : 0.04f;
		mGate += coeff * (targetGate - mGate);

		// Push spectrogram column (log-frequency, low→high bottom→top in UI)
		pushSpectrumColumn (snap, peakMag > 1.0e-8f ? peakMag : 1.f);
	}

	void extractTopPeaks (int binLow, int binHigh, float mean)
	{
		struct Cand
		{
			int bin = 0;
			float mag = 0.f;
		};
		Cand cands[64] {};
		int nCand = 0;

		for (int k = binLow + 1; k < binHigh; ++k)
		{
			const float m = mMag[static_cast<size_t> (k)];
			if (m < mean * 1.8f)
				continue;
			if (m >= mMag[static_cast<size_t> (k - 1)] && m > mMag[static_cast<size_t> (k + 1)])
			{
				if (nCand < 64)
					cands[nCand++] = {k, m};
			}
		}

		std::sort (cands, cands + nCand, [] (const Cand& a, const Cand& b) { return a.mag > b.mag; });

		mPeakCount = 0;
		constexpr int kMinBinGap = 4; // ~86 Hz at 44.1k / 2048
		for (int i = 0; i < nCand && mPeakCount < kMaxPeaks; ++i)
		{
			bool near = false;
			for (int j = 0; j < mPeakCount; ++j)
			{
				const int existingBin =
				    static_cast<int> (mPeakHz[j] * kFftSize / mSampleRate + 0.5);
				if (std::abs (cands[i].bin - existingBin) < kMinBinGap)
				{
					near = true;
					break;
				}
			}
			if (near)
				continue;
			mPeakHz[mPeakCount] =
			    static_cast<float> (cands[i].bin * mSampleRate / kFftSize);
			mPeakMag[mPeakCount] = cands[i].mag;
			++mPeakCount;
		}

		// Keep peaks sorted low→high for voice assignment
		for (int i = 0; i < mPeakCount; ++i)
		{
			for (int j = i + 1; j < mPeakCount; ++j)
			{
				if (mPeakHz[j] < mPeakHz[i])
				{
					std::swap (mPeakHz[i], mPeakHz[j]);
					std::swap (mPeakMag[i], mPeakMag[j]);
				}
			}
		}
	}

	void pushSpectrumColumn (DisplaySnapshot& snap, float peakMag)
	{
		const int col = snap.specWrite % DisplaySnapshot::kSpecCols;
		const int rows = DisplaySnapshot::kSpecRows;
		const float invPeak = 1.f / peakMag;
		for (int r = 0; r < rows; ++r)
		{
			const int k = mSpecBin[static_cast<size_t> (r)];
			float v = mMag[static_cast<size_t> (k)] * invPeak;
			v = std::clamp (v, 0.f, 1.f);
			v = std::pow (v, 0.55f); // mild gamma for visibility
			snap.spectrum[col * rows + r] = v;
		}
		snap.specWrite = (snap.specWrite + 1) % DisplaySnapshot::kSpecCols;
		snap.specFilled = std::min (snap.specFilled + 1, DisplaySnapshot::kSpecCols);
		snap.tonality = mTonality;
		snap.gate = mGate;
		snap.f0Hz = mF0Hz;
		snap.f1Hz = mF1Hz;
		snap.flatness = mFlatness;
		snap.specMinHz = mSpecMinHz;
		snap.specMaxHz = mSpecMaxHz;
	}

	void fftInPlace (std::vector<std::complex<float>>& a) const
	{
		const int n = kFftSize;
		// Bit-reverse permutation
		for (int i = 1, j = 0; i < n; ++i)
		{
			int bit = n >> 1;
			for (; j & bit; bit >>= 1)
				j ^= bit;
			j ^= bit;
			if (i < j)
				std::swap (a[static_cast<size_t> (i)], a[static_cast<size_t> (j)]);
		}

		int stageIdx = 0;
		for (int len = 2; len <= n; len <<= 1, ++stageIdx)
		{
			const auto& tw = mTwiddles[static_cast<size_t> (stageIdx)];
			const int half = len / 2;
			for (int i = 0; i < n; i += len)
			{
				for (int j = 0; j < half; ++j)
				{
					auto u = a[static_cast<size_t> (i + j)];
					auto v = a[static_cast<size_t> (i + j + half)] * tw[static_cast<size_t> (j)];
					a[static_cast<size_t> (i + j)] = u + v;
					a[static_cast<size_t> (i + j + half)] = u - v;
				}
			}
		}
	}

	double mSampleRate = 44100.0;
	std::vector<float> mFifo;
	int mFifoPos = 0;
	int mHopCounter = 0;
	std::vector<float> mWindow;
	std::vector<std::complex<float>> mTime;
	std::vector<std::vector<std::complex<float>>> mTwiddles;
	std::vector<float> mMag;
	int mSpecBin[DisplaySnapshot::kSpecRows] {};
	float mSpecMinHz = 40.f;
	float mSpecMaxHz = 8000.f;

	float mTonalityThresh = 0.45f;
	float mGateSens = 0.55f;
	float mF0LowHz = 100.f;
	float mF0HighHz = 1200.f;
	bool mFreezeOnGate = true;
	float mF0SmoothMs = 50.f;

	float mTonality = 0.f;
	float mGate = 0.f;
	float mF0Hz = 0.f;
	float mF0Log = 0.f;
	float mF1Hz = 0.f;
	float mF1Log = 0.f;
	float mLoudness = 0.f;
	float mFlatness = 1.f;
	float mRms = 0.f;

	float mPeakHz[kMaxPeaks] {};
	float mPeakMag[kMaxPeaks] {};
	int mPeakCount = 0;
};

} // namespace AeolianUnderstory
