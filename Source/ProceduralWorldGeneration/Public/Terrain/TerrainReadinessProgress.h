// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "TerrainReadinessProgress.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FTerrainReadinessProgress
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	int32 RequiredChunks = 0;

	UPROPERTY(BlueprintReadOnly)
	int32 ReadyChunks = 0;

	UPROPERTY(BlueprintReadOnly)
	float Progress = 0.f;

	UPROPERTY(BlueprintReadOnly)
	bool bIsReady = false;

	void UpdateProgress()
	{
		Progress = RequiredChunks > 0
			? static_cast<float>(ReadyChunks) / RequiredChunks
			: 0.f;

		bIsReady = RequiredChunks > 0 && ReadyChunks == RequiredChunks;
	}
};