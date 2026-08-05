#pragma once

// VST3 unit IDs (kRootUnitId == 0 in the SDK)
enum
{
	kTextureUnitId = 1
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

static constexpr double kPositionDefault = 0.35; // lookback into buffer
static constexpr double kJitterDefault = 0.25;
static constexpr double kEnvelopeDefault = 1.0; // full Hann
static constexpr double kSmearMin = 1.0;
static constexpr double kSmearMax = 4.0;
static constexpr double kSmearDefault = 1.5;

static constexpr double kMixDefault = 0.65;
static constexpr float kRingBufferSeconds = 2.0f;
