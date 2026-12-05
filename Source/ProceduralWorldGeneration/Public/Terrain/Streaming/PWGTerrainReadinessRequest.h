// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Terrain/Streaming/PWGTerrainReadinessType.h"
#include "PWGTerrainReadinessRequest.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FTerrainReadinessRequest
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly,
		meta = (ToolTip = "Unique identifier used to match progress and completion events or cancel this request."))
	FGuid RequestID;

	UPROPERTY(BlueprintReadOnly, meta = (ToolTip = "World-space center of the readiness region. The region is evaluated in XY."))
	FVector WorldLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly,
		meta = (ToolTip = "Radius of the readiness region in centimetres. Zero checks only the chunk at the center."))
	float Radius = 0.f;

	UPROPERTY(BlueprintReadOnly, meta = (ToolTip = "Condition that each required chunk must satisfy for this request to complete."))
	ETerrainReadinessType ReadinessType = ETerrainReadinessType::Full;
};