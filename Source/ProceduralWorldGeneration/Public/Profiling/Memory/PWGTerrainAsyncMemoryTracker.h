// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "Profiling/Memory/PWGTerrainAsyncMemoryTypes.h"
#include "Templates/SharedPointer.h"

class PROCEDURALWORLDGENERATION_API FPWGTerrainAsyncMemoryTracker
{
public:
	FPWGTerrainAsyncMemoryTracker() = default;

	FPWGTerrainAsyncMemoryTracker(const FPWGTerrainAsyncMemoryTracker&) = delete;
	FPWGTerrainAsyncMemoryTracker& operator=(const FPWGTerrainAsyncMemoryTracker&) = delete;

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

using FTerrainAsyncMemoryTrackerPtr = TSharedPtr<FPWGTerrainAsyncMemoryTracker, ESPMode::ThreadSafe>;