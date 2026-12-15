// Developed by Neko Creative Technologies

#include "NoiseMap/PWGTerrainNoiseSampler.h"
#include "Math/RandomStream.h"

FPWGTerrainNoiseSampler::FPWGTerrainNoiseSampler(const FNoiseMapGenerationParameters& InParameters)
{
	FNoiseMapGenerationParameters Parameters = InParameters;

	Parameters.Validate();

	bUseRegionalTerrain = Parameters.bUseRegionalTerrain;
	RegionalParameters = Parameters.RegionalTerrain;

	BaseLayer.Initialize(Parameters.Seed, Parameters.Scale, Parameters.Octaves, Parameters.Persistence, Parameters.Lacunarity, Parameters.Offset);

	if (bUseRegionalTerrain)
	{
		// Independent deterministic seeds; retain the same chunk-adjusted sample offset in all layers.
		MountainRegionLayer.Initialize(Parameters.Seed ^ 0x13579BDF, RegionalParameters.MountainRegionScale, RegionalParameters.MountainRegionOctaves, Parameters.Persistence, Parameters.Lacunarity, Parameters.Offset);
		MountainShapeLayer.Initialize(Parameters.Seed ^ 0x2468ACE0, RegionalParameters.MountainShapeScale, RegionalParameters.MountainShapeOctaves, Parameters.Persistence, Parameters.Lacunarity, Parameters.Offset);

		if (RegionalParameters.bUseBasins && RegionalParameters.BasinDepth > 0.f)
		{
			BasinRegionLayer.Initialize(Parameters.Seed ^ 0x5B19E37D, RegionalParameters.BasinRegionScale, RegionalParameters.BasinRegionOctaves, Parameters.Persistence, Parameters.Lacunarity, Parameters.Offset);
		}
	}
}

void FPWGTerrainNoiseSampler::FNoiseLayer::Initialize(int32 Seed, float Scale, int32 Octaves, float Persistence, float Lacunarity, const FVector2D& Offset)
{
	OctaveData.Reset();
	MaxPossibleHeight = 0.f;
	InvNormalizationRange = 0.f;

	const FRandomStream RandomStream(Seed);

	InvScale = 1.0f / Scale;

	OctaveData.Reserve(Octaves);

	float Amplitude = 1.f;
	float Frequency = 1.f;

	for (int32 Index = 0; Index < Octaves; Index++)
	{
		FOctaveData Octave;

		const double OffsetX = RandomStream.RandRange(-100000, 99999) + Offset.X;
		const double OffsetY = RandomStream.RandRange(-100000, 99999) + Offset.Y;

		Octave.Offset = FVector2D(OffsetX, OffsetY);
		Octave.Amplitude = Amplitude;
		Octave.Frequency = Frequency;

		OctaveData.Add(Octave);

		MaxPossibleHeight += Amplitude;

		Amplitude *= Persistence;
		Frequency *= Lacunarity;
	}

	const float NormalizationRange = MaxPossibleHeight - (-MaxPossibleHeight);

	if (NormalizationRange > SMALL_NUMBER)
	{
		InvNormalizationRange = 1.f / NormalizationRange;
	}
}

float FPWGTerrainNoiseSampler::FNoiseLayer::SampleRaw(int32 X, int32 Y, int32 MapWidth, int32 MapHeight) const
{
	const float HalfWidth = MapWidth * 0.5f;
	const float HalfHeight = MapHeight * 0.5f;

	float NoiseHeight = 0.f;

	for (const FOctaveData& Octave : OctaveData)
	{
		const double SampleX = (X - HalfWidth + Octave.Offset.X) * InvScale * Octave.Frequency;
		const double SampleY = (Y - HalfHeight + Octave.Offset.Y) * InvScale * Octave.Frequency;

		const double PerlinValue = FMath::PerlinNoise2D(FVector2D(SampleX, SampleY));

		NoiseHeight += PerlinValue * Octave.Amplitude;
	}

	return NoiseHeight;
}

