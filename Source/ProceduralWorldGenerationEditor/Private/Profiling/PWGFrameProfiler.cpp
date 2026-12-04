// Developed by Neko Creative Technologies

#include "Profiling/PWGFrameProfiler.h"

#include "CoreGlobals.h"
#include "HAL/PlatformTime.h"
#include "Misc/CoreDelegates.h"

FPWGFrameProfiler::FPWGFrameProfiler(int32 InFrameHistoryCapacity, int32 InHitchHistoryCapacity)
	: FrameHistoryCapacity(FMath::Clamp(InFrameHistoryCapacity, 0, 1000000))
	, HitchHistoryCapacity(FMath::Clamp(InHitchHistoryCapacity, 0, 100000))
{
	FrameHistory.Reserve(FrameHistoryCapacity);

	HitchHistory.Reserve(HitchHistoryCapacity);

	RecentFrameTimes.Reserve(RecentFrameWindow);
}

FPWGFrameProfiler::~FPWGFrameProfiler()
{
	Shutdown();
}

void FPWGFrameProfiler::Initialize()
{
	check(IsInGameThread());

	if (bInitialized)
	{
		return;
	}

	BeginFrameHandle = FCoreDelegates::OnBeginFrame.AddRaw(this, &FPWGFrameProfiler::HandleBeginFrame);

	bInitialized = true;
}

void FPWGFrameProfiler::Shutdown()
{
	check(IsInGameThread());

	if (!bInitialized)
	{
		return;
	}

	StopRecording();

	FCoreDelegates::OnBeginFrame.Remove(BeginFrameHandle);

	BeginFrameHandle.Reset();

	bInitialized = false;
}

void FPWGFrameProfiler::StartRecording()
{
	check(IsInGameThread());

	if (bRecording)
	{
		return;
	}

	ResetStatistics();

	bRecording = true;
	bPaused = false;

	ResetFrameAnchor();
}

void FPWGFrameProfiler::StopRecording()
{
	check(IsInGameThread());

	bRecording = false;
	bPaused = false;

	ResetFrameAnchor();
}

void FPWGFrameProfiler::PauseRecording()
{
	check(IsInGameThread());

	if (!bRecording || bPaused)
	{
		return;
	}

	bPaused = true;

	ResetFrameAnchor();
}

void FPWGFrameProfiler::ResumeRecording()
{
	check(IsInGameThread());

	if (!bRecording || !bPaused)
	{
		return;
	}

	bPaused = false;

	ResetFrameAnchor();
}

void FPWGFrameProfiler::Reset()
{
	check(IsInGameThread());

	ResetStatistics();

	ResetFrameAnchor();
}

void FPWGFrameProfiler::ResetFrameAnchor()
{
	bHasPreviousFrame = false;

	PreviousFrameTime = 0.0;

	PreviousFrameNumber = 0;
}

void FPWGFrameProfiler::ResetStatistics()
{
	TotalFrames = 0;
	TotalHitches = 0;

	TotalFrameTimeMs = 0.0;

	LastFrameTimeMs = 0.0;
	MinFrameTimeMs = 0.0;
	MaxFrameTimeMs = 0.0;

	TotalHitchTimeMs = 0.0;
	LastHitchTimeMs = 0.0;
	MaxHitchTimeMs = 0.0;

	LastHitchFrameNumber = 0;

	FrameHistory.Reset();
	HitchHistory.Reset();

	FrameHistoryWriteIndex = 0;
	HitchHistoryWriteIndex = 0;

	RecentFrameTimes.Reset();

	RecentFrameTimeSum = 0.0;

	RecentFrameWriteIndex = 0;
}

