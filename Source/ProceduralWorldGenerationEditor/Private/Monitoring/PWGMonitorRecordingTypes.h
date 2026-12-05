// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "Debug/PWGTerrainDebugSnapshot.h"
#include "Profiling/PWGTerrainProfilingTypes.h"
#include "Profiling/Requests/PWGTerrainRequestTypes.h"
#include "Profiling/Memory/PWGTerrainMemoryTypes.h"
#include "Profiling/PWGFrameProfilingTypes.h"
#include "Profiling/PWGHitchCorrelation.h"

enum class EPWGMonitorRecordingMode : uint8
{
	None, AutomaticPIE, ManualEditor, ManualPIE
};

enum class EPWGMonitorRecordingEndReason : uint8
{
	None, ManualStop, PIEStarted, PIEEnded, ManagerDestroyed, WorldDestroyed, ModuleShutdown
};

struct FPWGMonitorRecordingInfo
{
	FGuid RecordingID;
	EPWGMonitorRecordingMode Mode = EPWGMonitorRecordingMode::None;
	EPWGMonitorRecordingEndReason EndReason = EPWGMonitorRecordingEndReason::None;
	FString WorldName;
	FString ManagerName;
	FString ManagerPath;
	FDateTime StartDateTime;
	FDateTime EndDateTime;
	double StartTimeSeconds = 0.0;
	double EndTimeSeconds = 0.0;
	bool bCompleted = false;
	bool bAdoptedExistingTerrainRecording = false;
	bool IsValid() const { return RecordingID.IsValid(); }
	double GetDurationSeconds() const { return bCompleted ? FMath::Max(0.0, EndTimeSeconds - StartTimeSeconds) : 0.0; }
	void Reset() { *this = FPWGMonitorRecordingInfo(); }
};

struct FPWGMonitorCompletedRecording
{
	FPWGMonitorRecordingInfo RecordingInfo;
	FTerrainDebugSnapshot TerrainSnapshot;
	FTerrainProfilingSnapshot ProfilingSnapshot;
	FTerrainMemorySnapshot MemorySnapshot;
	FTerrainRequestSnapshot RequestSnapshot;
	TArray<FTerrainRequestRecord> RecentRequestRecords;
	FPWGFrameProfilingSnapshot FrameSnapshot;
	FPWGHitchCorrelationHistory HitchCorrelation;
	uint64 PeakMeasuredMemoryBytes = 0;
	uint64 PeakEstimatedTextureBytes = 0;
	bool bHasTerrainSnapshot = false;
	bool bHasProfilingSnapshot = false;
	bool bHasMemorySnapshot = false;
	bool bHasRequestSnapshot = false;
	bool IsValid() const { return RecordingInfo.IsValid() && RecordingInfo.bCompleted; }
	void Reset() { *this = FPWGMonitorCompletedRecording(); }
};
