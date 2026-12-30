// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "NoiseMap/PWGNoiseMap.h"
#include "Terrain/Geometry/PWGTerrainMeshData.h"
#include "Profiling/PWGTerrainProfilingContext.h"
#include "Profiling/Memory/PWGTerrainTrackedPayload.h"

using FTerrainTrackedNoiseMapPtr = TTerrainTrackedPayloadPtr<FNoiseMap>;

using FTerrainTrackedMeshDataPtr = TTerrainTrackedPayloadPtr<FTerrainMeshData>;

class PROCEDURALWORLDGENERATION_API FPWGTerrainGenerationTask
{
public:
	static void RequestNoiseMap(int32 Width, int32 Height, const FNoiseMapGenerationParameters& Parameters, TFunction<void(FNoiseMap)> Callback, FTerrainProfilingContext ProfilingContext = {});

	static void RequestMeshData(const FNoiseMap& NoiseMap, float CellSize, float HeightMultiplier, const FRichCurve& HeightCurve, int32 LevelOfDetail, TFunction<void(FTerrainMeshData)> Callback, FTerrainProfilingContext ProfilingContext = {}, bool bCollisionMesh = false);

	static void RequestTrackedNoiseMap(int32 Width, int32 Height, const FNoiseMapGenerationParameters& Parameters, TFunction<void(FTerrainTrackedNoiseMapPtr)> Callback, FTerrainProfilingContext ProfilingContext = {}, TFunction<void(FNoiseMap&)> HeightEdits = {}, FNoiseMap Source = {});

	static void RequestTrackedMeshData(const FNoiseMap& NoiseMap, float CellSize, float HeightMultiplier, const FRichCurve& HeightCurve, int32 LevelOfDetail, TFunction<void(FTerrainTrackedMeshDataPtr)> Callback, FTerrainProfilingContext ProfilingContext = {}, bool bCollisionMesh = false, TSharedPtr<const FPWGBiomeShading> Shading = nullptr, int32 CollisionAxis = 1);
};
