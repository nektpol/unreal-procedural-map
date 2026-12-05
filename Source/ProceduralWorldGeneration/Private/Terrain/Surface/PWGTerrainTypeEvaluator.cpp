// Developed by Neko Creative Technologies

#include "Terrain/Surface/PWGTerrainTypeEvaluator.h"

void FPWGTerrainTypeEvaluator::SortTerrainTypes(TArray<FTerrainType>& TerrainTypes)
{
	TerrainTypes.RemoveAll([](const FTerrainType& TerrainType)
	{
		return !FMath::IsFinite(TerrainType.HeightThreshold);
	});

	TerrainTypes.StableSort([](const FTerrainType& A, const FTerrainType& B)
	{
		return A.HeightThreshold < B.HeightThreshold;
	});
}

int32 FPWGTerrainTypeEvaluator::FindTerrainTypeIndex(float NoiseValue, const TArray<FTerrainType>& SortedTerrainTypes)
{
	if (SortedTerrainTypes.IsEmpty() || !FMath::IsFinite(NoiseValue))
	{
		return INDEX_NONE;
	}

	for (int32 Index = 0; Index < SortedTerrainTypes.Num(); Index++)
	{
		if (NoiseValue <= SortedTerrainTypes[Index].HeightThreshold)
		{
			return Index;
		}
	}

	return SortedTerrainTypes.Num() - 1;
}

bool FPWGTerrainTypeEvaluator::TryEvaluateTerrainType(float NoiseValue, const TArray<FTerrainType>& TerrainTypes, FTerrainType& OutTerrainType)
{
	OutTerrainType = FTerrainType();

	if (TerrainTypes.IsEmpty() || !FMath::IsFinite(NoiseValue))
	{
		return false;
	}

	const FTerrainType* MatchingType = nullptr;
	const FTerrainType* FallbackType = nullptr;

	for (const FTerrainType& TerrainType : TerrainTypes)
	{
		if (!FMath::IsFinite(TerrainType.HeightThreshold))
		{
			continue;
		}

		if (!FallbackType || TerrainType.HeightThreshold >= FallbackType->HeightThreshold)
		{
			FallbackType = &TerrainType;
		}

		if (NoiseValue <= TerrainType.HeightThreshold)
		{
			if (!MatchingType || TerrainType.HeightThreshold < MatchingType->HeightThreshold)
			{
				MatchingType = &TerrainType;
			}
		}
	}

	const FTerrainType* Result = MatchingType ? MatchingType : FallbackType;

	if (!Result)
	{
		return false;
	}

	OutTerrainType = *Result;

	return true;
}