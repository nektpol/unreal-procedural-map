// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "PWGTerrainReadinessProgress.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FTerrainReadinessProgress
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly,
		meta = (ToolTip = "Number of chunks the requested region needs, including chunks that are not loaded."))
	int32 RequiredChunks = 0;

	UPROPERTY(BlueprintReadOnly, meta = (ToolTip = "Number of required chunks that satisfy the requested readiness type."))
	int32 ReadyChunks = 0;

	UPROPERTY(BlueprintReadOnly,
		meta = (ToolTip = "Fraction of required chunks that are ready, from 0 to 1. Zero when no chunks are required."))
	float Progress = 0.f;

	UPROPERTY(BlueprintReadOnly,
		meta = (ToolTip = "True when at least one chunk is required and all required chunks satisfy the requested readiness type."))
	bool bIsReady = false;

	void UpdateProgress()
	{
		Progress = RequiredChunks > 0
			? static_cast<float>(ReadyChunks) / RequiredChunks
			: 0.f;

		bIsReady = RequiredChunks > 0 && ReadyChunks == RequiredChunks;
	}
};