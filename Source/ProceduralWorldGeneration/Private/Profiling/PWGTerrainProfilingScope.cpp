// Developed by Neko Creative Technologies

#include "Profiling/PWGTerrainProfilingScope.h"

#include "HAL/PlatformTime.h"
#include "HAL/PlatformTLS.h"

FPWGTerrainProfilingScope::FPWGTerrainProfilingScope(const FTerrainProfilerPtr& InProfiler, ETerrainProfilingOperation InOperation)
{
	Initialize(InProfiler, InOperation);
}

FPWGTerrainProfilingScope::FPWGTerrainProfilingScope(const FTerrainProfilerPtr& InProfiler, ETerrainProfilingOperation InOperation, const FIntPoint& InChunkCoordinate, int32 InLOD, uint64 InRequestID)
{
	Initialize(InProfiler, InOperation);

	if (RecordingToken == 0)
	{
		return;
	}

	Sample.ChunkCoordinate = InChunkCoordinate;

	Sample.LOD = InLOD;

	Sample.RequestID = InRequestID;

	Sample.bHasChunkCoordinate = true;
}

void FPWGTerrainProfilingScope::Initialize(const FTerrainProfilerPtr& InProfiler, ETerrainProfilingOperation InOperation)
{
	if (!InProfiler.IsValid())
	{
		return;
	}

	RecordingToken = InProfiler->GetRecordingToken();

	if (RecordingToken == 0)
	{
		return;
	}

	Profiler = InProfiler;

	Sample.Operation = InOperation;

	Sample.ThreadID = FPlatformTLS::GetCurrentThreadId();

	Sample.StartTimeSeconds = FPlatformTime::Seconds();
}

FPWGTerrainProfilingScope::~FPWGTerrainProfilingScope()
{
	if (RecordingToken == 0 || !Profiler.IsValid())
	{
		return;
	}

	Sample.DurationMs = (FPlatformTime::Seconds() - Sample.StartTimeSeconds) * 1000.0;

	Profiler->RecordSample(RecordingToken, MoveTemp(Sample));
}