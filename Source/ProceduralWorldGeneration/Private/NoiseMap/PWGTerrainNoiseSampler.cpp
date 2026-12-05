// Developed by Neko Creative Technologies

#include "NoiseMap/PWGTerrainNoiseSampler.h"
#include "Math/RandomStream.h"

FPWGTerrainNoiseSampler::FPWGTerrainNoiseSampler(const FNoiseMapGenerationParameters& InParameters)
{
	FNoiseMapGenerationParameters Parameters = InParameters;

	Parameters.Validate();

	const FRandomStream RandomStream(Parameters.Seed);

	InvScale = 1.0f / Parameters.Scale;

	OctaveData.Reserve(Parameters.Octaves);

	float Amplitude = 1.f;
	float Frequency = 1.f;

	for (int32 Index = 0; Index < Parameters.Octaves; Index++)
	{
		FOctaveData Octave;

		const double OffsetX = RandomStream.RandRange(-100000, 99999) + Parameters.Offset.X;
		const double OffsetY = RandomStream.RandRange(-100000, 99999) + Parameters.Offset.Y;

		Octave.Offset = FVector2D(OffsetX, OffsetY);
		Octave.Amplitude = Amplitude;
		Octave.Frequency = Frequency;

		OctaveData.Add(Octave);

		MaxPossibleHeight += Amplitude;

		Amplitude *= Parameters.Persistence;
		Frequency *= Parameters.Lacunarity;
	}

	const float NormalizationRange = MaxPossibleHeight - (-MaxPossibleHeight);

	if (NormalizationRange > SMALL_NUMBER)
	{
		InvNormalizationRange = 1.f / NormalizationRange;
	}
}

float FPWGTerrainNoiseSampler::SampleRaw(int32 X, int32 Y, int32 MapWidth, int32 MapHeight) const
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

float FPWGTerrainNoiseSampler::SampleNormalized(int32 X, int32 Y, int32 MapWidth, int32 MapHeight) const
{
	return NormalizeValue(SampleRaw(X, Y, MapWidth, MapHeight));
}

float FPWGTerrainNoiseSampler::NormalizeValue(float RawValue) const
{
	if (InvNormalizationRange <= 0.f)
	{
		return 0.5f;
	}

	return FMath::Clamp((RawValue + MaxPossibleHeight) * InvNormalizationRange, 0.f, 1.f);
}

bool FPWGTerrainNoiseSampler::IsValid() const
{
	return !OctaveData.IsEmpty()
		&& FMath::IsFinite(InvScale)
		&& InvScale > 0.0
		&& FMath::IsFinite(MaxPossibleHeight)
		&& FMath::IsFinite(InvNormalizationRange)
		&& InvNormalizationRange > 0.f;
}