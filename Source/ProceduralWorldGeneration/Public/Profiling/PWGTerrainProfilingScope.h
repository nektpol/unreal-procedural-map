// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Profiling/PWGTerrainProfiler.h"

class PROCEDURALWORLDGENERATION_API FTerrainProfilingScope
{
public:
	FTerrainProfilingScope(const FTerrainProfilerPtr& InProfiler, ETerrainProfilingOperation InOperation);

	FTerrainProfilingScope(const FTerrainProfilerPtr& InProfiler, ETerrainProfilingOperation InOperation, const FIntPoint& InChunkCoordinate, int32 InLOD = INDEX_NONE, uint64 InRequestID = 0);

	~FTerrainProfilingScope();

	FTerrainProfilingScope(const FTerrainProfilingScope&) = delete;
	FTerrainProfilingScope& operator=(const FTerrainProfilingScope&) = delete;

	FTerrainProfilingScope(FTerrainProfilingScope&&) = delete;
	FTerrainProfilingScope& operator=(FTerrainProfilingScope&&) = delete;

private:
	FTerrainProfilerPtr Profiler;

	FTerrainProfilingSample Sample;

	uint64 RecordingToken = 0;

	void Initialize(const FTerrainProfilerPtr& InProfiler, ETerrainProfilingOperation InOperation);
};

#define PWG_PROFILE_JOIN_INTERNAL(A, B) A##B
#define PWG_PROFILE_JOIN(A, B) PWG_PROFILE_JOIN_INTERNAL(A, B)

#define PWG_PROFILE_SCOPE(Profiler, Operation) \
	FTerrainProfilingScope PWG_PROFILE_JOIN(PWGProfilingScope_, __LINE__)(Profiler, ETerrainProfilingOperation::Operation)

#define PWG_PROFILE_CHUNK_SCOPE(Profiler, Operation, Coordinate, LOD, RequestID) \
	FTerrainProfilingScope PWG_PROFILE_JOIN(PWGProfilingScope_, __LINE__)(Profiler, ETerrainProfilingOperation::Operation, Coordinate, LOD, RequestID)