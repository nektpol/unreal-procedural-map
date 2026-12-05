// Developed by Neko Creative Technologies

#include "Profiling/PWGTerrainProfiler.h"

#include "HAL/PlatformTime.h"
#include "Misc/ScopeLock.h"

FPWGTerrainProfiler::FPWGTerrainProfiler(int32 InHistoryCapacity)
	: HistoryCapacity(FMath::Clamp(InHistoryCapacity, 0, 1000000))
{
	OperationStatistics.SetNum(
		static_cast<int32>(ETerrainProfilingOperation::Count));

	SampleHistory.Reserve(HistoryCapacity);
}

void FPWGTerrainProfiler::StartRecording()
{
	FScopeLock Lock(&DataLock);

	const uint64 CurrentState = RecordingState.load(std::memory_order_relaxed);

	if ((CurrentState & 1ull) != 0)
	{
		return;
	}

	ResetData_NoLock();

	RecordingStartTime = FPlatformTime::Seconds();

	RecordingState.store(CurrentState + 1ull, std::memory_order_release);
}

void FPWGTerrainProfiler::StopRecording()
{
	FScopeLock Lock(&DataLock);

	const uint64 CurrentState = RecordingState.load(std::memory_order_relaxed);

	if ((CurrentState & 1ull) == 0)
	{
		return;
	}

	RecordingEndTime = FPlatformTime::Seconds();

	RecordingState.store(CurrentState + 1ull, std::memory_order_release);
}

void FPWGTerrainProfiler::Reset()
{
	FScopeLock Lock(&DataLock);

	const uint64 CurrentState = RecordingState.load(std::memory_order_relaxed);

	const bool bWasEnabled = (CurrentState & 1ull) != 0;

	ResetData_NoLock();

	if (bWasEnabled)
	{
		RecordingStartTime = FPlatformTime::Seconds();
	}

	RecordingState.store(CurrentState + 2ull, std::memory_order_release);
}

void FPWGTerrainProfiler::ResetData_NoLock()
{
	for (FTerrainProfilingStatistics& Statistics : OperationStatistics)
	{
		Statistics.Reset();
	}

	SampleHistory.Reset();

	HistoryWriteIndex = 0;

	TotalSamples = 0;

	RecordingStartTime = 0.0;

	RecordingEndTime = 0.0;
}

bool FPWGTerrainProfiler::IsEnabled() const
{
	return (RecordingState.load(std::memory_order_acquire) & 1ull) != 0;
}

uint64 FPWGTerrainProfiler::GetRecordingToken() const
{
	const uint64 State = RecordingState.load(std::memory_order_acquire);

	return (State & 1ull) != 0
		? State
		: 0ull;
}

int32 FPWGTerrainProfiler::GetHistoryCapacity() const
{
	return HistoryCapacity;
}

uint64 FPWGTerrainProfiler::GetAllocatedBytes() const
{
	FScopeLock Lock(&DataLock);

	return static_cast<uint64>(OperationStatistics.GetAllocatedSize())
		+ static_cast<uint64>(SampleHistory.GetAllocatedSize());
}

void FPWGTerrainProfiler::RecordSample(uint64 RecordingToken, FTerrainProfilingSample Sample)
{
	if (RecordingToken == 0 || GetRecordingToken() != RecordingToken)
	{
		return;
	}

	if (!FMath::IsFinite(Sample.DurationMs) || Sample.DurationMs < 0.0)
	{
		return;
	}

	if (!FMath::IsFinite(Sample.StartTimeSeconds))
	{
		return;
	}

	const int32 OperationIndex = static_cast<int32>(Sample.Operation);

	if (OperationIndex < 0 || OperationIndex >= static_cast<int32>(ETerrainProfilingOperation::Count))
	{
		return;
	}

	FScopeLock Lock(&DataLock);

	if (GetRecordingToken() != RecordingToken)
	{
		return;
	}

	if (Sample.StartTimeSeconds < RecordingStartTime)
	{
		return;
	}

	OperationStatistics[OperationIndex].AddSample(Sample.DurationMs);

	Sample.Sequence = ++TotalSamples;

	if (HistoryCapacity == 0)
	{
		return;
	}

	if (SampleHistory.Num() < HistoryCapacity)
	{
		SampleHistory.Add(MoveTemp(Sample));

		HistoryWriteIndex = SampleHistory.Num() % HistoryCapacity;

		return;
	}

	SampleHistory[HistoryWriteIndex] = MoveTemp(Sample);

	HistoryWriteIndex = (HistoryWriteIndex + 1) % HistoryCapacity;
}

void FPWGTerrainProfiler::BuildSnapshot(FTerrainProfilingSnapshot& OutSnapshot) const
{
	FScopeLock Lock(&DataLock);

	const uint64 CurrentState = RecordingState.load(std::memory_order_relaxed);

	OutSnapshot.bEnabled = (CurrentState & 1ull) != 0;

	OutSnapshot.RecordingToken = CurrentState;

	OutSnapshot.StartTimeSeconds = RecordingStartTime;

	const double EndTime = OutSnapshot.bEnabled
		? FPlatformTime::Seconds()
		: RecordingEndTime;

	OutSnapshot.DurationSeconds = RecordingStartTime > 0.0
		? FMath::Max(0.0, EndTime - RecordingStartTime)
		: 0.0;

	OutSnapshot.TotalSamples = TotalSamples;

	OutSnapshot.StoredSamples = SampleHistory.Num();

	OutSnapshot.OverwrittenSamples = HistoryCapacity > 0
		? TotalSamples - static_cast<uint64>(SampleHistory.Num())
		: 0ull;

	OutSnapshot.OperationStatistics = OperationStatistics;
}

void FPWGTerrainProfiler::CopyRecentSamples(TArray<FTerrainProfilingSample>& OutSamples, int32 MaxSamples) const
{
	FScopeLock Lock(&DataLock);

	OutSamples.Reset();

	const int32 StoredCount = SampleHistory.Num();

	if (StoredCount == 0)
	{
		return;
	}

	const int32 CopyCount = MaxSamples == INDEX_NONE
		? StoredCount
		: FMath::Clamp(MaxSamples, 0, StoredCount);

	if (CopyCount == 0)
	{
		return;
	}

	OutSamples.Reserve(CopyCount);

	const int32 OldestIndex = StoredCount == HistoryCapacity
		? HistoryWriteIndex
		: 0;

	const int32 StartOffset = StoredCount - CopyCount;

	for (int32 Index = 0; Index < CopyCount; ++Index)
	{
		const int32 HistoryIndex = (OldestIndex + StartOffset + Index) % StoredCount;

		OutSamples.Add(SampleHistory[HistoryIndex]);
	}
}