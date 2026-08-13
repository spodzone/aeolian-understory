#pragma once

#include "paramids.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace AeolianUnderstory {

//------------------------------------------------------------------------
// Shared normalized ↔ plain parameter mapping (processor + controller).
//------------------------------------------------------------------------

inline double normFromPlain (double plain, double minV, double maxV)
{
	if (maxV <= minV)
		return 0.0;
	return std::clamp ((plain - minV) / (maxV - minV), 0.0, 1.0);
}

inline double plainFromNorm (double norm, double minV, double maxV)
{
	return minV + std::clamp (norm, 0.0, 1.0) * (maxV - minV);
}

inline int intStepsFromNorm (double norm, int minV, int maxV)
{
	const int steps = maxV - minV;
	return minV + static_cast<int> (std::lround (std::clamp (norm, 0.0, 1.0) * steps));
}

inline double intStepsToNorm (int value, int minV, int maxV)
{
	const int steps = maxV - minV;
	return static_cast<double> (std::clamp (value, minV, maxV) - minV)
	       / static_cast<double> (steps);
}

inline int listIndexFromNorm (double norm, int count)
{
	if (count <= 1)
		return 0;
	return static_cast<int> (
	    std::lround (std::clamp (norm, 0.0, 1.0) * static_cast<double> (count - 1)));
}

inline double listIndexToNorm (int index, int count)
{
	if (count <= 1)
		return 0.0;
	return static_cast<double> (std::clamp (index, 0, count - 1))
	       / static_cast<double> (count - 1);
}

/** Map normalized 0..1 → value with log curve (slow end of travel dominates). */
inline double logMapFromNorm (double norm, double minV, double maxV)
{
	const double t = std::clamp (norm, 0.0, 1.0);
	return minV * std::pow (maxV / minV, t);
}

inline double logMapToNorm (double plain, double minV, double maxV)
{
	const double s = std::clamp (plain, minV, maxV);
	return std::log (s / minV) / std::log (maxV / minV);
}

inline int grainCountFromNorm (double norm)
{
	return intStepsFromNorm (norm, kGrainCountMin, kGrainCountMax);
}

inline double grainCountToNorm (int count)
{
	return intStepsToNorm (count, kGrainCountMin, kGrainCountMax);
}

inline int voicesFromNorm (double norm)
{
	return intStepsFromNorm (norm, kHarmonyVoicesMin, kHarmonyVoicesMax);
}

inline double voicesToNorm (int count)
{
	return intStepsToNorm (count, kHarmonyVoicesMin, kHarmonyVoicesMax);
}

inline double changeSpeedSecFromNorm (double norm)
{
	return logMapFromNorm (norm, kChordChangeMinSec, kChordChangeMaxSec);
}

inline double changeSpeedNormFromSec (double sec)
{
	return logMapToNorm (sec, kChordChangeMinSec, kChordChangeMaxSec);
}

inline double followPatternLfoSecFromNorm (double norm)
{
	return logMapFromNorm (norm, kFollowPatternLfoMinSec, kFollowPatternLfoMaxSec);
}

inline double followPatternLfoNormFromSec (double sec)
{
	return logMapToNorm (sec, kFollowPatternLfoMinSec, kFollowPatternLfoMaxSec);
}

//------------------------------------------------------------------------
// Chord enable mask (bit i ↔ pattern index / kChordParamIds[i]).
//------------------------------------------------------------------------

static constexpr int kChordParamIds[kNumChordPatterns] = {
    kChordSus4Id,    kChordAdd9Id, kChordAdd2Id, kChord11Id,     kChordDimId,
    kChordMajId,     kChordMinId,  kChordSus7Id, kChordAugId,    kChordSus2Id,
    kChordMaj7Id,    kChord6Id,    kChordMin6Id, kChordHalfDimId, kChordPowerId,
    kChordCirc4Id,   kChordCirc5Id, kChordNeapolitanId};

inline uint32_t packChordMask (const bool* enabled, int count = kNumChordPatterns)
{
	uint32_t mask = 0;
	const int n = std::min (count, kNumChordPatterns);
	for (int i = 0; i < n; ++i)
		if (enabled[i])
			mask |= (1u << i);
	return mask;
}

inline void unpackChordMask (uint32_t mask, bool* enabled, int count = kNumChordPatterns)
{
	const int n = std::min (count, kNumChordPatterns);
	for (int i = 0; i < n; ++i)
		enabled[i] = (mask & (1u << i)) != 0;
}

inline bool chordParamIndex (int paramId, int& outIndex)
{
	for (int i = 0; i < kNumChordPatterns; ++i)
	{
		if (kChordParamIds[i] == paramId)
		{
			outIndex = i;
			return true;
		}
	}
	return false;
}

} // namespace AeolianUnderstory
