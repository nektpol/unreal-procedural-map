// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"

enum class ETerrainProfilingOperation : uint8
{
	// Terrain Manager
	TerrainUpdate,
	StreamingRequirementsUpdate,
	StreamingSourceCleanup,
	ChunkAcquisition,
	ChunkRelease,
	ChunkRecycling,
	MissingChunksGeneration,
	ChunkVisibilityUpdate,
	ReadinessUpdate,

	// Scheduler
	SchedulerPump,
	SchedulerTaskSelection,
	CompletedResultsProcessing,

	// Scheduler Waiting
	NoiseQueueWait,
	MeshQueueWait,
	CollisionQueueWait,

	// Worker Dispatch Waiting
	NoiseWorkerWait,
	MeshWorkerWait,
	CollisionWorkerWait,

	// Worker Execution
	NoiseGeneration,
	MeshGeneration,
	CollisionGeneration,

	// Result Delivery
	NoiseResultDelivery,
	MeshResultDelivery,
	CollisionResultDelivery,

	// Submission Waiting
	NoiseSubmissionWait,
	MeshSubmissionWait,
	CollisionSubmissionWait,

	// Game Thread Submission
	NoiseSubmission,
	MeshSubmission,
	CollisionSubmission,

	// Additional Operations
	TextureCreation,
	CollisionCooking,
	ChunkReset,
	SurfaceEvaluation,
	DebugSnapshotCreation,
	DebugUpdate,

	// Terrain Lifecycle
	TerrainGeneration,
	TerrainClear,
	ChunkSpawn,
	ChunkDestruction,
	ChunkDiscovery,
	ChunkAssignment,

	// Terrain Queries
	ProceduralSurfaceEvaluation,
	LoadedSurfaceEvaluation,

	// Chunk Lifecycle
	ChunkParameterAssignment,
	ChunkRequestInvalidation,
	ChunkNoiseDataRelease,
	ChunkVisualMeshClear,
	ChunkCollisionMeshClear,
	ChunkVisibilityTransition,
	ChunkLODTransition,
	ChunkCollisionStateUpdate,
	ChunkMaterialInitialization,
	ChunkTextureRelease,
	ChunkDebugTintClear,
	ChunkEndPlay,
	
	// Game Thread Submission
	VisualMeshSectionCreation,
	TextureMaterialAssignment,
	PlaneMeshCreation,
	
	MemorySnapshotCreation,

	// Texture creation breakdown (append to preserve existing operation IDs)
	TextureNoiseMapCopy,
	TexturePalettePreparation,
	TexturePixelColorGeneration,
	TextureCreateTransient,
	TextureResourceUpdate,

	// Texture resource recycling
	TextureContentCacheHit,
	TextureResourceAllocation,
	TextureResourceReuse,
	TextureRegionUpdate,
	TextureUploadBudgetFallback,
	TextureResourceFallback,
	TextureResourceRelease,
	TextureResourceIncompatible,
	TextureResourceNotReady,
	TextureBackingUnavailable,

	Count
	
};

PROCEDURALWORLDGENERATION_API const TCHAR* GetTerrainProfilingOperationName(ETerrainProfilingOperation Operation);

struct PROCEDURALWORLDGENERATION_API FTerrainProfilingStatistics
{
	uint64 SampleCount = 0;

	double TotalDurationMs = 0.0;

	double MinDurationMs = 0.0;

	double MaxDurationMs = 0.0;

	double LastDurationMs = 0.0;

	void AddSample(double DurationMs);

	double GetAverageDurationMs() const;

	bool HasSamples() const;

	void Reset();
};

struct FTerrainProfilingSample
{
	uint64 Sequence = 0;

	ETerrainProfilingOperation Operation = ETerrainProfilingOperation::TerrainUpdate;

	double StartTimeSeconds = 0.0;

	double DurationMs = 0.0;

	uint32 ThreadID = 0;

	FIntPoint ChunkCoordinate = FIntPoint::ZeroValue;

	int32 LOD = INDEX_NONE;

	uint64 RequestID = 0;

	bool bHasChunkCoordinate = false;
};

struct PROCEDURALWORLDGENERATION_API FTerrainProfilingSnapshot
{
	bool bEnabled = false;

	uint64 RecordingToken = 0;

	double StartTimeSeconds = 0.0;

	double DurationSeconds = 0.0;

	uint64 TotalSamples = 0;

	int32 StoredSamples = 0;

	uint64 OverwrittenSamples = 0;

	TArray<FTerrainProfilingStatistics> OperationStatistics;

	const FTerrainProfilingStatistics* FindStatistics(ETerrainProfilingOperation Operation) const;

	void Reset();
};