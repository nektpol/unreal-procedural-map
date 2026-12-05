// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Profiling/PWGTerrainProfiler.h"
#include "Profiling/Memory/PWGTerrainAsyncMemoryTracker.h"
#include "Profiling/Requests/PWGTerrainRequestTracker.h"

struct PROCEDURALWORLDGENERATION_API FTerrainProfilingContext
{
	FTerrainProfilerPtr Profiler;

	FTerrainAsyncMemoryTrackerPtr MemoryTracker;

	FTerrainRequestTicketPtr RequestTicket;

	uint64 RecordingToken = 0;

	uint64 RequestID = 0;

	FIntPoint ChunkCoordinate = FIntPoint::ZeroValue;

	int32 LOD = INDEX_NONE;

	void MarkRequestDispatched() const
	{
		if (RequestTicket.IsValid()) RequestTicket->MarkDispatched(LOD);
	}

	void MarkRequestWorkerCompleted(double StartTimeSeconds, double EndTimeSeconds) const
	{
		if (RequestTicket.IsValid()) RequestTicket->MarkWorkerCompleted(StartTimeSeconds, EndTimeSeconds);
	}

	void MarkRequestDelivered() const
	{
		if (RequestTicket.IsValid()) RequestTicket->MarkDelivered();
	}

	void FinishRequest(ETerrainRequestOutcome Outcome) const
	{
		if (RequestTicket.IsValid()) RequestTicket->Finish(Outcome);
	}

	bool IsValid() const;

	void RecordDuration(ETerrainProfilingOperation Operation, double StartTimeSeconds, double EndTimeSeconds) const;
};