void FPWGFrameProfiler::HandleBeginFrame()
{
	check(IsInGameThread());

	if (!bRecording || bPaused)
	{
		return;
	}

	const double CurrentTime = FPlatformTime::Seconds();

	const uint64 CurrentFrameNumber = GFrameCounter;

	if (!bHasPreviousFrame)
	{
		PreviousFrameTime = CurrentTime;

		PreviousFrameNumber = CurrentFrameNumber;

		bHasPreviousFrame = true;

		return;
	}

	if (CurrentFrameNumber == PreviousFrameNumber)
	{
		return;
	}

	FPWGFrameSample Sample;

	Sample.FrameNumber = PreviousFrameNumber;

	Sample.StartTimeSeconds = PreviousFrameTime;

	Sample.EndTimeSeconds = CurrentTime;

	Sample.DurationMs = (CurrentTime - PreviousFrameTime) * 1000.0;

	PreviousFrameTime = CurrentTime;

	PreviousFrameNumber = CurrentFrameNumber;

	if (!FMath::IsFinite(Sample.DurationMs) || Sample.DurationMs <= 0.0)
	{
		return;
	}

	Sample.bIsHitch = Sample.DurationMs >= HitchThresholdMs;

	RecordFrame(MoveTemp(Sample));
}

void FPWGFrameProfiler::RecordFrame(FPWGFrameSample Sample)
{
	Sample.Sequence = ++TotalFrames;

	const double DurationMs = Sample.DurationMs;

	if (TotalFrames == 1)
	{
		MinFrameTimeMs = DurationMs;

		MaxFrameTimeMs = DurationMs;
	}
	else
	{
		MinFrameTimeMs = FMath::Min(MinFrameTimeMs, DurationMs);

		MaxFrameTimeMs = FMath::Max(MaxFrameTimeMs, DurationMs);
	}

	TotalFrameTimeMs += DurationMs;

	LastFrameTimeMs = DurationMs;

	UpdateRecentFrameTimes(DurationMs);

	if (Sample.bIsHitch)
	{
		RecordHitch(Sample);
	}

	AddHistorySample(
		FrameHistory,
		FrameHistoryCapacity,
		FrameHistoryWriteIndex,
		MoveTemp(Sample));
}

void FPWGFrameProfiler::UpdateRecentFrameTimes(double DurationMs)
{
	if (RecentFrameTimes.Num() < RecentFrameWindow)
	{
		RecentFrameTimes.Add(DurationMs);

		RecentFrameTimeSum += DurationMs;

		RecentFrameWriteIndex = RecentFrameTimes.Num() % RecentFrameWindow;

		return;
	}

	RecentFrameTimeSum -= RecentFrameTimes[RecentFrameWriteIndex];

	RecentFrameTimes[RecentFrameWriteIndex] = DurationMs;

	RecentFrameTimeSum += DurationMs;

	RecentFrameWriteIndex = (RecentFrameWriteIndex + 1) % RecentFrameWindow;
}

void FPWGFrameProfiler::RecordHitch(const FPWGFrameSample& Sample)
{
	++TotalHitches;

	TotalHitchTimeMs += Sample.DurationMs;

	LastHitchTimeMs = Sample.DurationMs;

	MaxHitchTimeMs = FMath::Max(MaxHitchTimeMs, Sample.DurationMs);

	LastHitchFrameNumber = Sample.FrameNumber;

	FPWGHitchSample Hitch;

	Hitch.Frame = Sample;

	Hitch.ThresholdMs = HitchThresholdMs;

	AddHistorySample(
		HitchHistory,
		HitchHistoryCapacity,
		HitchHistoryWriteIndex,
		Hitch);

	// Immediately correlate before later frames can overwrite terrain history.
	OnHitchRecorded.Broadcast(Hitch);
}

bool FPWGFrameProfiler::IsRecording() const
{
	return bRecording;
}

bool FPWGFrameProfiler::IsPaused() const
{
	return bPaused;
}

void FPWGFrameProfiler::SetHitchThreshold(double InThresholdMs)
{
	check(IsInGameThread());

	if (!FMath::IsFinite(InThresholdMs))
	{
		return;
	}

	HitchThresholdMs = FMath::Max(1.0, InThresholdMs);
}

double FPWGFrameProfiler::GetHitchThreshold() const
{
	return HitchThresholdMs;
}

