// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"

enum class ETerrainGenerationTaskType : uint8
{
	Noise,
	Mesh,
	Collision,
	Count
};

enum class ETerrainRequestOutcome : uint8
{
	Pending,
	Applied,
	CancelledPending,
	NoLongerRequired,
	InvalidatedAfterDispatch,
	CancelledCompleted,
	OutdatedLOD,
	InvalidGeneratedData,
	SchedulerUnavailable,
	TargetUnavailable,
	Abandoned,
	Count
};

struct FTerrainRequestRecord
{
	uint64 Sequence = 0;
	uint64 RequestID = 0;
	ETerrainGenerationTaskType Type = ETerrainGenerationTaskType::Noise;
	FIntPoint ChunkCoordinate = FIntPoint::ZeroValue;
	int32 QueuedLOD = INDEX_NONE;
	int32 DispatchedLOD = INDEX_NONE;
	ETerrainRequestOutcome Outcome = ETerrainRequestOutcome::Pending;
	double EnqueueTimeSeconds = 0.0;
	double DispatchTimeSeconds = 0.0;
	double WorkerStartTimeSeconds = 0.0;
	double WorkerEndTimeSeconds = 0.0;
	double DeliveryTimeSeconds = 0.0;
	double TerminalTimeSeconds = 0.0;
	bool bDispatched = false;
	bool bWorkerCompleted = false;
	bool bDelivered = false;

	double GetGenerationDurationMs() const
	{
		return bWorkerCompleted ? FMath::Max(0.0, WorkerEndTimeSeconds - WorkerStartTimeSeconds) * 1000.0 : 0.0;
	}

	double GetLatencyMs() const
	{
		return Outcome != ETerrainRequestOutcome::Pending ? FMath::Max(0.0, TerminalTimeSeconds - EnqueueTimeSeconds) * 1000.0 : 0.0;
	}
};

struct FTerrainRequestStatistics
{
	uint64 Enqueued = 0;
	uint64 Dispatched = 0;
	uint64 WorkerCompleted = 0;
	uint64 Delivered = 0;
	uint64 Outstanding = 0;
	uint64 Terminal = 0;
	uint64 TerminalWithoutDispatch = 0;
	uint64 DiscardedAfterGeneration = 0;
	uint64 Outcomes[static_cast<int32>(ETerrainRequestOutcome::Count)] = {};
	double TotalWorkerGenerationMs = 0.0;
	double AppliedGenerationMs = 0.0;
	double DiscardedGenerationMs = 0.0;
	double TotalTerminalLatencyMs = 0.0;
	double TotalAppliedLatencyMs = 0.0;
	double MaxTerminalLatencyMs = 0.0;

	uint64 GetOutcomeCount(ETerrainRequestOutcome Outcome) const
	{
		const int32 Index = static_cast<int32>(Outcome);
		return Index >= 0 && Index < static_cast<int32>(ETerrainRequestOutcome::Count) ? Outcomes[Index] : 0;
	}

	double GetAverageTerminalLatencyMs() const
	{
		return Terminal ? TotalTerminalLatencyMs / static_cast<double>(Terminal) : 0.0;
	}

	double GetAverageAppliedLatencyMs() const
	{
		const uint64 Applied = GetOutcomeCount(ETerrainRequestOutcome::Applied);
		return Applied ? TotalAppliedLatencyMs / static_cast<double>(Applied) : 0.0;
	}
};

struct FTerrainRequestSnapshot
{
	FTerrainRequestStatistics Statistics[static_cast<int32>(ETerrainGenerationTaskType::Count)] = {};
	uint64 TotalTerminalRecords = 0;
	int32 StoredRecords = 0;
	uint64 OverwrittenRecords = 0;

	const FTerrainRequestStatistics& GetStatistics(ETerrainGenerationTaskType Type) const
	{
		const int32 Index = static_cast<int32>(Type);
		check(Index >= 0 && Index < static_cast<int32>(ETerrainGenerationTaskType::Count));
		return Statistics[Index];
	}
};

PROCEDURALWORLDGENERATION_API const TCHAR* GetTerrainRequestOutcomeName(ETerrainRequestOutcome Outcome);
