// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Profiling/PWGFrameProfilingTypes.h"

class FPWGFrameProfiler
{
public:
	explicit FPWGFrameProfiler(int32 InFrameHistoryCapacity = 16384, int32 InHitchHistoryCapacity = 1024);

	~FPWGFrameProfiler();

	FPWGFrameProfiler(const FPWGFrameProfiler&) = delete;
	FPWGFrameProfiler& operator=(const FPWGFrameProfiler&) = delete;

	void Initialize();

	void Shutdown();

	void StartRecording();

	void StopRecording();

	void PauseRecording();

	void ResumeRecording();

	void Reset();

	bool IsRecording() const;

	bool IsPaused() const;

	void SetHitchThreshold(double InThresholdMs);

	double GetHitchThreshold() const;

	void BuildSnapshot(FPWGFrameProfilingSnapshot& OutSnapshot) const;

	void CopyRecentFrames(TArray<FPWGFrameSample>& OutFrames, int32 MaxSamples = INDEX_NONE) const;

	void CopyRecentHitches(TArray<FPWGHitchSample>& OutHitches, int32 MaxSamples = INDEX_NONE) const;

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnHitchRecorded, const FPWGHitchSample&);
	FOnHitchRecorded OnHitchRecorded;

private:
	bool bInitialized = false;

	bool bRecording = false;

	bool bPaused = false;

	bool bHasPreviousFrame = false;

	double PreviousFrameTime = 0.0;

	uint64 PreviousFrameNumber = 0;

	double HitchThresholdMs = 50.0;

	uint64 TotalFrames = 0;

	uint64 TotalHitches = 0;

	double TotalFrameTimeMs = 0.0;

	double LastFrameTimeMs = 0.0;

	double MinFrameTimeMs = 0.0;

	double MaxFrameTimeMs = 0.0;

	double TotalHitchTimeMs = 0.0;

	double LastHitchTimeMs = 0.0;

	double MaxHitchTimeMs = 0.0;

	uint64 LastHitchFrameNumber = 0;

	static constexpr int32 RecentFrameWindow = 120;

	TArray<double> RecentFrameTimes;

	double RecentFrameTimeSum = 0.0;

	int32 RecentFrameWriteIndex = 0;

	const int32 FrameHistoryCapacity;

	const int32 HitchHistoryCapacity;

	TArray<FPWGFrameSample> FrameHistory;

	TArray<FPWGHitchSample> HitchHistory;

	int32 FrameHistoryWriteIndex = 0;

	int32 HitchHistoryWriteIndex = 0;

	FDelegateHandle BeginFrameHandle;

	void HandleBeginFrame();

	void RecordFrame(FPWGFrameSample Sample);

	void RecordHitch(const FPWGFrameSample& Sample);

	void UpdateRecentFrameTimes(double DurationMs);

	void ResetFrameAnchor();

	void ResetStatistics();

	template<typename SampleType>
	static void AddHistorySample(TArray<SampleType>& History, int32 Capacity, int32& WriteIndex, SampleType Sample);

	template<typename SampleType>
	static void CopyHistorySamples(const TArray<SampleType>& History, int32 Capacity, int32 WriteIndex, TArray<SampleType>& OutSamples, int32 MaxSamples);
};