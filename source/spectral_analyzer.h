#pragma once

#include "display_bridge.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace AeolianUnderstory {

//------------------------------------------------------------------------
// Hopped FFT analysis: tonality, f0 in-band peaks, applause/noise gate.
//------------------------------------------------------------------------
class SpectralAnalyzer
{
public:
	static constexpr int kFftSize = 2048;
	static constexpr int kHopSize = 512;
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
		mFreq.resize (kFftSize);
		mMag.resize (kFftSize / 2);
		mTonality = 0.f;
		mGate = 0.f;
		mF0Hz = 0.f;
		mLoudness = 0.f;
		mFlatness = 1.f;
	}

	void reset ()
	{
		std::fill (mFifo.begin (), mFifo.end (), 0.f);
		mFifoPos = 0;
		mHopCounter = 0;
		mTonality = 0.f;
		mGate = 0.f;
		mF0Hz = 0.f;
	}

	void setParams (float tonalityThresh, float gateSens, float f0LowHz, float f0HighHz,
	                bool freezeOnGate)
	{
		mTonalityThresh = std::clamp (tonalityThresh, 0.f, 1.f);
		mGateSens = std::clamp (gateSens, 0.f, 1.f);
		mF0LowHz = std::max (20.f, f0LowHz);
		mF0HighHz = std::max (mF0LowHz + 10.f, f0HighHz);
		mFreezeOnGate = freezeOnGate;
	}

	/** Push mono (or mid) samples; runs analysis on hops. */
	void process (const float* mono, int numSamples, DisplaySnapshot& snapForSpectrum)
	{
		if (!mono || numSamples <= 0)
			return;

		for (int i = 0; i < numSamples; ++i)
		{
			mFifo[static_cast<size_t> (mFifoPos)] = mono[i];
			mFifoPos = (mFifoPos + 1) % kFftSize;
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
	float loudness () const { return mLoudness; }
	float flatness () const { return mFlatness; }
	bool freezeOnGate () const { return mFreezeOnGate; }
	bool shouldHarvest () const { return !(mFreezeOnGate && mGate > 0.5f); }
	float wetScale () const { return 1.f - mGate; } // fade bed toward silence when gated
	float tonalityThresh () const { return mTonalityThresh; }

private:
	void analyzeFrame (DisplaySnapshot& snap)
	{
		// Unwind FIFO into time buffer with window
		for (int i = 0; i < kFftSize; ++i)
		{
			const int idx = (mFifoPos + i) % kFftSize;
			mTime[static_cast<size_t> (i)] =
			    std::complex<float> (mFifo[static_cast<size_t> (idx)] * mWindow[static_cast<size_t> (i)],
			                         0.f);
		}

		fft (mTime, mFreq);

		double sum = 0.0;
		double logSum = 0.0;
		int logCount = 0;
		float peakMag = 0.f;
		for (int k = 1; k < kFftSize / 2; ++k)
		{
			const float re = mFreq[static_cast<size_t> (k)].real ();
			const float im = mFreq[static_cast<size_t> (k)].imag ();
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

		// Band-limited peak search for f0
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
		if (bestBin > 0 && bestMag > mean * 2.5f && mTonality > mTonalityThresh * 0.5f)
			mF0Hz = static_cast<float> (bestBin * mSampleRate / kFftSize);
		else
			mF0Hz *= 0.92f; // decay when unclear

		// Applause / mush gate: loud + spectrally flat
		const float loudNorm = std::clamp (mLoudness * 8.f, 0.f, 1.f);
		const float flatGate = mFlatness;
		const float applause =
		    loudNorm * flatGate * (0.5f + 0.5f * mGateSens);
		const float thresh = 0.35f + 0.4f * (1.f - mGateSens);
		const float targetGate = applause > thresh ? 1.f : 0.f;
		const float coeff = targetGate > mGate ? 0.08f : 0.03f; // attack faster than release
		mGate += coeff * (targetGate - mGate);

		// Push spectrogram column (log-frequency, low→high bottom→top in UI)
		pushSpectrumColumn (snap, binLow, binHigh, peakMag > 1.0e-8f ? peakMag : 1.f);
	}

	void pushSpectrumColumn (DisplaySnapshot& snap, int binLow, int binHigh, float peakMag)
	{
		const int col = snap.specWrite % DisplaySnapshot::kSpecCols;
		const int rows = DisplaySnapshot::kSpecRows;
		for (int r = 0; r < rows; ++r)
		{
			// log map across full useful spectrum (not only f0 band) for visual richness
			const float t = static_cast<float> (r) / static_cast<float> (rows - 1);
			const float minHz = 40.f;
			const float maxHz = std::min (8000.f, static_cast<float> (mSampleRate * 0.45));
			const float hz = minHz * std::pow (maxHz / minHz, t);
			const int k = std::clamp (static_cast<int> (hz * kFftSize / mSampleRate), 1, kFftSize / 2 - 1);
			float v = mMag[static_cast<size_t> (k)] / peakMag;
			v = std::clamp (v, 0.f, 1.f);
			v = std::pow (v, 0.55f); // mild gamma for visibility
			snap.spectrum[col * rows + r] = v;
		}
		snap.specWrite = (snap.specWrite + 1) % DisplaySnapshot::kSpecCols;
		snap.specFilled = std::min (snap.specFilled + 1, DisplaySnapshot::kSpecCols);
		snap.tonality = mTonality;
		snap.gate = mGate;
		snap.f0Hz = mF0Hz;
		snap.flatness = mFlatness;
		(void)binLow;
		(void)binHigh;
	}

	static void fft (const std::vector<std::complex<float>>& in,
	                 std::vector<std::complex<float>>& out)
	{
		const int n = static_cast<int> (in.size ());
		out = in;
		// Bit-reverse
		for (int i = 1, j = 0; i < n; ++i)
		{
			int bit = n >> 1;
			for (; j & bit; bit >>= 1)
				j ^= bit;
			j ^= bit;
			if (i < j)
				std::swap (out[static_cast<size_t> (i)], out[static_cast<size_t> (j)]);
		}
		for (int len = 2; len <= n; len <<= 1)
		{
			const float ang = static_cast<float> (-2.0 * kPi / len);
			const std::complex<float> wlen (std::cos (ang), std::sin (ang));
			for (int i = 0; i < n; i += len)
			{
				std::complex<float> w (1.f, 0.f);
				for (int j = 0; j < len / 2; ++j)
				{
					auto u = out[static_cast<size_t> (i + j)];
					auto v = out[static_cast<size_t> (i + j + len / 2)] * w;
					out[static_cast<size_t> (i + j)] = u + v;
					out[static_cast<size_t> (i + j + len / 2)] = u - v;
					w *= wlen;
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
	std::vector<std::complex<float>> mFreq;
	std::vector<float> mMag;

	float mTonalityThresh = 0.45f;
	float mGateSens = 0.55f;
	float mF0LowHz = 100.f;
	float mF0HighHz = 1200.f;
	bool mFreezeOnGate = true;

	float mTonality = 0.f;
	float mGate = 0.f;
	float mF0Hz = 0.f;
	float mLoudness = 0.f;
	float mFlatness = 1.f;
};

} // namespace AeolianUnderstory