float FPWGTerrainNoiseSampler::FNoiseLayer::SampleNormalized(int32 X, int32 Y, int32 MapWidth, int32 MapHeight) const
{
	return NormalizeValue(SampleRaw(X, Y, MapWidth, MapHeight));
}

float FPWGTerrainNoiseSampler::FNoiseLayer::NormalizeValue(float RawValue) const
{
	if (InvNormalizationRange <= 0.f)
	{
		return 0.5f;
	}

	return FMath::Clamp((RawValue + MaxPossibleHeight) * InvNormalizationRange, 0.f, 1.f);
}

bool FPWGTerrainNoiseSampler::FNoiseLayer::IsValid() const
{
	return !OctaveData.IsEmpty()
		&& FMath::IsFinite(InvScale)
		&& InvScale > 0.0
		&& FMath::IsFinite(MaxPossibleHeight)
		&& FMath::IsFinite(InvNormalizationRange)
		&& InvNormalizationRange > 0.f;
}

float FPWGTerrainNoiseSampler::SampleRaw(int32 X, int32 Y, int32 MapWidth, int32 MapHeight) const
{
	return BaseLayer.SampleRaw(X, Y, MapWidth, MapHeight);
}

float FPWGTerrainNoiseSampler::NormalizeValue(float RawValue) const
{
	return BaseLayer.NormalizeValue(RawValue);
}

float FPWGTerrainNoiseSampler::SampleNormalized(int32 X, int32 Y, int32 MapWidth, int32 MapHeight) const
{
	const float BaseNoise = BaseLayer.SampleNormalized(X, Y, MapWidth, MapHeight);

	if (!bUseRegionalTerrain)
	{
		return BaseNoise;
	}

	const float BaseElevation = RegionalParameters.BaseElevation + (BaseNoise - 0.5f) * RegionalParameters.BaseRelief;
	const float RegionNoise = MountainRegionLayer.SampleNormalized(X, Y, MapWidth, MapHeight);
	const float MountainMask = FMath::SmoothStep(RegionalParameters.MountainRegionStart, RegionalParameters.MountainRegionEnd, RegionNoise);

	float MountainElevation = 0.f;

	if (MountainMask > 0.f && RegionalParameters.MountainHeight > 0.f)
	{
		const float ShapeNoise = MountainShapeLayer.SampleNormalized(X, Y, MapWidth, MapHeight);
		const float MountainShape = FMath::SmoothStep(0.2f, 0.8f, ShapeNoise);
		MountainElevation = MountainMask * MountainShape * RegionalParameters.MountainHeight;
	}

	// Fully masked mountain regions are protected. Partial masks gradually reduce
	// the basin contribution; disabled mountains do not reserve any terrain.
	const float MountainProtection = RegionalParameters.MountainHeight > 0.f ? MountainMask : 0.f;

	if (RegionalParameters.bUseBasins && RegionalParameters.BasinDepth > 0.f && MountainProtection < 1.f)
	{
		const float BasinNoise = BasinRegionLayer.SampleNormalized(X, Y, MapWidth, MapHeight);
		const float BasinMask = FMath::SmoothStep(RegionalParameters.BasinRegionStart, RegionalParameters.BasinRegionEnd, BasinNoise);
		const float BasinDepression = BasinMask * RegionalParameters.BasinDepth * (1.f - MountainProtection);

		return FMath::Clamp(BaseElevation + MountainElevation - BasinDepression, 0.f, 1.f);
	}

	return FMath::Clamp(BaseElevation + MountainElevation, 0.f, 1.f);
}

bool FPWGTerrainNoiseSampler::IsValid() const
{
	if (!BaseLayer.IsValid()) return false;
	if (!bUseRegionalTerrain) return true;
	if (!MountainRegionLayer.IsValid() || !MountainShapeLayer.IsValid()) return false;

	return !RegionalParameters.bUseBasins || RegionalParameters.BasinDepth <= 0.f || BasinRegionLayer.IsValid();
}
