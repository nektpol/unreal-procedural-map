// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "TerrainDebugSettings.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FTerrainDebugSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug")
	bool bEnabled = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Chunks")
	bool bDrawChunkBounds = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Chunks")
	bool bDrawChunkCoordinates = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Chunks")
	bool bDrawChunkLOD = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Chunks")
	bool bDrawGenerationState = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Chunks")
	bool bDrawCollisionState = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Streaming")
	bool bDrawStreamingSources = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Streaming")
	bool bDrawRetentionDistance = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Streaming")
	bool bDrawViewDistance = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Statistics")
	bool bShowRuntimeStatistics = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing", meta = (ClampMin = "0.01"))
	float RefreshInterval = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing", meta = (ClampMin = "0.0"))
	float DebugDrawDistance = 150000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing", meta = (ClampMin = "0.0"))
	float LineThickness = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing")
	float VerticalOffset = 100.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing", meta = (ClampMin = "0.1"))
	float TextScale = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing")
	bool bDrawInForeground = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors")
	FColor VisibleChunkColor = FColor::Green;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors")
	FColor HiddenChunkColor = FColor(100, 100, 100);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors")
	FColor StreamingSourceChunkColor = FColor::Orange;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors")
	FColor TextColor = FColor::White;
};