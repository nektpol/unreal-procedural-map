// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "Templates/SharedPointer.h"
#include "Profiling/PWGTerrainProfilingTypes.h"

#include <atomic>

class PROCEDURALWORLDGENERATION_API FPWGTerrainProfiler
{
public:
	explicit FPWGTerrainProfiler(int32 InHistoryCapacity = 16384);

	FPWGTerrainProfiler(const FPWGTerrainProfiler&) = delete;
	FPWGTerrainProfiler& operator=(const FPWGTerrainProfiler&) = delete;

	void StartRecording();

	void StopRecording();

	void Reset();

	bool IsEnabled() const;

	uint64 GetRecordingToken() const;

	void RecordSample(uint64 RecordingToken, FTerrainProfilingSample Sample);

	void BuildSnapshot(FTerrainProfilingSnapshot& OutSnapshot) const;

	void CopyRecentSamples(TArray<FTerrainProfilingSample>& OutSamples, int32 MaxSamples = INDEX_NONE) const;

	int32 GetHistoryCapacity() const;
	
	uint64 GetAllocatedBytes() const;

private:
	mutable FCriticalSection DataLock;

	// Odd values represent enabled recording.
	// Even values represent disabled recording.
	std::atomic<uint64> RecordingState{0};

	TArray<FTerrainProfilingStatistics> OperationStatistics;

	TArray<FTerrainProfilingSample> SampleHistory;

	const int32 HistoryCapacity;

	int32 HistoryWriteIndex = 0;

	uint64 TotalSamples = 0;

	double RecordingStartTime = 0.0;

	double RecordingEndTime = 0.0;

	void ResetData_NoLock();
};

using FTerrainProfilerPtr = TSharedPtr<FPWGTerrainProfiler, ESPMode::ThreadSafe>;

using FTerrainProfilerWeakPtr = TWeakPtr<FPWGTerrainProfiler, ESPMode::ThreadSafe>;