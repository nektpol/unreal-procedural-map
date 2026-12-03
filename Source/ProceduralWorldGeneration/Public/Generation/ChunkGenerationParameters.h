#pragma once

#include "CoreMinimal.h"
#include "DrawType.h"
#include "NoiseMap/NoiseMap.h"
#include "Curves/RichCurve.h"
#include "ChunkGenerationParameters.generated.h"

class UTerrainPalette;

USTRUCT(BlueprintType)
struct FChunkGenerationParameters
{
	GENERATED_BODY()
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true", ClampMin = "0", ClampMax = "6", UIMin = "0", UIMax = "6"))
	int32 LevelOfDetail = 0;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true", ClampMin = "10"))
	float CellSize = 10.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true", ClampMin = "0"))
	float HeightMultiplier = 500.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0001"))
	float GlobalScale = 1.0f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	FNoiseMapGenerationParameters NoiseGenerationParameters;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	ENoiseDrawType DrawType = ENoiseDrawType::Grayscale;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite,Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTerrainPalette> TerrainPalette;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite,Category = "Materials", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> TerrainMaterial;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite,Category = "Materials", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> NoiseMapMaterial;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite,Category = "Materials", meta = (AllowPrivateAccess = "true"))
	int32 MapChunkSize = 241;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Collision")
	bool bGenerateCollision = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Collision", meta = (ClampMin = "0", ClampMax = "6"))
	int32 CollisionLOD = 1;
	
	UPROPERTY()
	FRichCurve HeightCurve;
	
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