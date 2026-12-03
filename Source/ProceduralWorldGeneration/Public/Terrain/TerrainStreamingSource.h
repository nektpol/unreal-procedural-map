// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "TerrainStreamingPriority.h"
#include "TerrainStreamingSource.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FTerrainStreamingSource
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FVector WorldLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0"))
	float Radius = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bRequiresVisual = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bRequiresCollision = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0", ClampMax = "6"))
	int32 VisualLOD = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	ETerrainStreamingPriority Priority = ETerrainStreamingPriority::Normal;
};