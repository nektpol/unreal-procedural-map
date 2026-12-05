// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Profiling/PWGFrameProfilingTypes.h"
#include "Profiling/PWGTerrainProfilingTypes.h"

struct FPWGHitchOperationStatistics
{
	ETerrainProfilingOperation Operation = ETerrainProfilingOperation::Count;
	int32 SampleCount = 0;
	double InclusiveMs = 0.0;
	double ExclusiveMs = 0.0;
};

struct FPWGHitchOperationOverlap
{
	FTerrainProfilingSample Sample;
	double OverlapMs = 0.0;
};

struct FPWGHitchCorrelationRecord
{
	FPWGHitchSample Hitch;
	bool bProfilerAvailable = false;
	bool bHistoryMayBeIncomplete = false;
	bool bRecordingCoversFrame = false;
	uint64 HistoryFirstSequence = 0;
	uint64 HistoryLastSequence = 0;
	int32 GameThreadSampleCount = 0;
	int32 ObservedWorkerSampleCount = 0;
	double ObservedWorkerOverlapMs = 0.0;
	double InclusiveGameThreadMs = 0.0;
	double AttributedGameThreadMs = 0.0;
	double UnattributedMs = 0.0;
	double CorrelationCostMs = 0.0;
	TArray<FPWGHitchOperationStatistics> Operations;
	TArray<FPWGHitchOperationOverlap> LargestOverlaps;

	bool HasCompleteAvailableHistory() const
	{
		return bProfilerAvailable && bRecordingCoversFrame && !bHistoryMayBeIncomplete;
	}
};

struct FPWGHitchCorrelationHistory
{
	static constexpr int32 Capacity = 1024;
	uint64 TotalRecords = 0;
	uint64 IncompleteRecords = 0;
	uint64 UnavailableRecords = 0;
	double TotalCorrelationCostMs = 0.0;
	double MaxCorrelationCostMs = 0.0;
	FPWGHitchCorrelationRecord Latest;
	FPWGHitchCorrelationRecord Worst;
	TArray<FPWGHitchCorrelationRecord> Records;
	int32 WriteIndex = 0;

	void Reset();
	void Add(FPWGHitchCorrelationRecord Record);
	void CopyRecentRecords(TArray<FPWGHitchCorrelationRecord>& OutRecords) const;
};

class FPWGHitchCorrelator
{
public:
	static FPWGHitchCorrelationRecord Build(const FPWGHitchSample& Hitch, const TArray<FTerrainProfilingSample>& Samples, uint32 GameThreadID, bool bProfilerAvailable, bool bRecordingCoversFrame, bool bHistoryMayBeIncomplete);
	static bool IsGameThreadWork(ETerrainProfilingOperation Operation);
	static bool IsWorkerGeneration(ETerrainProfilingOperation Operation);
};
