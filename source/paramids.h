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
static constexpr float kRingBufferSeconds = 2.0f;

static constexpr double kTonalityThreshDefault = 0.45;
static constexpr double kGateSensDefault = 0.55;
static constexpr double kF0LowMinHz = 40.0;
static constexpr double kF0LowMaxHz = 400.0;
static constexpr double kF0LowDefaultHz = 100.0;
static constexpr double kF0HighMinHz = 200.0;
static constexpr double kF0HighMaxHz = 2000.0;
static constexpr double kF0HighDefaultHz = 1200.0;
