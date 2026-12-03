// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "../../Public/Terrain/TerrainReadinessType.h"
#include "TerrainReadinessRequest.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FTerrainReadinessRequest
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	FGuid RequestID;

	UPROPERTY(BlueprintReadOnly)
	FVector WorldLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly)
	float Radius = 0.f;

	UPROPERTY(BlueprintReadOnly)
	ETerrainReadinessType ReadinessType = ETerrainReadinessType::Full;
};