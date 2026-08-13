#pragma once

// VST3 unit IDs (kRootUnitId == 0 in the SDK)
enum
{
	kTextureUnitId = 1,
	kHarmonyUnitId = 2
};

enum
{
	kMixId = 0,
	kBypassId,
	kGrainCountId,
	kGrainSizeId,
	kDensityId,
	kPositionId,
	kJitterId,
	kEnvelopeId,
	kSmearId,

	// Milestone 3 — spectral / gate (Harmony column)
	kTonalityId, // read-only meter
	kGateAmountId, // read-only meter
	kTonalityThreshId,
	kGateSensId,
	kFreezeOnGateId,
	kF0LowId,
	kF0HighId,

	// Milestone 4 — harmony voices / chords / quantize
	kHarmonyVoicesId,
	kChordChangeSpeedId,
	kQuantizeModeId,
	kWaveformModeId,
	kChordSus4Id,
	kChordAdd9Id,
	kChordAdd2Id,
	kChord11Id,
	kChordDimId,
	kChordMajId,
	kChordMinId,
	kChordSus7Id,
	kChordAugId,
	kHarmonyMixId,
	kOutMinId,
	kOutMaxId,
	kF0SmoothId,
	kFollowPatternLfoId,
	kFreezeHarmonyId,

	// Extra ambient patterns (appended — do not reorder earlier IDs)
	kChordSus2Id,
	kChordMaj7Id,
	kChord6Id,
	kChordMin6Id,
	kChordHalfDimId,
	kChordPowerId,
	kChordCirc4Id,
	kChordCirc5Id,
	kChordNeapolitanId,

	kNumParameters
};

// Plain-value ranges (host UI / RangeParameter)
static constexpr int kGrainCountMin = 1;
static constexpr int kGrainCountMax = 64;
static constexpr int kGrainCountDefault = 20;

static constexpr double kGrainSizeMinMs = 10.0;
static constexpr double kGrainSizeMaxMs = 400.0;
static constexpr double kGrainSizeDefaultMs = 80.0;

static constexpr double kDensityMinHz = 1.0;
static constexpr double kDensityMaxHz = 40.0;
static constexpr double kDensityDefaultHz = 12.0;

static constexpr double kPositionDefault = 0.35;
static constexpr double kJitterDefault = 0.25;
static constexpr double kEnvelopeDefault = 1.0;
static constexpr double kSmearMin = 1.0;
static constexpr double kSmearMax = 4.0;
static constexpr double kSmearDefault = 1.5;

static constexpr double kMixDefault = 0.65;
static constexpr double kHarmonyMixDefault = 0.45;
static constexpr float kRingBufferSeconds = 2.0f;

static constexpr double kTonalityThreshDefault = 0.45;
static constexpr double kGateSensDefault = 0.55;
static constexpr double kF0LowMinHz = 40.0;
static constexpr double kF0LowMaxHz = 400.0;
static constexpr double kF0LowDefaultHz = 100.0;
static constexpr double kF0HighMinHz = 200.0;
static constexpr double kF0HighMaxHz = 2000.0;
static constexpr double kF0HighDefaultHz = 1200.0;

static constexpr double kF0SmoothMinMs = 10.0;
static constexpr double kF0SmoothMaxMs = 500.0;
static constexpr double kF0SmoothDefaultMs = 50.0;

// Output register for harmony voices (E2–E6 defaults)
static constexpr double kOutMinMinHz = 40.0;
static constexpr double kOutMinMaxHz = 400.0;
static constexpr double kOutMinDefaultHz = 82.40688922867276; // E2
static constexpr double kOutMaxMinHz = 200.0;
static constexpr double kOutMaxMaxHz = 4000.0;
static constexpr double kOutMaxDefaultHz = 1318.5102276514797; // E6

static constexpr int kHarmonyVoicesMin = 1;
static constexpr int kHarmonyVoicesMax = 7;
static constexpr int kHarmonyVoicesDefault = 4;

static constexpr double kChordChangeMinSec = 4.0;
static constexpr double kChordChangeMaxSec = 90.0;
static constexpr double kChordChangeDefaultSec = 20.0;

static constexpr int kQuantizeModeCount = 7;
static constexpr int kQuantizeModeDefault = 1; // equal tempered

static constexpr int kWaveformModeCount = 4;
static constexpr int kWaveformModeDefault = 0; // sine

// Must match ChordPattern enum length in harmony_engine.h
static constexpr int kNumChordPatterns = 18;

// GM melodic programs (0-based) for MIDI out string ensemble defaults
static constexpr int kGmViolin = 40;
static constexpr int kGmCello = 42;
static constexpr int kGmContrabass = 43;

// Milestone 5 — Follow↔Pattern LFO period (full A→B→A cycle), seconds
static constexpr double kFollowPatternLfoMinSec = 8.0;
static constexpr double kFollowPatternLfoMaxSec = 180.0;
static constexpr double kFollowPatternLfoDefaultSec = 48.0;

// Default enabled: sus4, add9, maj, min
static constexpr int kDefaultChordMask = (1 << 0) | (1 << 1) | (1 << 5) | (1 << 6);
