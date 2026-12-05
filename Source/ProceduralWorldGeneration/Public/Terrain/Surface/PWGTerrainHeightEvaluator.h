// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Curves/RichCurve.h"

struct FNoiseMap;

class PROCEDURALWORLDGENERATION_API FPWGTerrainHeightEvaluator
{
public:
	static float EvaluateHeight(float NoiseValue, float HeightMultiplier, const FRichCurve& HeightCurve);

	static float EvaluateSampleHeight(const FNoiseMap& NoiseMap, int32 X, int32 Y, float HeightMultiplier, const FRichCurve& HeightCurve);

	static bool TrySampleHeight(const FNoiseMap& NoiseMap, double X, double Y, float HeightMultiplier, const FRichCurve& HeightCurve, float& OutHeight);
	
	static FVector EvaluateSampleNormal(const FNoiseMap& NoiseMap, int32 X, int32 Y, float CellSize, float HeightMultiplier, const FRichCurve& HeightCurve);

	static bool TrySampleNormal(const FNoiseMap& NoiseMap, double X, double Y, float CellSize, float HeightMultiplier, const FRichCurve& HeightCurve, FVector& OutNormal);

	static float CalculateSlopeDegrees(const FVector& Normal);

	static float CalculateSlopePercentage(const FVector& Normal);
};