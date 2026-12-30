// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "PWGFoliageDefinition.generated.h"

class UStaticMesh;

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGFoliageResponse
{
	GENERATED_BODY()

	/** Fraction of eligible clumps retained. Zero excludes this biome. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biomes", meta=(ClampMin="0", ClampMax="1"))
	float Coverage = 1.f;

	/** Multiplier applied after random scale variation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biomes", meta=(ClampMin="0.1", ClampMax="2"))
	float Scale = 1.f;
};

/** Decorative grass settings. Distances use centimetres and heights are relative to the chunk origin. */
UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGFoliageDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grass")
	TObjectPtr<UStaticMesh> Mesh = nullptr;

	/** A modifier can select this layer by any of these tags or their parents. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Terrain Modifiers")
	FGameplayTagContainer FoliageTags;

	/** Restrict this layer to wet hydrology footprints and their banks. Zero disables the filter. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hydrology", meta=(ClampMin="0", ClampMax="1"))
	float MinimumBankWetness = 0.f;

	/** Target spacing between clumps. Limited to 320 cells per axis. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "1"))
	float Spacing = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0", ClampMax = "1"))
	float Density = 0.8f;

	/** Key by palette ID. Unlisted biomes keep the original coverage and scale. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Biomes")
	TMap<FName, FPWGFoliageResponse> BiomeResponses;

	/** Inherit the manager ground tint using per-instance RGB slots 0 to 2. Requires a compatible material. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Biomes", meta=(ClampMin="0", ClampMax="1"))
	float GroundTintInfluence = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "1"))
	float PatchSize = 2400.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement")
	int32 SeedOffset = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Surface")
	float MinimumHeight = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Surface")
	float MaximumHeight = 3800.f;

	/** Exclude the sand band above WaterLevel even when the surface material is hidden. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Surface", meta = (ClampMin = "0"))
	float ShoreClearance = 250.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Surface", meta = (ClampMin = "0", ClampMax = "89"))
	float MaxSlopeDegrees = 18.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance", meta = (ClampMin = "0.01"))
	float MinScale = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance", meta = (ClampMin = "0.01"))
	float MaxScale = 1.3f;

	/** Viewer distance to the chunk bounds in XY. Zero disables grass. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Streaming", meta = (ClampMin = "0"))
	float GenerationDistance = 24000.f;

	/** End of full coverage in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Streaming", meta = (ClampMin = "1"))
	int32 NearDistance = 6500;

	/** End of medium coverage in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Streaming", meta = (ClampMin = "1"))
	int32 MediumDistance = 12500;

	/** Fraction retained beyond NearDistance, including the far batch. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Streaming", meta = (ClampMin = "0", ClampMax = "1"))
	float MediumFraction = 0.45f;

	/** Fraction retained beyond MediumDistance. Takes priority over MediumFraction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Streaming", meta = (ClampMin = "0", ClampMax = "1"))
	float FarFraction = 0.18f;

	/** Camera distance for individual instances. Zero keeps the far batch until chunk removal. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Streaming", meta = (ClampMin = "0"))
	int32 CullDistance = 24000;
};
