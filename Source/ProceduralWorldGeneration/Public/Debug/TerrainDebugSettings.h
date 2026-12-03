// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Debug/TerrainDebugColorMode.h"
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
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing")
	ETerrainDebugColorMode ColorMode = ETerrainDebugColorMode::Visibility;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|LOD")
	TArray<FColor> LODColors = {
		FColor(0, 220, 83),
		FColor(140, 219, 70),
		FColor(228, 216, 66),
		FColor(242, 161, 60),
		FColor(237, 83, 83),
		FColor(172, 101, 220),
		FColor(77, 140, 219)
	};

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|LOD")
	FColor InvalidLODColor = FColor(100, 100, 100);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Generation")
	FColor IdleColor = FColor(100, 100, 100);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Generation")
	FColor NoisePendingColor = FColor(230, 200, 60);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Generation")
	FColor NoiseReadyColor = FColor(0, 200, 200);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Generation")
	FColor MeshPendingColor = FColor(77, 140, 219);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Generation")
	FColor LODTransitionColor = FColor(172, 101, 220);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Generation")
	FColor VisualReadyColor = FColor(0, 220, 83);
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Screen")
	bool bShowCurrentChunk = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Screen", meta = (ClampMin = "0.1"))
	float ScreenTextScale = 1.5f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing")
	bool bDrawSurfaceTint = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SurfaceTintStrength = 0.65f;
};