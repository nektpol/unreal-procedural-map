// Developed by Neko Creative Technologies

#include "Profiling/Requests/PWGTerrainRequestTracker.h"

#include "HAL/PlatformTime.h"
#include "Misc/ScopeLock.h"

const TCHAR* GetTerrainRequestOutcomeName(ETerrainRequestOutcome Outcome)
{
	switch (Outcome)
	{
	case ETerrainRequestOutcome::Pending: return TEXT("Pending");
	case ETerrainRequestOutcome::Applied: return TEXT("Applied");
	case ETerrainRequestOutcome::CancelledPending: return TEXT("Cancelled pending");
	case ETerrainRequestOutcome::NoLongerRequired: return TEXT("No longer required");
	case ETerrainRequestOutcome::InvalidatedAfterDispatch: return TEXT("Invalidated after dispatch");
	case ETerrainRequestOutcome::CancelledCompleted: return TEXT("Cancelled completed");
	case ETerrainRequestOutcome::OutdatedLOD: return TEXT("Outdated LOD");
	case ETerrainRequestOutcome::InvalidGeneratedData: return TEXT("Invalid generated data");
	case ETerrainRequestOutcome::SchedulerUnavailable: return TEXT("Scheduler unavailable");
	case ETerrainRequestOutcome::TargetUnavailable: return TEXT("Target unavailable");
	case ETerrainRequestOutcome::Abandoned: return TEXT("Abandoned");
	default: return TEXT("Unknown");
	}
}

FPWGTerrainRequestTicket::FPWGTerrainRequestTicket(const FTerrainRequestTrackerPtr& InTracker, const FTerrainRequestRecord& InRecord)
	: Tracker(InTracker), Record(InRecord)
{
}

FPWGTerrainRequestTicket::~FPWGTerrainRequestTicket()
{
	Finish(ETerrainRequestOutcome::Abandoned);
}

void FPWGTerrainRequestTicket::MarkDispatched(int32 LOD)
{
	if (Tracker.IsValid())
	{
		Tracker->MarkDispatched(Record, LOD);
	}
}

void FPWGTerrainRequestTicket::MarkWorkerCompleted(double StartTimeSeconds, double EndTimeSeconds)
{
	if (Tracker.IsValid())
	{
		Tracker->MarkWorkerCompleted(Record, StartTimeSeconds, EndTimeSeconds);
	}
}

void FPWGTerrainRequestTicket::MarkDelivered()
{
	if (Tracker.IsValid())
	{
		Tracker->MarkDelivered(Record);
	}
}

void FPWGTerrainRequestTicket::Finish(ETerrainRequestOutcome Outcome)
{
	if (Tracker.IsValid())
	{
		Tracker->Finish(Record, Outcome);
	}
}

FPWGTerrainRequestTracker::FPWGTerrainRequestTracker(int32 InHistoryCapacity)
	: HistoryCapacity(FMath::Clamp(InHistoryCapacity, 0, 1000000))
{
	History.Reserve(HistoryCapacity);
}

FTerrainRequestTicketPtr FPWGTerrainRequestTracker::RegisterRequest(ETerrainGenerationTaskType Type, uint64 RequestID, const FIntPoint& ChunkCoordinate, int32 LOD)
{
	const int32 Index = static_cast<int32>(Type);
	check(Index >= 0 && Index < static_cast<int32>(ETerrainGenerationTaskType::Count));

	FTerrainRequestRecord Record;
	Record.Type = Type;
	Record.RequestID = RequestID;
	Record.ChunkCoordinate = ChunkCoordinate;
	Record.QueuedLOD = LOD;
	Record.EnqueueTimeSeconds = FPlatformTime::Seconds();

	FTerrainRequestTicketPtr Ticket = MakeShared<FPWGTerrainRequestTicket, ESPMode::ThreadSafe>(FTerrainRequestTrackerPtr(AsShared()), Record);

	{
		FScopeLock Lock(&DataLock);
		FTerrainRequestStatistics& Stats = Snapshot.Statistics[Index];
		++Stats.Enqueued;
		++Stats.Outstanding;
	}
	return Ticket;
}

void FPWGTerrainRequestTracker::MarkDispatched(FTerrainRequestRecord& Record, int32 LOD)
{
	FScopeLock Lock(&DataLock);
	if (Record.Outcome != ETerrainRequestOutcome::Pending || Record.bDispatched)
	{
		return;
	}

	Record.bDispatched = true;
	Record.DispatchedLOD = LOD;
	Record.DispatchTimeSeconds = FPlatformTime::Seconds();
	++Snapshot.Statistics[static_cast<int32>(Record.Type)].Dispatched;
}

