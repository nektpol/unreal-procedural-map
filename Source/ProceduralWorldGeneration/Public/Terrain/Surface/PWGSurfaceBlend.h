// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "PWGSurfaceBlend.generated.h"

class UPWGSurfaceLibrary;
struct FPWGBiomeShading;
struct FPWGBiomeRule;
struct FNoiseMap;
struct FRichCurve;

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGSurfaceBlendSettings
{
	GENERATED_BODY()

	/** Zero disables the surface grid. N cells produce N+1 samples including both borders. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Surfaces", meta=(ClampMin="0", ClampMax="256"))
	int32 CellsPerChunk = 32;

	/** Highest-weight distinct surface keys retained at each sample. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Surfaces", meta=(ClampMin="1", ClampMax="4"))
	int32 MaxContributors = 4;
};

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGSurfaceContribution
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Surfaces")
	FName SurfaceId;

	UPROPERTY(BlueprintReadOnly, Category="Surfaces")
	int32 SurfaceIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="Surfaces")
	int32 PrimarySlice = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="Surfaces")
	int32 SecondarySlice = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="Surfaces")
	float Weight = 0;
};

// Plain immutable inputs for async generation. Indices identify recipes, not shared texture slices.
struct PROCEDURALWORLDGENERATION_API FPWGSurfacePlan
{
	TArray<FPWGSurfaceContribution> Table;
	TArray<int32> RuleIndices;
	int32 Fallback = INDEX_NONE;
	int32 Cells = 0;
	int32 Limit = 4;

	static FPWGSurfacePlan Capture(const UPWGSurfaceLibrary* Library, const TArray<FPWGBiomeRule>& Rules,
		const FPWGSurfaceBlendSettings& Settings);
};

struct FPWGSurfacePoint
{
	uint16 Indices[4] = {};
	uint8 Weights[4] = {};
	uint8 Temperature = 0;
	uint8 Rain = 0;
};

struct PROCEDURALWORLDGENERATION_API FPWGSurfaceGrid
{
	TArray<FPWGSurfaceContribution> Table;
	TArray<FPWGSurfacePoint> Points;
	int32 Cells = 0;
	int32 Limit = 4;

	void Build(const FPWGBiomeShading& Shading, const FNoiseMap& Noise, float CellSize,
		float HeightMultiplier, const FRichCurve& Curve);
	TArray<FPWGSurfaceContribution> Sample(FVector2D UV) const;
	uint64 GetAllocatedBytes() const { return Table.GetAllocatedSize() + Points.GetAllocatedSize(); }
};
