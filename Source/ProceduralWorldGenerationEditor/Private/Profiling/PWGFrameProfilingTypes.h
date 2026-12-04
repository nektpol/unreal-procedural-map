// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"

struct FPWGFrameSample
{
	uint64 Sequence = 0;

	uint64 FrameNumber = 0;

	double StartTimeSeconds = 0.0;

	double EndTimeSeconds = 0.0;

	double DurationMs = 0.0;

	bool bIsHitch = false;
};

struct FPWGHitchSample
{
	FPWGFrameSample Frame;

	double ThresholdMs = 0.0;
};

struct FPWGFrameProfilingSnapshot
{
	bool bRecording = false;

	bool bPaused = false;

	uint64 TotalFrames = 0;

	uint64 TotalHitches = 0;

	int32 StoredFrames = 0;

	int32 StoredHitches = 0;

	double TotalFrameTimeMs = 0.0;

	double LastFrameTimeMs = 0.0;

	double AverageFrameTimeMs = 0.0;

	double MinFrameTimeMs = 0.0;

	double MaxFrameTimeMs = 0.0;

	double AverageFPS = 0.0;

	double RecentAverageFPS = 0.0;

	double RecentAverageFrameTimeMs = 0.0;

	double HitchThresholdMs = 50.0;

	double TotalHitchTimeMs = 0.0;

	double LastHitchTimeMs = 0.0;

	double MaxHitchTimeMs = 0.0;

	uint64 LastHitchFrameNumber = 0;

	double GetHitchPercentage() const
	{
		return TotalFrames > 0
			? static_cast<double>(TotalHitches) / static_cast<double>(TotalFrames) * 100.0
			: 0.0;
	}
};