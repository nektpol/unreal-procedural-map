// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Profiling/TerrainProfiler.h"
#include "Profiling/TerrainAsyncMemoryTracker.h"

struct PROCEDURALWORLDGENERATION_API FTerrainProfilingContext
{
	FTerrainProfilerPtr Profiler;

	FTerrainAsyncMemoryTrackerPtr MemoryTracker;

	uint64 RecordingToken = 0;

	uint64 RequestID = 0;

	FIntPoint ChunkCoordinate = FIntPoint::ZeroValue;

	int32 LOD = INDEX_NONE;

	bool IsValid() const;

	void RecordDuration(ETerrainProfilingOperation Operation, double StartTimeSeconds, double EndTimeSeconds) const;
};