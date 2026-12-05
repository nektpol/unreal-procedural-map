// Developed by Neko Creative Technologies

#include "Profiling/Memory/PWGTerrainAsyncMemoryTracker.h"

#include "Misc/ScopeLock.h"

void FPWGTerrainAsyncMemoryTracker::RegisterStatistics(FTerrainAsyncMemoryStatistics& Statistics, uint64 Bytes)
{
	Statistics.CurrentBytes += Bytes;

	Statistics.TotalRegisteredBytes += Bytes;

	++Statistics.ActivePayloads;
	++Statistics.TotalRegisteredPayloads;

	Statistics.PeakBytes = FMath::Max(Statistics.PeakBytes, Statistics.CurrentBytes);
}

void FPWGTerrainAsyncMemoryTracker::ReleaseStatistics(FTerrainAsyncMemoryStatistics& Statistics, uint64 Bytes)
{
	check(Statistics.CurrentBytes >= Bytes);
	check(Statistics.ActivePayloads > 0);

	Statistics.CurrentBytes -= Bytes;

	--Statistics.ActivePayloads;
}

void FPWGTerrainAsyncMemoryTracker::RegisterAllocation(ETerrainAsyncMemoryCategory Category, uint64 Bytes)
{
	const int32 Index = static_cast<int32>(Category);

	check(Index >= 0 && Index < static_cast<int32>(ETerrainAsyncMemoryCategory::Count));

	FScopeLock Lock(&DataLock);

	RegisterStatistics(Snapshot.Categories[Index], Bytes);

	RegisterStatistics(Snapshot.Total, Bytes);
}

void FPWGTerrainAsyncMemoryTracker::ReleaseAllocation(ETerrainAsyncMemoryCategory Category, uint64 Bytes)
{
	const int32 Index = static_cast<int32>(Category);

	check(Index >= 0 && Index < static_cast<int32>(ETerrainAsyncMemoryCategory::Count));

	FScopeLock Lock(&DataLock);

	ReleaseStatistics(Snapshot.Categories[Index], Bytes);

	ReleaseStatistics(Snapshot.Total, Bytes);
}

void FPWGTerrainAsyncMemoryTracker::BuildSnapshot(FTerrainAsyncMemorySnapshot& OutSnapshot) const
{
	FScopeLock Lock(&DataLock);

	OutSnapshot = Snapshot;
}

void FPWGTerrainAsyncMemoryTracker::ResetPeaks()
{
	FScopeLock Lock(&DataLock);

	for (FTerrainAsyncMemoryStatistics& Statistics : Snapshot.Categories)
	{
		Statistics.PeakBytes = Statistics.CurrentBytes;
	}

	Snapshot.Total.PeakBytes = Snapshot.Total.CurrentBytes;
}