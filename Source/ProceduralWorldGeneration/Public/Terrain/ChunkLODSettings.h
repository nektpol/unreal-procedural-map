// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "ChunkLODSettings.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FChunkLODSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LOD", meta = (ClampMin = "0", ClampMax = "6", UIMin = "0", UIMax = "6"))
	int32 LODLevel = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LOD", meta = (ClampMin = "0"))
	float VisibleDistanceThreshold = 0.f;
};