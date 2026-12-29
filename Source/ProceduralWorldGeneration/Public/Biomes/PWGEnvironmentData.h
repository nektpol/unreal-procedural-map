// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "Terrain/Surface/PWGTerrainSurfaceData.h"
#include "PWGEnvironmentData.generated.h"

UENUM(BlueprintType)
enum class EPWGEnvironmentQueryMode : uint8
{
	/** Use a loaded noise map when available, otherwise sample procedurally. */
	PreferLoaded,
	/** Fail if the owning chunk has no noise data yet. */
	LoadedOnly,
	/** Evaluate from the manager settings even if the chunk is loaded. */
	ProceduralOnly
};

/** Regional environment at a world XY location. Check bHasBiome before using biome IDs. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGEnvironmentData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Environment")
	FTerrainSurfaceData Surface;

	/** The noise map was loaded. This does not imply collision or navigation readiness. */
	UPROPERTY(BlueprintReadOnly, Category = "Environment")
	bool bFromLoadedChunk = false;

	/** Signed metres relative to PWG Water Level, independent of water rendering. */
	UPROPERTY(BlueprintReadOnly, Category = "Environment")
	float AltitudeMetres = 0.f;

	/** Normalized local temperature after altitude cooling. */
	UPROPERTY(BlueprintReadOnly, Category = "Environment")
	float Temperature = 0.f;

	/** Normalized regional rainfall before local water influence. */
	UPROPERTY(BlueprintReadOnly, Category = "Environment")
	float Precipitation = 0.f;

	/** Normalized moisture. Currently based on rainfall and temperature. */
	UPROPERTY(BlueprintReadOnly, Category = "Environment")
	float Moisture = 0.f;

	/** False when the palette excludes every rule at this elevation. */
	UPROPERTY(BlueprintReadOnly, Category = "Environment")
	bool bHasBiome = false;

	UPROPERTY(BlueprintReadOnly, Category = "Environment")
	FName DominantBiomeId;

	UPROPERTY(BlueprintReadOnly, Category = "Environment")
	float DominantWeight = 0.f;

	/** None if only one biome contributes. */
	UPROPERTY(BlueprintReadOnly, Category = "Environment")
	FName SecondaryBiomeId;

	UPROPERTY(BlueprintReadOnly, Category = "Environment")
	float SecondaryWeight = 0.f;

	/** All positive blend weights by palette ID. Missing IDs contribute zero. */
	UPROPERTY(BlueprintReadOnly, Category = "Environment")
	TMap<FName, float> BiomeWeights;
};
