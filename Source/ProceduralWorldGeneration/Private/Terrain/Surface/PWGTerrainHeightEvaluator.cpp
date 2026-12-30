// Developed by Neko Creative Technologies

#include "Terrain/Surface/PWGTerrainHeightEvaluator.h"
#include "NoiseMap/PWGNoiseMap.h"

float FPWGTerrainHeightEvaluator::EvaluateHeight(float NoiseValue, float HeightMultiplier, const FRichCurve& HeightCurve)
{
	const float CurveValue = HeightCurve.Eval(NoiseValue, 1.f);

	return NoiseValue * HeightMultiplier * CurveValue;
}

float FPWGTerrainHeightEvaluator::EvaluateSampleHeight(const FNoiseMap& NoiseMap, int32 X, int32 Y, float HeightMultiplier, const FRichCurve& HeightCurve)
{
	if (NoiseMap.HasModifiedHeights() && NoiseMap.IsValidPaddedCoordinate(X,Y))
		return NoiseMap.ModifiedHeight(X,Y);
	const float NoiseValue = NoiseMap.Value(X, Y);

	// Regional generation already encodes the final normalized elevation.
	if (NoiseMap.GetGenerationParameters().bUseRegionalTerrain)
	{
		return NoiseValue * HeightMultiplier;
	}

	return EvaluateHeight(NoiseValue, HeightMultiplier, HeightCurve);
}

bool FPWGTerrainHeightEvaluator::TrySampleHeight(const FNoiseMap& NoiseMap, double X, double Y, float HeightMultiplier, const FRichCurve& HeightCurve, float& OutHeight)
{
	OutHeight = 0.f;

	if (!NoiseMap.IsValid() || !NoiseMap.IsValidSampleCoordinate(X, Y) || !FMath::IsFinite(HeightMultiplier))
	{
		return false;
	}

	const int32 X0 = FMath::FloorToInt(X);
	const int32 Y0 = FMath::FloorToInt(Y);

	const int32 X1 = NoiseMap.IsValidSampleCoordinate(X0 + 1, Y0) ? X0 + 1 : X0;
	const int32 Y1 = NoiseMap.IsValidSampleCoordinate(X0, Y0 + 1) ? Y0 + 1 : Y0;

	const float AlphaX = static_cast<float>(X - X0);
	const float AlphaY = static_cast<float>(Y - Y0);

	const float H00 = EvaluateSampleHeight(NoiseMap, X0, Y0, HeightMultiplier, HeightCurve);
	const float H10 = EvaluateSampleHeight(NoiseMap, X1, Y0, HeightMultiplier, HeightCurve);
	const float H01 = EvaluateSampleHeight(NoiseMap, X0, Y1, HeightMultiplier, HeightCurve);
	const float H11 = EvaluateSampleHeight(NoiseMap, X1, Y1, HeightMultiplier, HeightCurve);

	const float Top = FMath::Lerp(H00, H10, AlphaX);
	const float Bottom = FMath::Lerp(H01, H11, AlphaX);

	const float Height = FMath::Lerp(Top, Bottom, AlphaY);

	if (!FMath::IsFinite(Height))
	{
		return false;
	}

	OutHeight = Height;

	return true;
}

FVector FPWGTerrainHeightEvaluator::EvaluateSampleNormal(const FNoiseMap& NoiseMap, int32 X, int32 Y, float CellSize, float HeightMultiplier, const FRichCurve& HeightCurve)
{
	const float Left = EvaluateSampleHeight(NoiseMap, X - 1, Y, HeightMultiplier, HeightCurve);
	const float Right = EvaluateSampleHeight(NoiseMap, X + 1, Y, HeightMultiplier, HeightCurve);

	const float Up = EvaluateSampleHeight(NoiseMap, X, Y - 1, HeightMultiplier, HeightCurve);
	const float Down = EvaluateSampleHeight(NoiseMap, X, Y + 1, HeightMultiplier, HeightCurve);

	const double InvDistance = 1.0 / (2.0 * CellSize);

	const double SlopeX = (Right - Left) * InvDistance;
	const double SlopeY = (Up - Down) * InvDistance;

	return FVector(-SlopeX, -SlopeY, 1.0).GetSafeNormal();
}

bool FPWGTerrainHeightEvaluator::TrySampleNormal(const FNoiseMap& NoiseMap, double X, double Y, float CellSize, float HeightMultiplier, const FRichCurve& HeightCurve, FVector& OutNormal)
{
	OutNormal = FVector::UpVector;

	if (!NoiseMap.IsValid()
		|| !FMath::IsFinite(CellSize)
		|| !FMath::IsFinite(HeightMultiplier)
		|| CellSize <= 0.f)
	{
		return false;
	}

	float Left = 0.f;
	float Right = 0.f;
	float Up = 0.f;
	float Down = 0.f;

	if (!TrySampleHeight(NoiseMap, X - 1.0, Y, HeightMultiplier, HeightCurve, Left)
		|| !TrySampleHeight(NoiseMap, X + 1.0, Y, HeightMultiplier, HeightCurve, Right)
		|| !TrySampleHeight(NoiseMap, X, Y - 1.0, HeightMultiplier, HeightCurve, Up)
		|| !TrySampleHeight(NoiseMap, X, Y + 1.0, HeightMultiplier, HeightCurve, Down))
	{
		return false;
	}

	const double InvDistance = 1.0 / (2.0 * CellSize);

	const double SlopeX = (Right - Left) * InvDistance;
	const double SlopeY = (Up - Down) * InvDistance;

	const FVector Normal = FVector(-SlopeX, -SlopeY, 1.0).GetSafeNormal();

	if (Normal.ContainsNaN() || Normal.IsNearlyZero())
	{
		return false;
	}

	OutNormal = Normal;

	return true;
}

float FPWGTerrainHeightEvaluator::CalculateSlopeDegrees(const FVector& Normal)
{
	const FVector SafeNormal = Normal.GetSafeNormal();

	const double Dot = FMath::Clamp(
		FVector::DotProduct(SafeNormal, FVector::UpVector),
		-1.0,
		1.0);

	return static_cast<float>(FMath::RadiansToDegrees(FMath::Acos(Dot)));
}

float FPWGTerrainHeightEvaluator::CalculateSlopePercentage(const FVector& Normal)
{
	const FVector SafeNormal = Normal.GetSafeNormal();

	if (SafeNormal.Z <= SMALL_NUMBER)
	{
		return TNumericLimits<float>::Max();
	}

	const double HorizontalMagnitude = FMath::Sqrt(
		FMath::Square(SafeNormal.X) +
		FMath::Square(SafeNormal.Y));

	return static_cast<float>((HorizontalMagnitude / SafeNormal.Z) * 100.0);
}
