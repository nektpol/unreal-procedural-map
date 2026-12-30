// Developed by Neko Creative Technologies
#pragma once

#include "Biomes/PWGBiomeSampler.h"
#include "Terrain/Surface/PWGEnvironmentLayers.h"
#include "Terrain/Foliage/PWGFoliageDefinition.h"
#include "PWGGrassPlacement.h"
#include "PWGFoliageMask.h"

class UPWGFoliageComponent;
class APWGTerrainManager;
struct FProcMeshSection;
struct FChunkGenerationParameters;

// Snapshot only the streams needed for projection. All layers for the same mesh can share it.
struct FPWGGrassSurface
{
	explicit FPWGGrassSurface(const FProcMeshSection& Section);
	TArray<FVector> Positions;
	TArray<uint32> Indices;
};

// Workers only receive value data. Each layer owns its current job, so replacing or clearing
// that reference makes a late result unreachable even when the actor is immediately reused.
struct FPWGGrassBuild
{
	FPWGGrassBuild(const FChunkGenerationParameters& Params, FIntPoint InCoord,
		const UPWGFoliageDefinition& Definition, uint32 SeedSalt, const APWGTerrainManager* Manager, FVector2D InOrigin);
	void Generate(const FPWGGrassSurface& Surface);
	bool Submit(UPWGFoliageComponent& Batch, UStaticMesh* Mesh, int32& Remaining);

	PWGGrass::Settings Settings;
	FIntPoint Coord;
	FVector2D Origin;
	float WaterLevel, FarFraction, MediumFraction, TintStrength;
	bool bFilter;
	TArray<FPWGFoliageMask> Masks;
	float MinimumBankWetness = 0.f;
	TOptional<FPWGBiomeSampler> Sampler;
	TOptional<FPWGSnowProfile> Snow;
	TArray<FPWGFoliageResponse, TInlineAllocator<8>> Responses;
	int32 EndDistances[3];
	TArray<FTransform> Batches[3];
	TArray<float> TintData[3];
	TAtomic<bool> bReady{false};
	int32 BandIndex = 0;
	int32 Offset = 0;
};

struct FPWGGrassBudget
{
	TArray<TWeakPtr<FPWGGrassBuild>> Outstanding;
	double Deadline = 0;
	int32 Remaining = 0;

	bool HasTime() const { return Remaining > 0 && FPlatformTime::Seconds() < Deadline; }
};
