// Developed by Neko Creative Technologies

#include "Terrain/Geometry/PWGTerrainCoordinateUtility.h"

bool FPWGTerrainCoordinateUtility::TryWorldToSampleCoordinate(const FVector2D& WorldLocation, const FVector2D& ChunkCenter, double CellSize, int32 MapSize, FVector2D& OutSampleCoordinate)
{
	OutSampleCoordinate = FVector2D::ZeroVector;

	if (WorldLocation.ContainsNaN()
		|| ChunkCenter.ContainsNaN()
		|| !FMath::IsFinite(CellSize)
		|| CellSize <= 0.0
		|| MapSize < 2)
	{
		return false;
	}

	const double MaxSample = MapSize - 1;
	const double HalfSize = MaxSample * CellSize * 0.5;

	const FVector2D LocalPosition = WorldLocation - ChunkCenter;

	const double SampleX = (LocalPosition.X + HalfSize) / CellSize;
	const double SampleY = (HalfSize - LocalPosition.Y) / CellSize;

	if (!FMath::IsFinite(SampleX)
		|| !FMath::IsFinite(SampleY)
		|| SampleX < -KINDA_SMALL_NUMBER
		|| SampleY < -KINDA_SMALL_NUMBER
		|| SampleX > MaxSample + KINDA_SMALL_NUMBER
		|| SampleY > MaxSample + KINDA_SMALL_NUMBER)
	{
		return false;
	}

	OutSampleCoordinate = FVector2D(
		FMath::Clamp(SampleX, 0.0, MaxSample),
		FMath::Clamp(SampleY, 0.0, MaxSample));

	return true;
}

bool FPWGTerrainCoordinateUtility::TrySampleToWorldCoordinate(const FVector2D& SampleCoordinate, const FVector2D& ChunkCenter, double CellSize, int32 MapSize, FVector2D& OutWorldLocation)
{
	OutWorldLocation = FVector2D::ZeroVector;

	if (SampleCoordinate.ContainsNaN()
		|| ChunkCenter.ContainsNaN()
		|| !FMath::IsFinite(CellSize)
		|| CellSize <= 0.0
		|| MapSize < 2)
	{
		return false;
	}

	const double MaxSample = MapSize - 1;

	if (SampleCoordinate.X < 0.0
		|| SampleCoordinate.Y < 0.0
		|| SampleCoordinate.X > MaxSample
		|| SampleCoordinate.Y > MaxSample)
	{
		return false;
	}

	const double HalfSize = MaxSample * CellSize * 0.5;

	const double LocalX = SampleCoordinate.X * CellSize - HalfSize;
	const double LocalY = HalfSize - SampleCoordinate.Y * CellSize;

	const FVector2D Result = ChunkCenter + FVector2D(LocalX, LocalY);

	if (Result.ContainsNaN())
	{
		return false;
	}

	OutWorldLocation = Result;

	return true;
}