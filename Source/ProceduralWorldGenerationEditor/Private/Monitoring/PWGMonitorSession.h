// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Profiling/PWGFrameProfiler.h"
#include "Debug/PWGTerrainDebugSnapshot.h"
#include "Profiling/PWGTerrainProfilingTypes.h"
#include "Profiling/Memory/PWGTerrainMemoryTypes.h"
#include "Monitoring/PWGMonitorRecordingTypes.h"
#include "Profiling/PWGTerrainProfiler.h"
#include "Profiling/Requests/PWGTerrainRequestTracker.h"
#include "Recording/PWGSessionRecorder.h"
#include "Profiling/PWGTimelineHistory.h"

class APWGTerrainManager;
class UWorld;

enum class EPWGMonitorSessionState : uint8
{
	Inactive,
	Running,
	Paused
};

struct FPWGMonitorWorldEntry
{
	TWeakObjectPtr<UWorld> World;

	FString DisplayName;
};

struct FPWGMonitorManagerEntry
{
	TWeakObjectPtr<APWGTerrainManager> Manager;

	FString DisplayName;
};

class FPWGMonitorSession
{
public:
	void Initialize();
	void Shutdown();
	bool StartManualRecording();
	void StopRecording();
	bool CanStartRecording() const;
	bool IsAutomaticPIEEnabled() const { return bAutomaticPIE; }
	void SetAutomaticPIEEnabled(bool bEnabled);
	FString GetExportDirectory() const;
	FString GetExportStatusText() const;
	const FPWGMonitorRecordingInfo& GetRecordingInfo() const { return RecordingInfo; }
	const FPWGMonitorCompletedRecording& GetCompletedRecording() const { return CompletedRecording; }

	
	const FPWGFrameProfilingSnapshot& GetFrameSnapshot() const;
	const FPWGFrameProfiler& GetFrameProfiler() const;
	const FPWGHitchCorrelationHistory& GetHitchCorrelation() const;
	void SetHitchThreshold(double ThresholdMs);
	const FPWGTimelineHistory& GetTimelineHistory() const { return TimelineHistory; }
	void CopyTimelineRequests(FTerrainRequestSnapshot& OutSnapshot, TArray<FTerrainRequestRecord>& OutRecords) const;

	EPWGMonitorSessionState GetSessionState() const;

	bool IsSessionActive() const;
	bool HasValidSnapshot() const;

	double GetSessionDuration() const;

	const TArray<TSharedPtr<FPWGMonitorWorldEntry>>& GetAvailableWorlds() const;

	const TArray<TSharedPtr<FPWGMonitorManagerEntry>>& GetAvailableManagers() const;

	TSharedPtr<FPWGMonitorWorldEntry> GetSelectedWorld() const;

	TSharedPtr<FPWGMonitorManagerEntry> GetSelectedManager() const;

	void SelectWorld(TSharedPtr<FPWGMonitorWorldEntry> WorldEntry);

	void SelectManager(TSharedPtr<FPWGMonitorManagerEntry> ManagerEntry);

	const FTerrainDebugSnapshot& GetSnapshot() const;

	DECLARE_MULTICAST_DELEGATE(FOnSessionUpdated);
	FOnSessionUpdated OnSessionUpdated;

	DECLARE_MULTICAST_DELEGATE(FOnSelectionOptionsChanged);
	FOnSelectionOptionsChanged OnSelectionOptionsChanged;
	
	bool HasValidRequestSnapshot() const;
	const FTerrainRequestSnapshot& GetRequestSnapshot() const;

	bool HasValidProfilingSnapshot() const;

	const FTerrainProfilingSnapshot& GetProfilingSnapshot() const;
	
	bool HasValidMemorySnapshot() const;

	const FTerrainMemorySnapshot& GetMemorySnapshot() const;

	uint64 GetPeakMeasuredMemoryBytes() const;

