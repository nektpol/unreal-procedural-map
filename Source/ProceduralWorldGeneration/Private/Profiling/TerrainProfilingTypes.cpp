// Developed by Neko Creative Technologies

#include "Profiling/TerrainProfilingTypes.h"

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