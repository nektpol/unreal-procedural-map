// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"

class PROCEDURALWORLDGENERATION_API FPWGTerrainCoordinateUtility
{
public:
	static bool TryWorldToSampleCoordinate(const FVector2D& WorldLocation, const FVector2D& ChunkCenter, double CellSize, int32 MapSize, FVector2D& OutSampleCoordinate);

	static bool TrySampleToWorldCoordinate(const FVector2D& SampleCoordinate, const FVector2D& ChunkCenter, double CellSize, int32 MapSize, FVector2D& OutWorldLocation);
};