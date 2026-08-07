#pragma once

#include <atomic>
#include <cstring>

namespace AeolianUnderstory {

//------------------------------------------------------------------------
// Lock-free snapshot: waveform + grains + scrolling spectrogram columns.
//------------------------------------------------------------------------
struct DisplaySnapshot
{
	static constexpr int kBins = 512;
	static constexpr int kMaxGrains = 64;
	static constexpr int kSpecCols = 160;
	static constexpr int kSpecRows = 96;

	float bins[kBins] {}; // oldest → newest
	int numBins = 0;
	int filledHint = 0;

	struct Grain
	{
		float x0 = 0.f;
		float x1 = 0.f;
		float amp = 0.f;
		float progress = 0.f;
	};

	Grain grains[kMaxGrains] {};
	int numGrains = 0;

	// Spectrogram: column-major [col * kSpecRows + row], row 0 = low freq
	float spectrum[kSpecCols * kSpecRows] {};
	int specWrite = 0;
	int specFilled = 0;

	float tonality = 0.f;
	float gate = 0.f;
	float f0Hz = 0.f;
	float f1Hz = 0.f;
	float flatness = 0.f;
	float specMinHz = 40.f;
	float specMaxHz = 8000.f;

	float outMinHz = 82.41f;
	float outMaxHz = 1318.51f;
	int chordPattern = 0; // ChordPattern
	float followPatternBlend = 0.f; // 0 Follow … 1 Pattern
	bool freezeHarmony = false;
	bool midiMode = false;
	int voiceCount = 4;
};

class DisplayBridge
{
public:
	void publish (const DisplaySnapshot& snap)
	{
		const int write = 1 - mRead.load (std::memory_order_relaxed);
		mBuf[write] = snap;
		mRead.store (write, std::memory_order_release);
		mSeq.fetch_add (1, std::memory_order_relaxed);
	}

	bool copyLatest (DisplaySnapshot& out) const
	{
		const int idx = mRead.load (std::memory_order_acquire);
		out = mBuf[idx];
		return out.numBins > 0 || out.specFilled > 0;
	}

	uint32_t sequence () const { return mSeq.load (std::memory_order_relaxed); }

	/** Mutable working snapshot for analysis to append spectrum columns between publishes. */
	DisplaySnapshot& working () { return mWorking; }
	const DisplaySnapshot& working () const { return mWorking; }

private:
	DisplaySnapshot mBuf[2] {};
	DisplaySnapshot mWorking {};
	std::atomic<int> mRead {0};
	std::atomic<uint32_t> mSeq {0};
};

static constexpr const char* kMsgDisplayBridge = "Aeolian.DisplayBridge";
static constexpr const char* kMsgRequestDisplayBridge = "Aeolian.RequestDisplayBridge";

} // namespace AeolianUnderstory
