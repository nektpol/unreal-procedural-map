// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Profiling/PWGTerrainProfiler.h"

class PROCEDURALWORLDGENERATION_API FPWGTerrainProfilingScope
{
public:
	FPWGTerrainProfilingScope(const FTerrainProfilerPtr& InProfiler, ETerrainProfilingOperation InOperation);

	FPWGTerrainProfilingScope(const FTerrainProfilerPtr& InProfiler, ETerrainProfilingOperation InOperation, const FIntPoint& InChunkCoordinate, int32 InLOD = INDEX_NONE, uint64 InRequestID = 0);

	~FPWGTerrainProfilingScope();

	FPWGTerrainProfilingScope(const FPWGTerrainProfilingScope&) = delete;
	FPWGTerrainProfilingScope& operator=(const FPWGTerrainProfilingScope&) = delete;

	FPWGTerrainProfilingScope(FPWGTerrainProfilingScope&&) = delete;
	FPWGTerrainProfilingScope& operator=(FPWGTerrainProfilingScope&&) = delete;

private:
	FTerrainProfilerPtr Profiler;

	FTerrainProfilingSample Sample;

	uint64 RecordingToken = 0;

	void Initialize(const FTerrainProfilerPtr& InProfiler, ETerrainProfilingOperation InOperation);
};

#define PWG_PROFILE_JOIN_INTERNAL(A, B) A##B
#define PWG_PROFILE_JOIN(A, B) PWG_PROFILE_JOIN_INTERNAL(A, B)

#define PWG_PROFILE_SCOPE(Profiler, Operation) \
	FPWGTerrainProfilingScope PWG_PROFILE_JOIN(PWGProfilingScope_, __LINE__)(Profiler, ETerrainProfilingOperation::Operation)

#define PWG_PROFILE_CHUNK_SCOPE(Profiler, Operation, Coordinate, LOD, RequestID) \
	FPWGTerrainProfilingScope PWG_PROFILE_JOIN(PWGProfilingScope_, __LINE__)(Profiler, ETerrainProfilingOperation::Operation, Coordinate, LOD, RequestID)