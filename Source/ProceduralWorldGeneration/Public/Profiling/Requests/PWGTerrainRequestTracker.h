// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "Templates/SharedPointer.h"
#include "Profiling/Requests/PWGTerrainRequestTypes.h"

class FPWGTerrainRequestTracker;
class FPWGTerrainRequestTicket;

using FTerrainRequestTrackerPtr = TSharedPtr<FPWGTerrainRequestTracker, ESPMode::ThreadSafe>;
using FTerrainRequestTicketPtr = TSharedPtr<FPWGTerrainRequestTicket, ESPMode::ThreadSafe>;

class PROCEDURALWORLDGENERATION_API FPWGTerrainRequestTicket
{
public:
	FPWGTerrainRequestTicket(const FTerrainRequestTrackerPtr& InTracker, const FTerrainRequestRecord& InRecord);
	~FPWGTerrainRequestTicket();

	FPWGTerrainRequestTicket(const FPWGTerrainRequestTicket&) = delete;
	FPWGTerrainRequestTicket& operator=(const FPWGTerrainRequestTicket&) = delete;

	void MarkDispatched(int32 LOD);
	void MarkWorkerCompleted(double StartTimeSeconds, double EndTimeSeconds);
	void MarkDelivered();
	void Finish(ETerrainRequestOutcome Outcome);

private:
	FTerrainRequestTrackerPtr Tracker;
	FTerrainRequestRecord Record;
};

class PROCEDURALWORLDGENERATION_API FPWGTerrainRequestTracker : public TSharedFromThis<FPWGTerrainRequestTracker, ESPMode::ThreadSafe>
{
public:
	explicit FPWGTerrainRequestTracker(int32 InHistoryCapacity = 16384);

	FTerrainRequestTicketPtr RegisterRequest(ETerrainGenerationTaskType Type, uint64 RequestID, const FIntPoint& ChunkCoordinate, int32 LOD);
	void BuildSnapshot(FTerrainRequestSnapshot& OutSnapshot, TArray<FTerrainRequestRecord>* OutRecentRecords = nullptr) const;
	uint64 GetAllocatedBytes() const;

private:
	friend class FPWGTerrainRequestTicket;

	mutable FCriticalSection DataLock;
	FTerrainRequestSnapshot Snapshot;
	TArray<FTerrainRequestRecord> History;
	const int32 HistoryCapacity;
	int32 HistoryWriteIndex = 0;

	void MarkDispatched(FTerrainRequestRecord& Record, int32 LOD);
	void MarkWorkerCompleted(FTerrainRequestRecord& Record, double StartTimeSeconds, double EndTimeSeconds);
	void MarkDelivered(FTerrainRequestRecord& Record);
	void Finish(FTerrainRequestRecord& Record, ETerrainRequestOutcome Outcome);
};
