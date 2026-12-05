// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "NoiseMap/PWGNoiseMapGenerationParameters.h"

class PROCEDURALWORLDGENERATION_API FPWGTerrainNoiseSampler
{
public:
	explicit FPWGTerrainNoiseSampler(const FNoiseMapGenerationParameters& InParameters);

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

	TArray<FOctaveData> OctaveData;

	double InvScale = 1.0;

	float MaxPossibleHeight = 0.f;
	float InvNormalizationRange = 0.f;
};