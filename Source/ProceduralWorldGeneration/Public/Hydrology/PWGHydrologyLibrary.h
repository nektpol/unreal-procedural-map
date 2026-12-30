// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Curves/CurveFloat.h"
#include "GameplayTagContainer.h"
#include "PWGHydrologyLibrary.generated.h"

class UPWGModifierLibrary;
class UMaterialInterface;

UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGHydrologyGeneration : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Region span is cell count times sample spacing. Adjacent regions share boundary samples. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grid", meta=(ClampMin="1"))
	int32 CellsPerRegion = 125;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grid", meta=(ClampMin="0"))
	float SampleSpacingMeters = 32.f;

	/** Additional salt for the world seed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grid")
	int32 SeedOffset = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Streaming", meta=(ClampMin="1"))
	int32 CacheBudgetMiB = 128;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Streaming", meta=(ClampMin="1"))
	int32 MaxConcurrentRegions = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Streaming", meta=(ClampMin="0"))
	int32 PrefetchRings = 1;

	/** Per-manager least-recently-used grid entries. Zero disables reuse. Live handles still count against memory. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Streaming", meta=(ClampMin="0"))
	int32 MaxCachedGrids = 2;
};

UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGHydrologyDrainage : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Publish river ribbons and accepted lake footprints with the carving batch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Water Geometry")
	bool bGenerateWaterGeometry = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Water Geometry", meta=(ClampMin="0"))
	int32 MaxWaterVertices = 262144;

	/** Limit contiguous lake and coast spans staged for environmental masks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banks", meta=(ClampMin="0"))
	int32 MaxBankSpans = 65536;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road Queries", meta=(ClampMin="0"))
	float RoadFreeboardMeters = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road Queries", meta=(ClampMin="2"))
	int32 MaxRoadQueryPoints = 1024;

	/** Bound clipping work across the entire road. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road Queries", meta=(ClampMin="1"))
	int32 MaxRoadQueryCandidates = 131072;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road Queries", meta=(ClampMin="1"))
	int32 MaxWaterQueryPatches = 131072;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Runoff", meta=(ClampMin="0", ClampMax="1"))
	float RainfallInfluence = 0.75f;

	/** Include regional drainage in explicit grid requests. Disable for terrain-only sampling. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Routing")
	bool bComputeDrainage = true;

	/** D8 uses diagonals with their true distance. Disable for cardinal D4 routing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Routing")
	bool bAllowDiagonalFlow = true;

	/** Route equal elevations toward the nearest downhill cell. Closed plateaus share a sink. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Routing")
	bool bRouteFlats = true;

	/** Fraction of precipitation reaching surface flow before evaporation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Runoff", meta=(ClampMin="0", ClampMax="1"))
	float RunoffCoefficient = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Runoff", meta=(ClampMin="0"))
	float RiverDensity = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Runoff", meta=(ClampMin="0"))
	float MinimumCatchmentKm2 = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Runoff", meta=(ClampMin="0"))
	float MinimumRiverLengthMeters = 300.f;

	/** Requires drainage and basin analysis. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Network")
	bool bComputeRiverNetwork = true;

	/** Accumulated runoff area giving normalized profile flow 1. Independent of region size. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Network", meta=(ClampMin="0"))
	float FullFlowRunoffKm2 = 10.f;

	/** Attach continuous XY paths and sampled cross sections to network segments. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Paths")
	bool bRefineRiverPaths = true;

	/** Target spacing for evenly parameterized path samples. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Paths", meta=(ClampMin="0.01"))
	float SectionSpacingMeters = 4.f;

	/** Upper bound on lateral displacement in grid cells before profile strength. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Paths", meta=(ClampMin="0",ClampMax="0.25"))
	float MeanderAmplitudeCells = 0.2f;

	/** World-space scale of the seeded meander field. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Paths", meta=(ClampMin="0.01"))
	float MeanderScaleMeters = 160.f;

	/** Cubic handle length relative to the segment chord. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Paths", meta=(ClampMin="0.01",ClampMax="0.45"))
	float BendHandleFraction = 0.33333334f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Basins", meta=(ClampMin="0"))
	float MinimumLakeAreaM2 = 500.f;

	/** Resolve regional depressions without changing the original drainage grid. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Basins")
	bool bComputeBasins = true;

	/** Minimum peak depth at the spill elevation for lake classification. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Basins", meta=(ClampMin="0"))
	float MinimumLakeDepthMeters = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Basins", meta=(ClampMin="0", ClampMax="1"))
	float Evaporation = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Basins")
	bool bAllowClosedBasins = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Channels", meta=(ClampMin="0"))
	float MaximumCarveMeters = 8.f;

	/** Reject oversized generated batches before changing the registry. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Carving", meta=(ClampMin="1"))
	int32 MaxCarvingSegments = 8192;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Carving", meta=(ClampMin="2"))
	int32 MaxCarvingPoints = 131072;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Channels")
	bool bAllowWaterfalls = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Channels", meta=(ClampMin="0"))
	float WaterfallDropMeters = 3.f;

	/** Minimum downhill grade (rise/run) for a concentrated drop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Channel Features", meta=(ClampMin="0"))
	float WaterfallMinimumGrade = 0.18f;

	/** Distance along the link occupied by the descending face. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Channel Features", meta=(ClampMin="0.01"))
	float WaterfallFaceMeters = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Channel Features", meta=(ClampMin="0.001"))
	float RapidFullGrade = 0.12f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Channel Features", meta=(ClampMin="0"))
	float RapidStartGrade = 0.04f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Channel Features", meta=(ClampMin="0"))
	float ConfluenceMixMeters = 12.f;
};

UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGWaterAppearance : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Water")
	TObjectPtr<UMaterialInterface> Material;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Water")
	FLinearColor ShallowColor = FLinearColor(0.08f,0.65f,0.62f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Water")
	FLinearColor DeepColor = FLinearColor(0.02f,0.14f,0.32f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Water", meta=(ClampMin="0", ClampMax="1"))
	float FoamStrength = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Water", meta=(ClampMin="0"))
	float FlowAnimationScale = 1.f;

	/** Instantiate the universal water material using this appearance's overrides. */
	UMaterialInterface* CreateSurfaceMaterial(UObject* Outer) const;
};

UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGWaterEnvironment : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banks", meta=(ClampMin="0"))
	float MoistureReachMeters = 24.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banks", meta=(ClampMin="0", ClampMax="1"))
	float MoistureStrength = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banks", meta=(ClampMin="0"))
	float WetBandMeters = 2.f;

	/** Suppress matching foliage inside water and within the dry-side clearance. Empty tags match all layers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banks|Foliage")
	bool bSuppressFoliage = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banks|Foliage", meta=(ClampMin="0"))
	float FoliageClearanceMeters = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banks|Foliage")
	FGameplayTagContainer FoliageTags;

	/** Height above water for future crossing and flood exposure queries. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banks", meta=(ClampMin="0"))
	float FloodMarginMeters = 1.f;

	void ApplyBankSettings(struct FPWGModifierRecord& Record) const;
};

UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGWaterDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Identity")
	FName WaterId;

	/** Generic classification for gameplay queries, for example Freshwater. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Identity")
	FName WaterType;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Environment")
	TObjectPtr<UPWGWaterEnvironment> Environment;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Environment")
	TObjectPtr<UPWGWaterAppearance> Appearance;
};

UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGRiverDefinition : public UPWGWaterDefinition
{
	GENERATED_BODY()

public:
	/** Minimum normalized flow index in [0,1]. Include one river at zero. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Selection", meta=(ClampMin="0", ClampMax="1"))
	float MinimumFlow = 0.f;

	/** Open carve corridor key in the manager modifier library. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Channel")
	FName ChannelModifierId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Channel", meta=(ClampMin="0"))
	float WidthMeters = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Channel", meta=(ClampMin="0"))
	float DepthMeters = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Channel", meta=(ClampMin="0"))
	float BankWidthMeters = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Channel", meta=(ClampMin="0"))
	float SpeedMetersPerSecond = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Channel", meta=(ClampMin="0", ClampMax="1"))
	float MeanderStrength = 0.6f;

	/** Optional width multiplier by normalized flow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curves")
	TObjectPtr<UCurveFloat> WidthByFlow;

	/** Optional depth multiplier by normalized flow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curves")
	TObjectPtr<UCurveFloat> DepthByFlow;
};

UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGLakeDefinition : public UPWGWaterDefinition
{
	GENERATED_BODY()

public:
	/** Minimum elevation above sea level. The lowest profile also covers all lower basins. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Selection")
	float MinimumElevationMeters = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake", meta=(ClampMin="0"))
	float MaximumDepthMeters = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake", meta=(ClampMin="0"))
	float ShoreWidthMeters = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lake")
	bool bAllowOutlets = true;
};

UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGHydrologyLibrary : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Bump when edits to water, environment or modifier profiles make previous hydrology saves incompatible. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Persistence", meta=(ClampMin="1"))
	int32 SaveRevision = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Persistence", meta=(ClampMin="0"))
	int32 MaxExcludedRiverLinks = 8192;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings")
	TObjectPtr<UPWGHydrologyGeneration> Generation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings")
	TObjectPtr<UPWGHydrologyDrainage> Drainage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Definitions")
	TArray<TObjectPtr<UPWGRiverDefinition>> Rivers;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Definitions")
	TArray<TObjectPtr<UPWGLakeDefinition>> Lakes;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Definitions")
	TObjectPtr<UPWGWaterDefinition> Ocean;

	/** Validate even when hydrology is disabled. Pass the manager's modifier library. */
	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	bool ValidateHydrology(const UPWGModifierLibrary* Modifiers, TArray<FString>& Errors) const;

	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	UPWGRiverDefinition* SelectRiver(float NormalizedFlow) const;

	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	UPWGLakeDefinition* SelectLake(float ElevationMeters) const;

	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	UPWGWaterDefinition* FindWaterDefinition(FName WaterId) const;
};