template<typename SampleType>
void FPWGFrameProfiler::AddHistorySample(TArray<SampleType>& History, int32 Capacity, int32& WriteIndex, SampleType Sample)
{
	if (Capacity <= 0)
	{
		return;
	}

	if (History.Num() < Capacity)
	{
		History.Add(MoveTemp(Sample));

		WriteIndex = History.Num() % Capacity;

		return;
	}

	History[WriteIndex] = MoveTemp(Sample);

	WriteIndex = (WriteIndex + 1) % Capacity;
}

template<typename SampleType>
void FPWGFrameProfiler::CopyHistorySamples(const TArray<SampleType>& History, int32 Capacity, int32 WriteIndex, TArray<SampleType>& OutSamples, int32 MaxSamples)
{
	OutSamples.Reset();

	const int32 StoredCount = History.Num();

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

	const int32 OldestIndex = StoredCount == Capacity
		? WriteIndex
		: 0;

	const int32 StartOffset = StoredCount - CopyCount;

	for (int32 Index = 0; Index < CopyCount; ++Index)
	{
		const int32 HistoryIndex = (OldestIndex + StartOffset + Index) % StoredCount;

		OutSamples.Add(History[HistoryIndex]);
	}
}

void FPWGFrameProfiler::CopyRecentFrames(TArray<FPWGFrameSample>& OutFrames, int32 MaxSamples) const
{
	check(IsInGameThread());

	CopyHistorySamples(
		FrameHistory,
		FrameHistoryCapacity,
		FrameHistoryWriteIndex,
		OutFrames,
		MaxSamples);
}

void FPWGFrameProfiler::CopyRecentHitches(TArray<FPWGHitchSample>& OutHitches, int32 MaxSamples) const
{
	check(IsInGameThread());

	CopyHistorySamples(
		HitchHistory,
		HitchHistoryCapacity,
		HitchHistoryWriteIndex,
		OutHitches,
		MaxSamples);
}

void FPWGFrameProfiler::BuildSnapshot(FPWGFrameProfilingSnapshot& OutSnapshot) const
{
	check(IsInGameThread());

	OutSnapshot.bRecording = bRecording;
	OutSnapshot.bPaused = bPaused;

	OutSnapshot.TotalFrames = TotalFrames;
	OutSnapshot.TotalHitches = TotalHitches;

	OutSnapshot.StoredFrames = FrameHistory.Num();
	OutSnapshot.StoredHitches = HitchHistory.Num();

	OutSnapshot.TotalFrameTimeMs = TotalFrameTimeMs;

	OutSnapshot.LastFrameTimeMs = LastFrameTimeMs;
	OutSnapshot.MinFrameTimeMs = MinFrameTimeMs;
	OutSnapshot.MaxFrameTimeMs = MaxFrameTimeMs;

	OutSnapshot.AverageFrameTimeMs = TotalFrames > 0
		? TotalFrameTimeMs / static_cast<double>(TotalFrames)
		: 0.0;

	OutSnapshot.AverageFPS = TotalFrameTimeMs > 0.0
		? static_cast<double>(TotalFrames) * 1000.0 / TotalFrameTimeMs
		: 0.0;

	OutSnapshot.RecentAverageFrameTimeMs = !RecentFrameTimes.IsEmpty()
		? RecentFrameTimeSum / static_cast<double>(RecentFrameTimes.Num())
		: 0.0;

	OutSnapshot.RecentAverageFPS = RecentFrameTimeSum > 0.0
		? static_cast<double>(RecentFrameTimes.Num()) * 1000.0 / RecentFrameTimeSum
		: 0.0;

	OutSnapshot.HitchThresholdMs = HitchThresholdMs;

	OutSnapshot.TotalHitchTimeMs = TotalHitchTimeMs;
	OutSnapshot.LastHitchTimeMs = LastHitchTimeMs;
	OutSnapshot.MaxHitchTimeMs = MaxHitchTimeMs;

	OutSnapshot.LastHitchFrameNumber = LastHitchFrameNumber;
}