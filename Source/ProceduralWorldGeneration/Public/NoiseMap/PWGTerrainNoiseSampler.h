// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "NoiseMap/PWGNoiseMapGenerationParameters.h"

class PROCEDURALWORLDGENERATION_API FPWGTerrainNoiseSampler
{
public:
	explicit FPWGTerrainNoiseSampler(const FNoiseMapGenerationParameters& InParameters);

	// Raw base noise (legacy semantics); regional elevation is available through SampleNormalized.
	float SampleRaw(int32 X, int32 Y, int32 MapWidth, int32 MapHeight) const;

	float SampleNormalized(int32 X, int32 Y, int32 MapWidth, int32 MapHeight) const;

	float NormalizeValue(float RawValue) const;

	bool IsValid() const;

private:
	struct FOctaveData
	{
		FVector2D Offset = FVector2D::ZeroVector;

		float Amplitude = 1.f;
		float Frequency = 1.f;
	};

	struct FNoiseLayer
	{
		TArray<FOctaveData> OctaveData;
		double InvScale = 1.0;
		float MaxPossibleHeight = 0.f;
		float InvNormalizationRange = 0.f;

		void Initialize(int32 Seed, float Scale, int32 Octaves, float Persistence, float Lacunarity, const FVector2D& Offset);
		float SampleRaw(int32 X, int32 Y, int32 MapWidth, int32 MapHeight) const;
		float NormalizeValue(float RawValue) const;
		float SampleNormalized(int32 X, int32 Y, int32 MapWidth, int32 MapHeight) const;
		bool IsValid() const;
	};

	FNoiseLayer BaseLayer;
	FNoiseLayer MountainRegionLayer;
	FNoiseLayer MountainShapeLayer;
	FNoiseLayer BasinRegionLayer;
	FPWGRegionalTerrainParameters RegionalParameters;
	bool bUseRegionalTerrain = false;
};