void FPWGTerrainRequestTracker::MarkWorkerCompleted(FTerrainRequestRecord& Record, double StartTimeSeconds, double EndTimeSeconds)
{
	FScopeLock Lock(&DataLock);
	if (Record.Outcome != ETerrainRequestOutcome::Pending || !Record.bDispatched || Record.bWorkerCompleted)
	{
		return;
	}

	Record.bWorkerCompleted = true;
	Record.WorkerStartTimeSeconds = StartTimeSeconds;
	Record.WorkerEndTimeSeconds = EndTimeSeconds;
	FTerrainRequestStatistics& Stats = Snapshot.Statistics[static_cast<int32>(Record.Type)];
	++Stats.WorkerCompleted;
	Stats.TotalWorkerGenerationMs += Record.GetGenerationDurationMs();
}

void FPWGTerrainRequestTracker::MarkDelivered(FTerrainRequestRecord& Record)
{
	FScopeLock Lock(&DataLock);
	if (Record.Outcome != ETerrainRequestOutcome::Pending || !Record.bWorkerCompleted || Record.bDelivered)
	{
		return;
	}

	Record.bDelivered = true;
	Record.DeliveryTimeSeconds = FPlatformTime::Seconds();
	++Snapshot.Statistics[static_cast<int32>(Record.Type)].Delivered;
}

void FPWGTerrainRequestTracker::Finish(FTerrainRequestRecord& Record, ETerrainRequestOutcome Outcome)
{
	const int32 OutcomeIndex = static_cast<int32>(Outcome);
	if (OutcomeIndex <= static_cast<int32>(ETerrainRequestOutcome::Pending) || OutcomeIndex >= static_cast<int32>(ETerrainRequestOutcome::Count))
	{
		return;
	}

	FScopeLock Lock(&DataLock);
	if (Record.Outcome != ETerrainRequestOutcome::Pending)
	{
		return;
	}

	Record.Outcome = Outcome;
	Record.TerminalTimeSeconds = FPlatformTime::Seconds();
	Record.Sequence = ++Snapshot.TotalTerminalRecords;

	FTerrainRequestStatistics& Stats = Snapshot.Statistics[static_cast<int32>(Record.Type)];
	check(Stats.Outstanding > 0);
	--Stats.Outstanding;
	++Stats.Terminal;
	++Stats.Outcomes[OutcomeIndex];

	if (!Record.bDispatched)
	{
		++Stats.TerminalWithoutDispatch;
	}

	const double LatencyMs = Record.GetLatencyMs();
	Stats.TotalTerminalLatencyMs += LatencyMs;
	Stats.MaxTerminalLatencyMs = FMath::Max(Stats.MaxTerminalLatencyMs, LatencyMs);

	if (Outcome == ETerrainRequestOutcome::Applied)
	{
		Stats.TotalAppliedLatencyMs += LatencyMs;
		Stats.AppliedGenerationMs += Record.GetGenerationDurationMs();
	}
	else if (Record.bWorkerCompleted)
	{
		++Stats.DiscardedAfterGeneration;
		Stats.DiscardedGenerationMs += Record.GetGenerationDurationMs();
	}

	if (HistoryCapacity > 0)
	{
		if (History.Num() < HistoryCapacity)
		{
			History.Add(Record);
			HistoryWriteIndex = History.Num() % HistoryCapacity;
		}
		else
		{
			History[HistoryWriteIndex] = Record;
			HistoryWriteIndex = (HistoryWriteIndex + 1) % HistoryCapacity;
		}
	}
	Snapshot.StoredRecords = History.Num();
	Snapshot.OverwrittenRecords = Snapshot.TotalTerminalRecords - static_cast<uint64>(Snapshot.StoredRecords);
}

void FPWGTerrainRequestTracker::BuildSnapshot(FTerrainRequestSnapshot& OutSnapshot, TArray<FTerrainRequestRecord>* OutRecentRecords) const
{
	FScopeLock Lock(&DataLock);
	OutSnapshot = Snapshot;
	if (!OutRecentRecords)
	{
		return;
	}

	OutRecentRecords->Reset(History.Num());
	const int32 OldestIndex = History.Num() == HistoryCapacity ? HistoryWriteIndex : 0;
	for (int32 Index = 0; Index < History.Num(); ++Index)
	{
		OutRecentRecords->Add(History[(OldestIndex + Index) % History.Num()]);
	}
}

uint64 FPWGTerrainRequestTracker::GetAllocatedBytes() const
{
	FScopeLock Lock(&DataLock);
	return static_cast<uint64>(History.GetAllocatedSize());
}
