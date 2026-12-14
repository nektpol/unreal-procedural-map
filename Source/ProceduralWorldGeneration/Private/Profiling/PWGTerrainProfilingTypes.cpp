// Developed by Neko Creative Technologies

#include "Profiling/PWGTerrainProfilingTypes.h"

const TCHAR* GetTerrainProfilingOperationName(ETerrainProfilingOperation Operation)
{
#define PWG_OPERATION_NAME(Name) \
	case ETerrainProfilingOperation::Name: return TEXT(#Name);

	switch (Operation)
	{
		PWG_OPERATION_NAME(TerrainUpdate)
		PWG_OPERATION_NAME(StreamingRequirementsUpdate)
		PWG_OPERATION_NAME(StreamingSourceCleanup)
		PWG_OPERATION_NAME(ChunkAcquisition)
		PWG_OPERATION_NAME(ChunkRelease)
		PWG_OPERATION_NAME(ChunkRecycling)
		PWG_OPERATION_NAME(MissingChunksGeneration)
		PWG_OPERATION_NAME(ChunkVisibilityUpdate)
		PWG_OPERATION_NAME(ReadinessUpdate)

		PWG_OPERATION_NAME(SchedulerPump)
		PWG_OPERATION_NAME(SchedulerTaskSelection)
		PWG_OPERATION_NAME(CompletedResultsProcessing)

		PWG_OPERATION_NAME(NoiseQueueWait)
		PWG_OPERATION_NAME(MeshQueueWait)
		PWG_OPERATION_NAME(CollisionQueueWait)

		PWG_OPERATION_NAME(NoiseWorkerWait)
		PWG_OPERATION_NAME(MeshWorkerWait)
		PWG_OPERATION_NAME(CollisionWorkerWait)

		PWG_OPERATION_NAME(NoiseGeneration)
		PWG_OPERATION_NAME(MeshGeneration)
		PWG_OPERATION_NAME(CollisionGeneration)

		PWG_OPERATION_NAME(NoiseResultDelivery)
		PWG_OPERATION_NAME(MeshResultDelivery)
		PWG_OPERATION_NAME(CollisionResultDelivery)

		PWG_OPERATION_NAME(NoiseSubmissionWait)
		PWG_OPERATION_NAME(MeshSubmissionWait)
		PWG_OPERATION_NAME(CollisionSubmissionWait)

		PWG_OPERATION_NAME(NoiseSubmission)
		PWG_OPERATION_NAME(MeshSubmission)
		PWG_OPERATION_NAME(CollisionSubmission)

		PWG_OPERATION_NAME(TextureCreation)
		PWG_OPERATION_NAME(CollisionCooking)
		PWG_OPERATION_NAME(ChunkReset)
		PWG_OPERATION_NAME(SurfaceEvaluation)
		PWG_OPERATION_NAME(DebugSnapshotCreation)
		PWG_OPERATION_NAME(DebugUpdate)

		PWG_OPERATION_NAME(TerrainGeneration)
		PWG_OPERATION_NAME(TerrainClear)
		PWG_OPERATION_NAME(ChunkSpawn)
		PWG_OPERATION_NAME(ChunkDestruction)
		PWG_OPERATION_NAME(ChunkDiscovery)
		PWG_OPERATION_NAME(ChunkAssignment)

		PWG_OPERATION_NAME(ProceduralSurfaceEvaluation)
		PWG_OPERATION_NAME(LoadedSurfaceEvaluation)
		
		PWG_OPERATION_NAME(ChunkParameterAssignment)
		PWG_OPERATION_NAME(ChunkRequestInvalidation)
		PWG_OPERATION_NAME(ChunkNoiseDataRelease)
		PWG_OPERATION_NAME(ChunkVisualMeshClear)
		PWG_OPERATION_NAME(ChunkCollisionMeshClear)
		PWG_OPERATION_NAME(ChunkVisibilityTransition)
		PWG_OPERATION_NAME(ChunkLODTransition)
		PWG_OPERATION_NAME(ChunkCollisionStateUpdate)
		PWG_OPERATION_NAME(ChunkMaterialInitialization)
		PWG_OPERATION_NAME(ChunkTextureRelease)
		PWG_OPERATION_NAME(ChunkDebugTintClear)
		PWG_OPERATION_NAME(ChunkEndPlay)
		
		PWG_OPERATION_NAME(VisualMeshSectionCreation)
		PWG_OPERATION_NAME(TextureMaterialAssignment)
		PWG_OPERATION_NAME(PlaneMeshCreation)
		
		PWG_OPERATION_NAME(MemorySnapshotCreation)

		PWG_OPERATION_NAME(TextureNoiseMapCopy)
		PWG_OPERATION_NAME(TexturePalettePreparation)
		PWG_OPERATION_NAME(TexturePixelColorGeneration)
		PWG_OPERATION_NAME(TextureCreateTransient)
		PWG_OPERATION_NAME(TextureResourceUpdate)
		PWG_OPERATION_NAME(TextureContentCacheHit)
		PWG_OPERATION_NAME(TextureResourceAllocation)
		PWG_OPERATION_NAME(TextureResourceReuse)
		PWG_OPERATION_NAME(TextureRegionUpdate)
		PWG_OPERATION_NAME(TextureUploadBudgetFallback)
		PWG_OPERATION_NAME(TextureResourceFallback)
		PWG_OPERATION_NAME(TextureResourceRelease)
		PWG_OPERATION_NAME(TextureResourceIncompatible)
		PWG_OPERATION_NAME(TextureResourceNotReady)
		PWG_OPERATION_NAME(TextureBackingUnavailable)
	default:
		return TEXT("Unknown");
	}

#undef PWG_OPERATION_NAME
}

void FTerrainProfilingStatistics::AddSample(double DurationMs)
{
	if (!FMath::IsFinite(DurationMs) || DurationMs < 0.0)
	{
		return;
	}

	if (SampleCount == 0)
	{
		MinDurationMs = DurationMs;
		MaxDurationMs = DurationMs;
	}
	else
	{
		MinDurationMs = FMath::Min(MinDurationMs, DurationMs);
		MaxDurationMs = FMath::Max(MaxDurationMs, DurationMs);
	}

	++SampleCount;

	TotalDurationMs += DurationMs;
	LastDurationMs = DurationMs;
}

double FTerrainProfilingStatistics::GetAverageDurationMs() const
{
	return SampleCount > 0
		? TotalDurationMs / static_cast<double>(SampleCount)
		: 0.0;
}

bool FTerrainProfilingStatistics::HasSamples() const
{
	return SampleCount > 0;
}

void FTerrainProfilingStatistics::Reset()
{
	*this = FTerrainProfilingStatistics();
}

const FTerrainProfilingStatistics* FTerrainProfilingSnapshot::FindStatistics(ETerrainProfilingOperation Operation) const
{
	const int32 Index = static_cast<int32>(Operation);

	return OperationStatistics.IsValidIndex(Index)
		? &OperationStatistics[Index]
		: nullptr;
}

void FTerrainProfilingSnapshot::Reset()
{
	*this = FTerrainProfilingSnapshot();
}