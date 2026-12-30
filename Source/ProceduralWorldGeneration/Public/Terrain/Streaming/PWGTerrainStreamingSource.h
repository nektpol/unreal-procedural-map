// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Terrain/Streaming/PWGTerrainStreamingPriority.h"
#include "PWGTerrainStreamingSource.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FTerrainStreamingSource
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ToolTip = "World-space center of the streaming source. Chunk selection uses its XY position."))
	FVector WorldLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "0.0", ToolTip = "Streaming radius in centimetres. Zero requests only the chunk at the center."))
	float Radius = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ToolTip = "Requests visible terrain at the configured visual LOD for chunks covered by this source."))
	bool bRequiresVisual = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ToolTip = "Requests collision for chunks covered by this source when collision generation is enabled."))
	bool bRequiresCollision = false;

	/** Keeps published terrain collision available to the local navigation generator. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Navigation")
	bool bRequiresNavigation = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "0", ClampMax = "6",
			ToolTip = "Visual detail requested when this source requires visible terrain. LOD 0 is the most detailed."))
	int32 VisualLOD = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ToolTip = "Scheduling priority for terrain generation requested by this source."))
	ETerrainStreamingPriority Priority = ETerrainStreamingPriority::Normal;
};