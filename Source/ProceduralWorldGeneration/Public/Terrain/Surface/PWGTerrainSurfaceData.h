// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Terrain/Surface/PWGTerrainType.h"
#include "PWGTerrainSurfaceData.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FTerrainSurfaceData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Terrain",
		meta = (ToolTip = "Grid coordinate of the chunk containing the sampled location."))
	FIntPoint ChunkCoordinate = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain", meta = (ToolTip = "Fractional XY position in the chunk's logical noise grid."))
	FVector2D SampleCoordinate = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain", meta = (ToolTip = "Queried world XY with the sampled terrain elevation as Z."))
	FVector WorldLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain",
		meta = (ToolTip = "Normalized noise value interpolated at the sampled location."))
	float NoiseValue = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain",
		meta = (ToolTip = "Sampled terrain elevation in absolute world Z, in centimetres."))
	float Height = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain",
		meta = (ToolTip = "Upward-facing unit normal estimated from the sampled height field."))
	FVector Normal = FVector::UpVector;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain",
		meta = (ToolTip = "Terrain inclination from horizontal in degrees. Flat terrain is 0."))
	float SlopeDegrees = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain",
		meta = (ToolTip = "Terrain grade as rise divided by run, multiplied by 100. A 45-degree slope is 100 percent."))
	float SlopePercentage = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain",
		meta = (ToolTip = "True when the palette classified the sampled noise value and Terrain Type contains a match."))
	bool bHasTerrainType = false;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain",
		meta = (ToolTip = "Palette classification for this sample. Read this field when Has Terrain Type is true."))
	FTerrainType TerrainType;
};