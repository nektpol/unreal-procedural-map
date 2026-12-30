#pragma once

#include "CoreMinimal.h"
#include "Generation/PWGDrawType.h"
#include "NoiseMap/PWGNoiseMap.h"
#include "Curves/RichCurve.h"
#include "PWGChunkGenerationParameters.generated.h"

class UPWGFoliageDefinition;
class UMaterialInterface;
class UPWGTerrainPalette;

USTRUCT(BlueprintType)
struct FChunkGenerationParameters
{
	GENERATED_BODY()
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation",
		meta = (AllowPrivateAccess = "true", ClampMin = "0", ClampMax = "6", UIMin = "0", UIMax = "6",
			ToolTip = "Initial visual mesh LOD to request when assigning a chunk. LOD 0 is the most detailed."))
	int32 LevelOfDetail = 0;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation",
		meta = (AllowPrivateAccess = "true", ClampMin = "10",
			ToolTip = "Base distance in centimetres between adjacent terrain samples before global scaling."))
	float CellSize = 10.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation",
		meta = (AllowPrivateAccess = "true", ClampMin = "0", ToolTip = "Base multiplier for terrain elevation before global scaling."))
	float HeightMultiplier = 500.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "0.0001", ToolTip = "Scales horizontal sample spacing and the height multiplier together."))
	float GlobalScale = 1.0f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation",
		meta = (AllowPrivateAccess = "true",
			ToolTip = "Seed, scale, octaves, and other settings used to generate the chunk's noise map."))
	FNoiseMapGenerationParameters NoiseGenerationParameters;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation",
		meta = (AllowPrivateAccess = "true",
			ToolTip = "Chooses a flat grayscale noise preview, a flat palette-colored preview, or a height-displaced terrain mesh."))
	ENoiseDrawType DrawType = ENoiseDrawType::Grayscale;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite,Category = "Map Generation",
		meta = (AllowPrivateAccess = "true",
			ToolTip = "Palette used to classify terrain from normalized noise and color the terrain texture."))
	TObjectPtr<UPWGTerrainPalette> TerrainPalette;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite,Category = "Materials",
		meta = (AllowPrivateAccess = "true",
			ToolTip = "Material for the palette-colored preview and terrain mesh. Use the Texture parameter for the generated color texture."))
	TObjectPtr<UMaterialInterface> TerrainMaterial;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite,Category = "Materials",
		meta = (AllowPrivateAccess = "true",
			ToolTip = "Material for the grayscale preview. Use the Texture parameter for the generated noise texture."))
	TObjectPtr<UMaterialInterface> NoiseMapMaterial;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite,Category = "Materials",
		meta = (AllowPrivateAccess = "true",
			ToolTip = "Number of logical noise samples along one chunk edge, including both endpoints. The cell count is one less."))
	int32 MapChunkSize = 241;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Collision",
		meta = (ToolTip = "Allows collision meshes to be generated when the viewer or a streaming source requests collision."))
	bool bGenerateCollision = true;

	/** Stage Chaos triangle cooks on workers in game worlds. Editor previews remain synchronous.
	 * The manager's Max Concurrent Collision Tasks also limits pending cooks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Collision", meta=(EditCondition="bGenerateCollision"))
	bool bAsyncCollisionCooking = true;

	/** Per-axis tile count for full-detail async collision. One keeps a single body.
	 * Larger grids trade more components and initial cooks for smaller local updates. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Collision", meta=(EditCondition="bGenerateCollision && bAsyncCollisionCooking", ClampMin="1", ClampMax="8"))
	int32 CollisionTilesPerAxis = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Collision",
		meta = (ClampMin = "0", ClampMax = "6",
			ToolTip = "Mesh LOD used for collision, independent of the visual LOD. LOD 0 is the most detailed."))
	int32 CollisionLOD = 1;
	
	UPROPERTY()
	FRichCurve HeightCurve;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water",
		meta = (ToolTip = "Assign a surface material to enable horizontal water planes in mesh mode. Clear to disable."))
	TObjectPtr<UMaterialInterface> WaterSurfaceMaterial = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water",
		meta = (ToolTip = "Water height in centimeters above the chunk origin, after terrain scaling."))
	float WaterLevel = 1000.f;

	/** Optional base grass. Its placement is independent of additional layers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Foliage")
	TObjectPtr<UPWGFoliageDefinition> GrassDefinition = nullptr;

	/** Additional decorative grasses and wildflowers. Empty and repeated assets are ignored. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Foliage")
	TArray<TObjectPtr<UPWGFoliageDefinition>> AdditionalGrassDefinitions;

	float GetScaledCellSize() const
	{
		return CellSize * GlobalScale;
	}

	float GetScaledHeightMultiplier() const
	{
		return HeightMultiplier * GlobalScale;
	}

	double GetChunkWorldSize() const
	{
		return (MapChunkSize - 1) * static_cast<double>(GetScaledCellSize());
	}
};
