// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "NoiseMap/NoiseMap.h"
#include "Terrain/TerrainMeshData.h"
#include "Profiling/TerrainProfilingContext.h"

class PROCEDURALWORLDGENERATION_API FTerrainGenerationTask
{
public:
	static void RequestNoiseMap(int32 Width, int32 Height, const FNoiseMapGenerationParameters& Parameters, TFunction<void(FNoiseMap)> Callback, FTerrainProfilingContext ProfilingContext = {});

	static void RequestMeshData(const FNoiseMap& NoiseMap, float CellSize, float HeightMultiplier, const FRichCurve& HeightCurve, int32 LevelOfDetail, TFunction<void(FTerrainMeshData)> Callback, FTerrainProfilingContext ProfilingContext = {}, bool bCollisionMesh = false);
};