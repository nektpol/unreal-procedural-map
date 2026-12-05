// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "Profiling/Memory/PWGTerrainAsyncMemoryTypes.h"
#include "Templates/SharedPointer.h"

class PROCEDURALWORLDGENERATION_API FTerrainAsyncMemoryTracker
{
public:
	FTerrainAsyncMemoryTracker() = default;

	FTerrainAsyncMemoryTracker(const FTerrainAsyncMemoryTracker&) = delete;
	FTerrainAsyncMemoryTracker& operator=(const FTerrainAsyncMemoryTracker&) = delete;

	void RegisterAllocation(ETerrainAsyncMemoryCategory Category, uint64 Bytes);

	void ReleaseAllocation(ETerrainAsyncMemoryCategory Category, uint64 Bytes);

	void BuildSnapshot(FTerrainAsyncMemorySnapshot& OutSnapshot) const;

	void ResetPeaks();

private:
	mutable FCriticalSection DataLock;

	FTerrainAsyncMemorySnapshot Snapshot;

	static void RegisterStatistics(FTerrainAsyncMemoryStatistics& Statistics, uint64 Bytes);

	static void ReleaseStatistics(FTerrainAsyncMemoryStatistics& Statistics, uint64 Bytes);
};

using FTerrainAsyncMemoryTrackerPtr = TSharedPtr<FTerrainAsyncMemoryTracker, ESPMode::ThreadSafe>;