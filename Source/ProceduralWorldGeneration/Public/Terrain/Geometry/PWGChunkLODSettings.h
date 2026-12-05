// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "PWGChunkLODSettings.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FChunkLODSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LOD",
		meta = (ClampMin = "0", ClampMax = "6", UIMin = "0", UIMax = "6",
			ToolTip = "Visual detail level used within this distance threshold. LOD 0 is the most detailed."))
	int32 LODLevel = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LOD",
		meta = (ClampMin = "0", ToolTip = "Maximum distance in centimetres from the viewer to a chunk's bounds for this LOD."))
	float VisibleDistanceThreshold = 0.f;
};