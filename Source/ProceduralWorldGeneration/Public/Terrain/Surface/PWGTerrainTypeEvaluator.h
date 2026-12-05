// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Terrain/Surface/PWGTerrainType.h"

class PROCEDURALWORLDGENERATION_API FPWGTerrainTypeEvaluator
{
public:
	static void SortTerrainTypes(TArray<FTerrainType>& TerrainTypes);

	static int32 FindTerrainTypeIndex(float NoiseValue, const TArray<FTerrainType>& SortedTerrainTypes);

	static bool TryEvaluateTerrainType(float NoiseValue, const TArray<FTerrainType>& TerrainTypes, FTerrainType& OutTerrainType);
};