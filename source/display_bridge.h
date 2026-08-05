#pragma once

#include <atomic>
#include <cstring>

namespace AeolianUnderstory {

//------------------------------------------------------------------------
// Lock-free snapshot of ring-buffer waveform + active texture grains for the UI.
// Audio thread publishes; UI thread copies the latest published buffer.
//------------------------------------------------------------------------
struct DisplaySnapshot
{
	static constexpr int kBins = 512;
	static constexpr int kMaxGrains = 64;

	float bins[kBins] {}; // oldest → newest (mono peak magnitudes 0..1-ish)
	int numBins = 0;
	int filledHint = 0;

	struct Grain
	{
		float x0 = 0.f; // 0 = oldest edge, 1 = newest edge
		float x1 = 0.f;
		float amp = 0.f; // current envelope * gain
		float progress = 0.f; // 0..1 through grain lifetime
	};

	Grain grains[kMaxGrains] {};
	int numGrains = 0;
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
		return out.numBins > 0;
	}

	uint32_t sequence () const { return mSeq.load (std::memory_order_relaxed); }

private:
	DisplaySnapshot mBuf[2] {};
	std::atomic<int> mRead {0};
	std::atomic<uint32_t> mSeq {0};
};

static constexpr const char* kMsgDisplayBridge = "Aeolian.DisplayBridge";
static constexpr const char* kMsgRequestDisplayBridge = "Aeolian.RequestDisplayBridge";

} // namespace AeolianUnderstory