	uint64 GetPeakEstimatedTextureBytes() const;

private:
	EPWGMonitorSessionState SessionState = EPWGMonitorSessionState::Inactive;
	FPWGFrameProfiler FrameProfiler;
	FPWGTimelineHistory TimelineHistory;
	FPWGFrameProfilingSnapshot FrameSnapshot;

	TArray<TSharedPtr<FPWGMonitorWorldEntry>> AvailableWorlds;
	TArray<TSharedPtr<FPWGMonitorManagerEntry>> AvailableManagers;

	TSharedPtr<FPWGMonitorWorldEntry> SelectedWorld;
	TSharedPtr<FPWGMonitorManagerEntry> SelectedManager;

	FTerrainDebugSnapshot Snapshot;

	bool bHasValidSnapshot = false;
	bool bInitialized = false;

	double SessionStartTime = 0.0;
	double FinalSessionDuration = 0.0;

	double LastDiscoveryTime = 0.0;
	bool bAutomaticPIE = true;
	bool bPendingAutomaticPIE = false;
	bool bPIEEnding = false;
	FPWGMonitorRecordingInfo RecordingInfo;
	FPWGMonitorCompletedRecording CompletedRecording;
	FTerrainProfilerPtr RecordingProfiler;
	TArray<TUniquePtr<FPWGSessionRecorder>> ExportRecorders;
	FPWGSessionRecorder* ActiveExportRecorder = nullptr;
	FString LastReportedExportStatus;
	double ExportTimingStartSeconds = 0.0;
	double LastTerrainSnapshotTime = 0.0;
	void CaptureExport(bool bFinal = false, bool bFreshTerrain = true);
	void PruneExportRecorders();
	uint64 CorrelationRecordingToken = 0;
	FDelegateHandle HitchRecordedHandle;
	FPWGHitchCorrelationHistory HitchCorrelation;
	void HandleHitchRecorded(const FPWGHitchSample& Hitch);
	FTerrainRequestTrackerPtr RecordingRequestTracker;
	FTerrainRequestSnapshot RequestSnapshot;
	bool bHasValidRequestSnapshot = false;
	FDelegateHandle PreBeginPIEHandle;
	FDelegateHandle WorldCleanupHandle;

	static constexpr float SnapshotInterval = 0.2f;
	static constexpr float DiscoveryInterval = 1.f;

	FDelegateHandle PostPIEStartedHandle;
	FDelegateHandle PrePIEEndedHandle;
	FDelegateHandle PausePIEHandle;
	FDelegateHandle ResumePIEHandle;

	FTSTicker::FDelegateHandle TickerHandle;

	void HandlePIEStarted(bool bIsSimulating);
	void HandlePIEEnded(bool bIsSimulating);
	void HandlePIEPaused(bool bIsSimulating);
	void HandlePIEResumed(bool bIsSimulating);

	bool StartSession(EPWGMonitorRecordingMode Mode);
	void StopSession(EPWGMonitorRecordingEndReason Reason);
	void HandlePreBeginPIE(bool bIsSimulating);
	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void TryStartAutomaticPIE();
	bool IsPIERecording() const;
	bool IsSelectedManagerValid() const;
	void RefreshSelectionOptions();

	bool RefreshAvailableWorlds();
	bool RefreshAvailableManagers();

	void RefreshSnapshot();
	void InvalidateSnapshot();

	bool Tick(float DeltaTime);
	
	FTerrainProfilingSnapshot ProfilingSnapshot;

	bool bHasValidProfilingSnapshot = false;
	
	FTerrainMemorySnapshot MemorySnapshot;

	bool bHasValidMemorySnapshot = false;

	uint64 PeakMeasuredMemoryBytes = 0;

	uint64 PeakEstimatedTextureBytes = 0;

	double LastMemorySnapshotTime = 0.0;

	static constexpr double MemorySnapshotInterval = 1.0;

	void RefreshMemorySnapshot(bool bForce = false);

	void InvalidateMemorySnapshot();
};
