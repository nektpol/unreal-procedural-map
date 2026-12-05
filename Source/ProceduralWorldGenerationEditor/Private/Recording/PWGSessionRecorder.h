// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "HAL/Runnable.h"
#include "HAL/CriticalSection.h"
#include "Monitoring/PWGMonitorRecordingTypes.h"
#include "Profiling/PWGFrameProfiler.h"
#include "Profiling/PWGTerrainProfiler.h"
#include "Profiling/Requests/PWGTerrainRequestTracker.h"

class FEvent;
class FRunnableThread;

// One recorder per monitor recording. Only native strings cross the writer boundary.
class FPWGSessionRecorder : private FRunnable
{
public:
	FPWGSessionRecorder(const FPWGMonitorRecordingInfo& Info, double HitchThresholdMs);
	~FPWGSessionRecorder() override;
	FPWGSessionRecorder(const FPWGSessionRecorder&) = delete;
	FPWGSessionRecorder& operator=(const FPWGSessionRecorder&) = delete;

	void Capture(const FPWGFrameProfiler& FrameProfiler, const FPWGFrameProfilingSnapshot& Frame,
		const FTerrainProfilerPtr& Profiler, const FTerrainProfilingSnapshot& Timing,
		const FTerrainRequestTrackerPtr& RequestTracker, const FPWGHitchCorrelationHistory& HitchHistory,
		const FTerrainDebugSnapshot* Terrain, double TerrainSnapshotTime, const FTerrainMemorySnapshot* Memory,
		bool bTimingEpochValid, bool bFinal = false, const FTerrainRequestSnapshot* FinalRequests = nullptr,
		const TArray<FTerrainRequestRecord>* FinalRequestRecords = nullptr);
	void Event(const TCHAR* Name);
	void Finish(const FPWGMonitorCompletedRecording& Recording);
	void Wait();
	bool IsFinished() const;
	FString GetStatusText() const;
	const FString& GetDirectory() const { return Directory; }

private:
	struct FCursor
	{
		uint64 Last = 0;
		uint64 Missing = 0;
		uint64 Collected = 0;
		bool Accept(uint64 Sequence);
		void Finalize(uint64 Total);
	};
	struct FFileBatch
	{
		TMap<FString, FString> Files;
		bool bAppend = true;
		uint64 GetBytes() const;
	};

	FString Directory;
	double StartSeconds = 0.0;
	double ThresholdMs = 50.0;
	FCursor Frames, Operations, Requests, Hitches;
	double LastMemoryTime = -1.0;
	double LastTerrainTime = -1.0;
	bool bTimingEpochLost = false;
	uint64 CaptureCount = 0;
	double TotalCaptureCostMs = 0.0;
	double MaxCaptureCostMs = 0.0;

	mutable FCriticalSection QueueLock;
	TArray<FFileBatch> Queue;
	uint64 QueuedBytes = 0;
	uint64 DroppedBatches = 0;
	uint64 WriteFailures = 0;
	FString LastError;
	bool bSealed = false;
	bool bWriterFinished = false;
	bool bKnownCaptureGap = false;
	FEvent* WakeEvent = nullptr;
	FRunnableThread* WriterThread = nullptr;
	static constexpr uint64 MaxQueuedBytes = 32ull * 1024ull * 1024ull;
	static constexpr int32 MaxQueuedBatches = 128;

	void Enqueue(FFileBatch Batch, bool bForce = false);
	uint32 Run() override;
	void RecordWriteFailure(const FString& Error);
	FString BuildInfoJson(const FPWGMonitorRecordingInfo& Info) const;
	FString BuildSummaryJson(const FPWGMonitorCompletedRecording& Recording) const;
};
