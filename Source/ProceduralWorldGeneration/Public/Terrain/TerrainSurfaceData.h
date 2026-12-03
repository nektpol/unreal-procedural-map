// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "TerrainType.h"
#include "TerrainSurfaceData.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FTerrainSurfaceData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	FIntPoint ChunkCoordinate = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	FVector2D SampleCoordinate = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	FVector WorldLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	float NoiseValue = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	float Height = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	FVector Normal = FVector::UpVector;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	float SlopeDegrees = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	float SlopePercentage = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	bool bHasTerrainType = false;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	FTerrainType TerrainType;
};