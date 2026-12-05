// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Terrain/Streaming/PWGTerrainStreamingSource.h"

struct PROCEDURALWORLDGENERATION_API FTerrainDebugChunkData
{
	FIntPoint ChunkCoordinate = FIntPoint::ZeroValue;

	FVector WorldLocation = FVector::ZeroVector;

	FBox2D Bounds = FBox2D(ForceInit);

	int32 CurrentLOD = INDEX_NONE;
	int32 DesiredLOD = INDEX_NONE;
	int32 RequestedLOD = INDEX_NONE;

	bool bVisible = false;

	bool bNoiseReady = false;
	bool bVisualReady = false;
	bool bCollisionReady = false;

	bool bNoiseRequested = false;
	bool bCollisionRequested = false;
	bool bCollisionRequired = false;

	bool bRequiredByStreamingSource = false;
};

struct PROCEDURALWORLDGENERATION_API FTerrainDebugStreamingSourceData
{
	FGuid SourceID;

	FTerrainStreamingSource Source;
};

struct PROCEDURALWORLDGENERATION_API FTerrainDebugSchedulerData
{
	int32 PendingNoiseTasks = 0;
	int32 PendingMeshTasks = 0;
	int32 PendingCollisionTasks = 0;

	int32 ActiveNoiseTasks = 0;
	int32 ActiveMeshTasks = 0;
	int32 ActiveCollisionTasks = 0;

	int32 CompletedResults = 0;

	int32 GetTotalPendingTasks() const
	{
		return PendingNoiseTasks + PendingMeshTasks + PendingCollisionTasks;
	}

	int32 GetTotalActiveTasks() const
	{
		return ActiveNoiseTasks + ActiveMeshTasks + ActiveCollisionTasks;
	}
};

struct PROCEDURALWORLDGENERATION_API FTerrainDebugSnapshot
{
	FVector ViewerLocation = FVector::ZeroVector;

	double ChunkWorldSize = 0.0;

	float MaxViewDistance = 0.f;
	float RetentionDistance = 0.f;
	float CollisionDistance = 0.f;

	int32 AssignedChunkCount = 0;
	int32 PooledChunkCount = 0;

	int32 VisibleChunkCount = 0;
	int32 NoiseReadyChunkCount = 0;
	int32 VisualReadyChunkCount = 0;
	int32 CollisionReadyChunkCount = 0;

	int32 StreamingSourceCount = 0;
	int32 StreamingRequirementCount = 0;
	int32 ReadinessRequestCount = 0;

	FTerrainDebugSchedulerData SchedulerData;

	TArray<FTerrainDebugChunkData> Chunks;
	TArray<FTerrainDebugStreamingSourceData> StreamingSources;
};