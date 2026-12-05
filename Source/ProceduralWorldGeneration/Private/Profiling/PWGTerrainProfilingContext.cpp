// Developed by Neko Creative Technologies

#include "Profiling/PWGTerrainProfilingContext.h"
#include "HAL/PlatformTLS.h"

bool FTerrainProfilingContext::IsValid() const
{
	return Profiler.IsValid() && RecordingToken != 0 && Profiler->GetRecordingToken() == RecordingToken;
}

void FTerrainProfilingContext::RecordDuration(ETerrainProfilingOperation Operation, double StartTimeSeconds, double EndTimeSeconds) const
{
	if (!IsValid() || !FMath::IsFinite(StartTimeSeconds) || !FMath::IsFinite(EndTimeSeconds) || EndTimeSeconds < StartTimeSeconds)
	{
		return;
	}

	FTerrainProfilingSample Sample;
	Sample.Operation = Operation;
	Sample.StartTimeSeconds = StartTimeSeconds;
	Sample.DurationMs = (EndTimeSeconds - StartTimeSeconds) * 1000.0;
	Sample.ThreadID = FPlatformTLS::GetCurrentThreadId();
	Sample.ChunkCoordinate = ChunkCoordinate;
	Sample.LOD = LOD;
	Sample.RequestID = RequestID;
	Sample.bHasChunkCoordinate = true;

	Profiler->RecordSample(RecordingToken, MoveTemp(Sample));
}
