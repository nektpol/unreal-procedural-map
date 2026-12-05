// Developed by Neko Creative Technologies

#include "Monitoring/PWGMonitorSession.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ProfilingDebugging/MiscTrace.h"
#include "ProfilingDebugging/CountersTrace.h"

#include "Terrain/Actors/PWGTerrainManager.h"

#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformTLS.h"

TRACE_DECLARE_INT_COUNTER(PWGRecordingActive, TEXT("PWG/Recording/Active"));
TRACE_DECLARE_INT_COUNTER(PWGRecordingPaused, TEXT("PWG/Recording/Paused"));
TRACE_DECLARE_INT_COUNTER(PWGAssignedChunks, TEXT("PWG/Streaming/AssignedChunks"));
TRACE_DECLARE_INT_COUNTER(PWGPooledChunks, TEXT("PWG/Streaming/PooledChunks"));
TRACE_DECLARE_INT_COUNTER(PWGVisibleChunks, TEXT("PWG/Streaming/VisibleChunks"));
TRACE_DECLARE_INT_COUNTER(PWGNoiseReady, TEXT("PWG/Streaming/NoiseReady"));
TRACE_DECLARE_INT_COUNTER(PWGVisualReady, TEXT("PWG/Streaming/VisualReady"));
TRACE_DECLARE_INT_COUNTER(PWGCollisionReady, TEXT("PWG/Streaming/CollisionReady"));
TRACE_DECLARE_INT_COUNTER(PWGPendingNoise, TEXT("PWG/Scheduler/SampledPendingNoise"));
TRACE_DECLARE_INT_COUNTER(PWGPendingMesh, TEXT("PWG/Scheduler/SampledPendingMesh"));
TRACE_DECLARE_INT_COUNTER(PWGPendingCollision, TEXT("PWG/Scheduler/SampledPendingCollision"));
TRACE_DECLARE_INT_COUNTER(PWGOutstandingNoise, TEXT("PWG/Scheduler/SampledOutstandingNoise"));
TRACE_DECLARE_INT_COUNTER(PWGOutstandingMesh, TEXT("PWG/Scheduler/SampledOutstandingMesh"));
TRACE_DECLARE_INT_COUNTER(PWGOutstandingCollision, TEXT("PWG/Scheduler/SampledOutstandingCollision"));
TRACE_DECLARE_INT_COUNTER(PWGCompletedResults, TEXT("PWG/Scheduler/SampledCompletedResults"));
TRACE_DECLARE_INT_COUNTER(PWGMeasuredBytes, TEXT("PWG/Memory/SampledMeasuredBytes"));
TRACE_DECLARE_INT_COUNTER(PWGResidentBytes, TEXT("PWG/Memory/SampledResidentBytes"));
TRACE_DECLARE_INT_COUNTER(PWGAsyncBytes, TEXT("PWG/Memory/SampledAsyncBytes"));
TRACE_DECLARE_INT_COUNTER(PWGTextureBytes, TEXT("PWG/Memory/SampledTextureEstimateBytes"));
TRACE_DECLARE_FLOAT_COUNTER(PWGRecentFrameMs, TEXT("PWG/Frames/RecentAverageMs"));

void FPWGMonitorSession::Initialize()
{
	if (bInitialized)
	{
		return;
	}

	bInitialized = true;

	FrameProfiler.Initialize();
	HitchRecordedHandle = FrameProfiler.OnHitchRecorded.AddRaw(this, &FPWGMonitorSession::HandleHitchRecorded);
	PreBeginPIEHandle = FEditorDelegates::PreBeginPIE.AddRaw(this, &FPWGMonitorSession::HandlePreBeginPIE);
	WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddRaw(this, &FPWGMonitorSession::HandleWorldCleanup);

	PostPIEStartedHandle = FEditorDelegates::PostPIEStarted.AddRaw(this, &FPWGMonitorSession::HandlePIEStarted);
	PrePIEEndedHandle = FEditorDelegates::PrePIEEnded.AddRaw(this, &FPWGMonitorSession::HandlePIEEnded);
	PausePIEHandle = FEditorDelegates::PausePIE.AddRaw(this, &FPWGMonitorSession::HandlePIEPaused);
	ResumePIEHandle = FEditorDelegates::ResumePIE.AddRaw(this, &FPWGMonitorSession::HandlePIEResumed);

	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateRaw(this, &FPWGMonitorSession::Tick),
		SnapshotInterval);

	if (GEngine)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::PIE && IsValid(Context.World()))
			{
				HandlePIEStarted(false);
				break;
			}
		}
	}
	RefreshSelectionOptions();
}

void FPWGMonitorSession::Shutdown()
{
	if (!bInitialized)
	{
		return;
	}

	bInitialized = false;

	FTSTicker::RemoveTicker(TickerHandle);
	TickerHandle.Reset();

	FEditorDelegates::PostPIEStarted.Remove(PostPIEStartedHandle);
	FEditorDelegates::PrePIEEnded.Remove(PrePIEEndedHandle);
	FEditorDelegates::PausePIE.Remove(PausePIEHandle);
	FEditorDelegates::ResumePIE.Remove(ResumePIEHandle);

	FEditorDelegates::PreBeginPIE.Remove(PreBeginPIEHandle);
	FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
	StopSession(EPWGMonitorRecordingEndReason::ModuleShutdown);

	// Writer code lives in this module: drain all threads before module unload.
	for (const auto& Recorder : ExportRecorders)
	{
		Recorder->Wait();
	}
	ActiveExportRecorder = nullptr;
	ExportRecorders.Reset();

	FrameProfiler.OnHitchRecorded.Remove(HitchRecordedHandle);
	HitchRecordedHandle.Reset();
	FrameProfiler.Shutdown();

	OnSessionUpdated.Clear();
	OnSelectionOptionsChanged.Clear();
}

void FPWGMonitorSession::HandlePIEStarted(bool bIsSimulating)
{
	TRACE_BOOKMARK(TEXT("PWG PIE.Started simulating=%d"), static_cast<int32>(bIsSimulating));
	if (IsSessionActive())
	{
		StopSession(EPWGMonitorRecordingEndReason::PIEStarted);
	}
	bPIEEnding = false;
	bPendingAutomaticPIE = bAutomaticPIE;
	TryStartAutomaticPIE();
}

void FPWGMonitorSession::HandlePIEEnded(bool bIsSimulating)
{
	TRACE_BOOKMARK(TEXT("PWG PIE.PreEnd simulating=%d"), static_cast<int32>(bIsSimulating));
	bPendingAutomaticPIE = false;
	bPIEEnding = true;
	if (IsPIERecording())
	{
		StopSession(EPWGMonitorRecordingEndReason::PIEEnded);
	}
	RefreshSelectionOptions();
}

void FPWGMonitorSession::HandlePIEPaused(bool bIsSimulating)
{
	if (!IsPIERecording())
	{
		return;
	}

	SessionState = EPWGMonitorSessionState::Paused;
	if (ActiveExportRecorder) ActiveExportRecorder->Event(TEXT("PIEPaused"));
	TRACE_BOOKMARK(TEXT("PWG PIEPaused id=%s relative_s=%.9f"), *RecordingInfo.RecordingID.ToString(), FPlatformTime::Seconds() - SessionStartTime);
	TRACE_COUNTER_SET(PWGRecordingPaused, 1);

	FrameProfiler.PauseRecording();

	FrameProfiler.BuildSnapshot(FrameSnapshot);

	RefreshSnapshot();

	OnSessionUpdated.Broadcast();
}

void FPWGMonitorSession::HandlePIEResumed(bool bIsSimulating)
{
	if (!IsPIERecording())
	{
		return;
	}

	SessionState = EPWGMonitorSessionState::Running;
	if (ActiveExportRecorder) ActiveExportRecorder->Event(TEXT("PIEResumed"));
	TRACE_BOOKMARK(TEXT("PWG PIEResumed id=%s relative_s=%.9f"), *RecordingInfo.RecordingID.ToString(), FPlatformTime::Seconds() - SessionStartTime);
	TRACE_COUNTER_SET(PWGRecordingPaused, 0);

	FrameProfiler.ResumeRecording();

	FrameProfiler.BuildSnapshot(FrameSnapshot);

	OnSessionUpdated.Broadcast();
}

bool FPWGMonitorSession::StartSession(EPWGMonitorRecordingMode Mode)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_MonitorStartSession);
	check(IsInGameThread());
	if (IsSessionActive() || !IsSelectedManagerValid())
	{
		return false;
	}

	APWGTerrainManager* Manager = SelectedManager->Manager.Get();
	InvalidateSnapshot();
	CompletedRecording.Reset();
	TimelineHistory.Reset();
	RecordingInfo.Reset();
	RecordingInfo.RecordingID = FGuid::NewGuid();
	RecordingInfo.Mode = Mode;
	RecordingInfo.WorldName = SelectedWorld->DisplayName;
	RecordingInfo.ManagerName = SelectedManager->DisplayName;
	RecordingInfo.ManagerPath = Manager->GetPathName();
	RecordingInfo.StartDateTime = FDateTime::UtcNow();
	RecordingInfo.StartTimeSeconds = FPlatformTime::Seconds();
	SessionStartTime = RecordingInfo.StartTimeSeconds;
	TRACE_BOOKMARK(TEXT("PWG Recording.Start id=%s mode=%d relative_s=%.9f manager=%s"), *RecordingInfo.RecordingID.ToString(), static_cast<int32>(Mode), FPlatformTime::Seconds() - SessionStartTime, *RecordingInfo.ManagerPath);
	TRACE_COUNTER_SET(PWGRecordingActive, 1);
	TRACE_COUNTER_SET(PWGRecordingPaused, 0);
	FinalSessionDuration = 0.0;

	// Preserve BeginPlay terrain timing for automatic PIE recordings only.
	RecordingInfo.bAdoptedExistingTerrainRecording = Mode == EPWGMonitorRecordingMode::AutomaticPIE && Manager->IsProfilingEnabled();
	if (!RecordingInfo.bAdoptedExistingTerrainRecording)
	{
		Manager->StopProfiling();
		Manager->StartProfiling();
	}
	RecordingProfiler = Manager->GetTerrainProfiler();
	CorrelationRecordingToken = RecordingProfiler.IsValid() ? RecordingProfiler->GetRecordingToken() : 0;
	HitchCorrelation.Reset();
	RecordingRequestTracker = Manager->GetTerrainRequestTracker();
	SessionState = EPWGMonitorSessionState::Running;
	bPendingAutomaticPIE = false;
	FrameProfiler.StartRecording();
	if (IsPIERecording() && Manager->GetWorld()->IsPaused())
	{
		SessionState = EPWGMonitorSessionState::Paused;
		FrameProfiler.PauseRecording();
		TRACE_COUNTER_SET(PWGRecordingPaused, 1);
	}
	FrameProfiler.BuildSnapshot(FrameSnapshot);
	RefreshSnapshot();
	ExportTimingStartSeconds = ProfilingSnapshot.StartTimeSeconds;
	ExportRecorders.Add(MakeUnique<FPWGSessionRecorder>(RecordingInfo, FrameProfiler.GetHitchThreshold()));
	ActiveExportRecorder = ExportRecorders.Last().Get();
	CaptureExport();
	PruneExportRecorders();
	OnSelectionOptionsChanged.Broadcast();
	OnSessionUpdated.Broadcast();
	return true;
}

void FPWGMonitorSession::StopSession(EPWGMonitorRecordingEndReason Reason)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_MonitorStopSession);
	check(IsInGameThread());
	if (!IsSessionActive())
	{
		return;
	}

	// Capture final resident state while the actor still exists.
	const bool bFreshTerrain = Reason != EPWGMonitorRecordingEndReason::WorldDestroyed && IsSelectedManagerValid();
	if (bFreshTerrain)
	{
		RefreshSnapshot();
		RefreshMemorySnapshot(true);
	}
	FrameProfiler.StopRecording();
	FrameProfiler.BuildSnapshot(FrameSnapshot);
	if (RecordingProfiler.IsValid())
	{
		RecordingProfiler->StopRecording();
		RecordingProfiler->BuildSnapshot(ProfilingSnapshot);
		bHasValidProfilingSnapshot = !ProfilingSnapshot.OperationStatistics.IsEmpty();
	}
	if (RecordingRequestTracker.IsValid())
	{
		RecordingRequestTracker->BuildSnapshot(RequestSnapshot, &CompletedRecording.RecentRequestRecords);
		bHasValidRequestSnapshot = true;
	}
	CompletedRecording.RequestSnapshot = RequestSnapshot;
	CompletedRecording.bHasRequestSnapshot = bHasValidRequestSnapshot;
	RecordingInfo.EndTimeSeconds = FPlatformTime::Seconds();
	RecordingInfo.EndDateTime = FDateTime::UtcNow();
	TRACE_BOOKMARK(TEXT("PWG Recording.Stop id=%s reason=%d relative_s=%.9f"), *RecordingInfo.RecordingID.ToString(), static_cast<int32>(Reason), FPlatformTime::Seconds() - SessionStartTime);
	CaptureExport(true, bFreshTerrain);
	TRACE_COUNTER_SET(PWGRecordingActive, 0);
	TRACE_COUNTER_SET(PWGRecordingPaused, 0);
	RecordingRequestTracker.Reset();
	RecordingInfo.EndReason = Reason;
	RecordingInfo.bCompleted = true;
	FinalSessionDuration = RecordingInfo.GetDurationSeconds();
	CompletedRecording.RecordingInfo = RecordingInfo;
	CompletedRecording.TerrainSnapshot = MoveTemp(Snapshot);
	CompletedRecording.ProfilingSnapshot = MoveTemp(ProfilingSnapshot);
	CompletedRecording.MemorySnapshot = MoveTemp(MemorySnapshot);
	CompletedRecording.FrameSnapshot = FrameSnapshot;
	CompletedRecording.HitchCorrelation = MoveTemp(HitchCorrelation);
	HitchCorrelation.Reset();
	CorrelationRecordingToken = 0;
	CompletedRecording.PeakMeasuredMemoryBytes = PeakMeasuredMemoryBytes;
	CompletedRecording.PeakEstimatedTextureBytes = PeakEstimatedTextureBytes;
	CompletedRecording.bHasTerrainSnapshot = bHasValidSnapshot;
	CompletedRecording.bHasProfilingSnapshot = bHasValidProfilingSnapshot;
	CompletedRecording.bHasMemorySnapshot = bHasValidMemorySnapshot;
	if (ActiveExportRecorder)
	{
		ActiveExportRecorder->Finish(CompletedRecording);
		ActiveExportRecorder = nullptr;
	}
	RecordingProfiler.Reset();
	InvalidateSnapshot();
	SessionState = EPWGMonitorSessionState::Inactive;
	OnSelectionOptionsChanged.Broadcast();
	OnSessionUpdated.Broadcast();
}

bool FPWGMonitorSession::RefreshAvailableWorlds()
{
	if (IsSessionActive())
	{
		return false;
	}

	TArray<TSharedPtr<FPWGMonitorWorldEntry>> NewWorlds;

	if (GEngine)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();

			if (!IsValid(World) || (Context.WorldType != EWorldType::Editor && Context.WorldType != EWorldType::PIE) || (bPIEEnding && Context.WorldType == EWorldType::PIE))
			{
				continue;
			}

			const TSharedPtr<FPWGMonitorWorldEntry>* ExistingEntry = AvailableWorlds.FindByPredicate(
				[World](const TSharedPtr<FPWGMonitorWorldEntry>& Entry)
				{
					return Entry.IsValid() && Entry->World.Get() == World;
				});

			TSharedPtr<FPWGMonitorWorldEntry> Entry = ExistingEntry
				? *ExistingEntry
				: MakeShared<FPWGMonitorWorldEntry>();

			Entry->World = World;

			Entry->DisplayName = Context.WorldType == EWorldType::PIE
				? FString::Printf(TEXT("PIE %d - %s"), Context.PIEInstance, *World->GetName())
				: FString::Printf(TEXT("Editor - %s"), *World->GetName());

			NewWorlds.Add(Entry);
		}
	}

	NewWorlds.Sort([](const TSharedPtr<FPWGMonitorWorldEntry>& A, const TSharedPtr<FPWGMonitorWorldEntry>& B)
	{
		return A->DisplayName < B->DisplayName;
	});

	bool bChanged = AvailableWorlds != NewWorlds;

	AvailableWorlds = MoveTemp(NewWorlds);

	if (!SelectedWorld.IsValid() || !AvailableWorlds.Contains(SelectedWorld))
	{
		SelectedWorld = AvailableWorlds.IsEmpty() ? nullptr : AvailableWorlds[0];

		SelectedManager.Reset();

		InvalidateSnapshot();

		bChanged = true;
	}

	return bChanged;
}

bool FPWGMonitorSession::RefreshAvailableManagers()
{
	if (IsSessionActive())
	{
		return false;
	}

	TArray<TSharedPtr<FPWGMonitorManagerEntry>> NewManagers;

	UWorld* World = SelectedWorld.IsValid() ? SelectedWorld->World.Get() : nullptr;

	if (IsValid(World))
	{
		for (TActorIterator<APWGTerrainManager> It(World); It; ++It)
		{
			APWGTerrainManager* Manager = *It;

			if (!IsValid(Manager) || Manager->IsActorBeingDestroyed())
			{
				continue;
			}

			const TSharedPtr<FPWGMonitorManagerEntry>* ExistingEntry = AvailableManagers.FindByPredicate(
				[Manager](const TSharedPtr<FPWGMonitorManagerEntry>& Entry)
				{
					return Entry.IsValid() && Entry->Manager.Get() == Manager;
				});

			TSharedPtr<FPWGMonitorManagerEntry> Entry = ExistingEntry
				? *ExistingEntry
				: MakeShared<FPWGMonitorManagerEntry>();

			Entry->Manager = Manager;
			Entry->DisplayName = Manager->GetActorLabel();

			NewManagers.Add(Entry);
		}
	}

	NewManagers.Sort([](const TSharedPtr<FPWGMonitorManagerEntry>& A, const TSharedPtr<FPWGMonitorManagerEntry>& B)
	{
		return A->DisplayName < B->DisplayName;
	});

	bool bChanged = AvailableManagers != NewManagers;

	AvailableManagers = MoveTemp(NewManagers);

	if (!SelectedManager.IsValid() || !AvailableManagers.Contains(SelectedManager))
	{
		SelectedManager = AvailableManagers.IsEmpty() ? nullptr : AvailableManagers[0];

		InvalidateSnapshot();

		bChanged = true;
	}

	return bChanged;
}

void FPWGMonitorSession::SelectWorld(TSharedPtr<FPWGMonitorWorldEntry> WorldEntry)
{
	if (IsSessionActive())
	{
		return;
	}

	if (!WorldEntry.IsValid() || !AvailableWorlds.Contains(WorldEntry) || !WorldEntry->World.IsValid())
	{
		return;
	}

	if (SelectedWorld == WorldEntry)
	{
		return;
	}

	SelectedWorld = WorldEntry;

	SelectedManager.Reset();

	InvalidateSnapshot();

	RefreshAvailableManagers();
	RefreshSnapshot();

	OnSelectionOptionsChanged.Broadcast();
	OnSessionUpdated.Broadcast();
}

void FPWGMonitorSession::SelectManager(TSharedPtr<FPWGMonitorManagerEntry> ManagerEntry)
{
	if (IsSessionActive())
	{
		return;
	}

	if (!ManagerEntry.IsValid() || !AvailableManagers.Contains(ManagerEntry) || !ManagerEntry->Manager.IsValid())
	{
		return;
	}

	if (SelectedManager == ManagerEntry)
	{
		return;
	}

	SelectedManager = ManagerEntry;

	InvalidateSnapshot();

	RefreshSnapshot();

	OnSelectionOptionsChanged.Broadcast();
	OnSessionUpdated.Broadcast();
}

void FPWGMonitorSession::RefreshSnapshot()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_MonitorRefreshSnapshot);
	check(IsInGameThread());
	if (!IsSessionActive() || !IsSelectedManagerValid())
	{
		return;
	}
	const APWGTerrainManager* Manager = SelectedManager->Manager.Get();
	if (RecordingRequestTracker.IsValid())
	{
		RecordingRequestTracker->BuildSnapshot(RequestSnapshot);
		bHasValidRequestSnapshot = true;
	}
	Manager->BuildDebugSnapshot(Snapshot);
	LastTerrainSnapshotTime = FPlatformTime::Seconds();
	TRACE_COUNTER_SET(PWGAssignedChunks, Snapshot.AssignedChunkCount);
	TRACE_COUNTER_SET(PWGPooledChunks, Snapshot.PooledChunkCount);
	TRACE_COUNTER_SET(PWGVisibleChunks, Snapshot.VisibleChunkCount);
	TRACE_COUNTER_SET(PWGNoiseReady, Snapshot.NoiseReadyChunkCount);
	TRACE_COUNTER_SET(PWGVisualReady, Snapshot.VisualReadyChunkCount);
	TRACE_COUNTER_SET(PWGCollisionReady, Snapshot.CollisionReadyChunkCount);
	TRACE_COUNTER_SET(PWGPendingNoise, Snapshot.SchedulerData.PendingNoiseTasks);
	TRACE_COUNTER_SET(PWGPendingMesh, Snapshot.SchedulerData.PendingMeshTasks);
	TRACE_COUNTER_SET(PWGPendingCollision, Snapshot.SchedulerData.PendingCollisionTasks);
	TRACE_COUNTER_SET(PWGOutstandingNoise, Snapshot.SchedulerData.ActiveNoiseTasks);
	TRACE_COUNTER_SET(PWGOutstandingMesh, Snapshot.SchedulerData.ActiveMeshTasks);
	TRACE_COUNTER_SET(PWGOutstandingCollision, Snapshot.SchedulerData.ActiveCollisionTasks);
	TRACE_COUNTER_SET(PWGCompletedResults, Snapshot.SchedulerData.CompletedResults);
	bHasValidSnapshot = true;
	RefreshMemorySnapshot();
	if (RecordingProfiler.IsValid())
	{
		RecordingProfiler->BuildSnapshot(ProfilingSnapshot);
		bHasValidProfilingSnapshot = !ProfilingSnapshot.OperationStatistics.IsEmpty();
	}
}

void FPWGMonitorSession::InvalidateSnapshot()
{
	if (bHasValidSnapshot)
	{
		Snapshot = FTerrainDebugSnapshot();
	}

	bHasValidSnapshot = false;

	if (bHasValidProfilingSnapshot)
	{
		ProfilingSnapshot.Reset();
	}

	bHasValidProfilingSnapshot = false;

	RequestSnapshot = FTerrainRequestSnapshot();
	bHasValidRequestSnapshot = false;

	InvalidateMemorySnapshot();
}

bool FPWGMonitorSession::Tick(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_MonitorTick);
	check(IsInGameThread());
	if (IsSessionActive() && !IsSelectedManagerValid())
	{
		StopSession(SelectedWorld.IsValid() && SelectedWorld->World.IsValid()
			? EPWGMonitorRecordingEndReason::ManagerDestroyed
			: EPWGMonitorRecordingEndReason::WorldDestroyed);
	}
	const double Now = FPlatformTime::Seconds();
	if (!IsSessionActive() && Now - LastDiscoveryTime >= DiscoveryInterval)
	{
		LastDiscoveryTime = Now;
		RefreshSelectionOptions();
		TryStartAutomaticPIE();
	}
	if (IsSessionActive())
	{
		RefreshSnapshot();
		FrameProfiler.BuildSnapshot(FrameSnapshot);
		CaptureExport();
		OnSessionUpdated.Broadcast();
	}
	PruneExportRecorders();
	const FString ExportStatus = GetExportStatusText();
	if (ExportStatus != LastReportedExportStatus)
	{
		LastReportedExportStatus = ExportStatus;
		OnSessionUpdated.Broadcast();
	}
	return true;
}

EPWGMonitorSessionState FPWGMonitorSession::GetSessionState() const
{
	return SessionState;
}

bool FPWGMonitorSession::IsSessionActive() const
{
	return SessionState != EPWGMonitorSessionState::Inactive;
}

bool FPWGMonitorSession::HasValidSnapshot() const
{
	return !IsSessionActive() && CompletedRecording.IsValid() ? CompletedRecording.bHasTerrainSnapshot : bHasValidSnapshot;
}

double FPWGMonitorSession::GetSessionDuration() const
{
	return IsSessionActive()
		? FPlatformTime::Seconds() - SessionStartTime
		: FinalSessionDuration;
}

const TArray<TSharedPtr<FPWGMonitorWorldEntry>>& FPWGMonitorSession::GetAvailableWorlds() const
{
	return AvailableWorlds;
}

const TArray<TSharedPtr<FPWGMonitorManagerEntry>>& FPWGMonitorSession::GetAvailableManagers() const
{
	return AvailableManagers;
}

TSharedPtr<FPWGMonitorWorldEntry> FPWGMonitorSession::GetSelectedWorld() const
{
	return SelectedWorld;
}

TSharedPtr<FPWGMonitorManagerEntry> FPWGMonitorSession::GetSelectedManager() const
{
	return SelectedManager;
}

const FTerrainDebugSnapshot& FPWGMonitorSession::GetSnapshot() const
{
	return !IsSessionActive() && CompletedRecording.IsValid() ? CompletedRecording.TerrainSnapshot : Snapshot;
}

const FPWGFrameProfilingSnapshot& FPWGMonitorSession::GetFrameSnapshot() const
{
	return !IsSessionActive() && CompletedRecording.IsValid() ? CompletedRecording.FrameSnapshot : FrameSnapshot;
}

const FPWGFrameProfiler& FPWGMonitorSession::GetFrameProfiler() const
{
	return FrameProfiler;
}

void FPWGMonitorSession::SetHitchThreshold(double ThresholdMs)
{
	if (IsSessionActive())
	{
		return;
	}
	FrameProfiler.SetHitchThreshold(ThresholdMs);

	FrameProfiler.BuildSnapshot(FrameSnapshot);

	OnSessionUpdated.Broadcast();
}

bool FPWGMonitorSession::HasValidProfilingSnapshot() const
{
	return !IsSessionActive() && CompletedRecording.IsValid() ? CompletedRecording.bHasProfilingSnapshot : bHasValidProfilingSnapshot;
}

const FTerrainProfilingSnapshot& FPWGMonitorSession::GetProfilingSnapshot() const
{
	return !IsSessionActive() && CompletedRecording.IsValid() ? CompletedRecording.ProfilingSnapshot : ProfilingSnapshot;
}

void FPWGMonitorSession::RefreshMemorySnapshot(bool bForce)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_MonitorRefreshMemory);
	check(IsInGameThread());

	if (!IsSessionActive() || !SelectedManager.IsValid())
	{
		return;
	}

	const APWGTerrainManager* Manager = SelectedManager->Manager.Get();

	if (!IsValid(Manager) || Manager->IsActorBeingDestroyed())
	{
		return;
	}

	const double CurrentTime = FPlatformTime::Seconds();

	if (!bForce && bHasValidMemorySnapshot
		&& CurrentTime - LastMemorySnapshotTime < MemorySnapshotInterval)
	{
		return;
	}

	Manager->BuildMemorySnapshot(MemorySnapshot);
	TRACE_COUNTER_SET(PWGMeasuredBytes, static_cast<int64>(MemorySnapshot.GetTotalMeasuredBytes()));
	TRACE_COUNTER_SET(PWGResidentBytes, static_cast<int64>(MemorySnapshot.GetTotalResidentMeasuredBytes()));
	TRACE_COUNTER_SET(PWGAsyncBytes, static_cast<int64>(MemorySnapshot.GetTotalAsyncBytes()));
	TRACE_COUNTER_SET(PWGTextureBytes, static_cast<int64>(MemorySnapshot.GetTotalEstimatedTextureBytes()));

	LastMemorySnapshotTime = CurrentTime;

	bHasValidMemorySnapshot = true;

	PeakMeasuredMemoryBytes = FMath::Max(
		PeakMeasuredMemoryBytes,
		MemorySnapshot.GetTotalMeasuredBytes());

	PeakEstimatedTextureBytes = FMath::Max(
		PeakEstimatedTextureBytes,
		MemorySnapshot.GetTotalEstimatedTextureBytes());
}

void FPWGMonitorSession::InvalidateMemorySnapshot()
{
	MemorySnapshot.Reset();

	bHasValidMemorySnapshot = false;

	PeakMeasuredMemoryBytes = 0;

	PeakEstimatedTextureBytes = 0;

	LastMemorySnapshotTime = 0.0;
}

bool FPWGMonitorSession::HasValidMemorySnapshot() const
{
	return !IsSessionActive() && CompletedRecording.IsValid() ? CompletedRecording.bHasMemorySnapshot : bHasValidMemorySnapshot;
}

const FTerrainMemorySnapshot& FPWGMonitorSession::GetMemorySnapshot() const
{
	return !IsSessionActive() && CompletedRecording.IsValid() ? CompletedRecording.MemorySnapshot : MemorySnapshot;
}

uint64 FPWGMonitorSession::GetPeakMeasuredMemoryBytes() const
{
	return !IsSessionActive() && CompletedRecording.IsValid() ? CompletedRecording.PeakMeasuredMemoryBytes : PeakMeasuredMemoryBytes;
}

uint64 FPWGMonitorSession::GetPeakEstimatedTextureBytes() const
{
	return !IsSessionActive() && CompletedRecording.IsValid() ? CompletedRecording.PeakEstimatedTextureBytes : PeakEstimatedTextureBytes;
}

bool FPWGMonitorSession::IsSelectedManagerValid() const
{
	if (!SelectedWorld.IsValid() || !SelectedWorld->World.IsValid() || !SelectedManager.IsValid())
	{
		return false;
	}
	const APWGTerrainManager* Manager = SelectedManager->Manager.Get();
	return IsValid(Manager) && !Manager->IsActorBeingDestroyed() && Manager->GetWorld() == SelectedWorld->World.Get();
}

bool FPWGMonitorSession::IsPIERecording() const
{
	return IsSessionActive() && (RecordingInfo.Mode == EPWGMonitorRecordingMode::AutomaticPIE || RecordingInfo.Mode == EPWGMonitorRecordingMode::ManualPIE);
}

bool FPWGMonitorSession::CanStartRecording() const
{
	return bInitialized && !IsSessionActive() && IsSelectedManagerValid()
		&& !(bPIEEnding && SelectedWorld->World->WorldType == EWorldType::PIE);
}

bool FPWGMonitorSession::StartManualRecording()
{
	if (!CanStartRecording())
	{
		return false;
	}
	return StartSession(SelectedWorld->World->WorldType == EWorldType::PIE
		? EPWGMonitorRecordingMode::ManualPIE : EPWGMonitorRecordingMode::ManualEditor);
}

void FPWGMonitorSession::StopRecording()
{
	bPendingAutomaticPIE = false;
	StopSession(EPWGMonitorRecordingEndReason::ManualStop);
}

void FPWGMonitorSession::SetAutomaticPIEEnabled(bool bEnabled)
{
	bAutomaticPIE = bEnabled;
	if (!bEnabled)
	{
		bPendingAutomaticPIE = false;
	}
	OnSessionUpdated.Broadcast();
}

void FPWGMonitorSession::HandlePreBeginPIE(bool bIsSimulating)
{
	TRACE_BOOKMARK(TEXT("PWG PIE.PreBegin simulating=%d"), static_cast<int32>(bIsSimulating));
	if (IsSessionActive())
	{
		StopSession(EPWGMonitorRecordingEndReason::PIEStarted);
	}
	bPIEEnding = false;
}

void FPWGMonitorSession::HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if (IsSessionActive() && SelectedWorld.IsValid() && SelectedWorld->World.Get() == World)
	{
		// Cleanup may already have invalidated actors: preserve last resident snapshots.
		StopSession(EPWGMonitorRecordingEndReason::WorldDestroyed);
	}
}

void FPWGMonitorSession::RefreshSelectionOptions()
{
	const bool bWorldsChanged = RefreshAvailableWorlds();
	const bool bManagersChanged = RefreshAvailableManagers();
	if (bWorldsChanged || bManagersChanged)
	{
		OnSelectionOptionsChanged.Broadcast();
		OnSessionUpdated.Broadcast();
	}
}

void FPWGMonitorSession::TryStartAutomaticPIE()
{
	if (!bPendingAutomaticPIE || bPIEEnding || IsSessionActive())
	{
		return;
	}
	RefreshAvailableWorlds();
	for (const auto& Entry : AvailableWorlds)
	{
		UWorld* World = Entry->World.Get();
		if (!IsValid(World) || World->WorldType != EWorldType::PIE)
		{
			continue;
		}
		if (SelectedWorld != Entry)
		{
			SelectedWorld = Entry;
			SelectedManager.Reset();
		}
		RefreshAvailableManagers();
		if (StartSession(EPWGMonitorRecordingMode::AutomaticPIE))
		{
			return;
		}
	}
	OnSelectionOptionsChanged.Broadcast();
}

bool FPWGMonitorSession::HasValidRequestSnapshot() const
{
	return !IsSessionActive() && CompletedRecording.IsValid() ? CompletedRecording.bHasRequestSnapshot : bHasValidRequestSnapshot;
}

const FTerrainRequestSnapshot& FPWGMonitorSession::GetRequestSnapshot() const
{
	return !IsSessionActive() && CompletedRecording.IsValid() ? CompletedRecording.RequestSnapshot : RequestSnapshot;
}

const FPWGHitchCorrelationHistory& FPWGMonitorSession::GetHitchCorrelation() const
{
	return !IsSessionActive() && CompletedRecording.IsValid() ? CompletedRecording.HitchCorrelation : HitchCorrelation;
}

void FPWGMonitorSession::HandleHitchRecorded(const FPWGHitchSample& Hitch)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_MonitorCorrelateHitch);
	check(IsInGameThread());
	if (!IsSessionActive())
	{
		return;
	}

	// Emitted at detection, after the hitch interval has ended.
	if (Hitch.Frame.DurationMs >= 250.0)
	{
		TRACE_BOOKMARK(TEXT("PWG SevereHitch id=%s frame=%llu duration_ms=%.3f start_s=%.9f end_s=%.9f marker_s=%.9f"), *RecordingInfo.RecordingID.ToString(), static_cast<unsigned long long>(Hitch.Frame.FrameNumber), Hitch.Frame.DurationMs, Hitch.Frame.StartTimeSeconds - SessionStartTime, Hitch.Frame.EndTimeSeconds - SessionStartTime, FPlatformTime::Seconds() - SessionStartTime);
	}
	const double CorrelationStart = FPlatformTime::Seconds();
	const uint32 GameThreadID = FPlatformTLS::GetCurrentThreadId();
	const bool bProfilerAvailable = RecordingProfiler.IsValid() && CorrelationRecordingToken != 0
		&& RecordingProfiler->GetRecordingToken() == CorrelationRecordingToken;
	bool bRecordingCoversFrame = false;
	bool bHistoryMayBeIncomplete = false;
	TArray<FTerrainProfilingSample> Samples;

	if (bProfilerAvailable)
	{
		FTerrainProfilingSnapshot TimingSnapshot;
		RecordingProfiler->BuildSnapshot(TimingSnapshot);
		RecordingProfiler->CopyRecentSamples(Samples);
		bRecordingCoversFrame = TimingSnapshot.StartTimeSeconds <= Hitch.Frame.StartTimeSeconds;

		if (Samples.IsEmpty())
		{
			bHistoryMayBeIncomplete = TimingSnapshot.TotalSamples > 0 || RecordingProfiler->GetHistoryCapacity() == 0;
		}
		else if (Samples[0].Sequence > 1 || TimingSnapshot.OverwrittenSamples > 0)
		{
			// Publication order is not timestamp order across threads. A retained,
			// completed synchronous game-thread scope from before this frame is
			// evidence that later game-thread publications have not been overwritten.
			bHistoryMayBeIncomplete = true;
			for (const FTerrainProfilingSample& Sample : Samples)
			{
				if (Sample.ThreadID != GameThreadID || !FPWGHitchCorrelator::IsGameThreadWork(Sample.Operation))
				{
					continue;
				}
				if (FMath::IsFinite(Sample.StartTimeSeconds) && FMath::IsFinite(Sample.DurationMs) && Sample.DurationMs >= 0.0
					&& Sample.StartTimeSeconds + Sample.DurationMs / 1000.0 <= Hitch.Frame.StartTimeSeconds)
				{
					bHistoryMayBeIncomplete = false;
					break;
				}
			}
		}
	}

	FPWGHitchCorrelationRecord Record = FPWGHitchCorrelator::Build(Hitch, Samples, GameThreadID, bProfilerAvailable, bRecordingCoversFrame, bHistoryMayBeIncomplete);
	Record.CorrelationCostMs = (FPlatformTime::Seconds() - CorrelationStart) * 1000.0;
	HitchCorrelation.Add(MoveTemp(Record));
}


void FPWGMonitorSession::CaptureExport(bool bFinal, bool bFreshTerrain)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_MonitorCaptureExport);
	TRACE_COUNTER_SET(PWGRecentFrameMs, FrameSnapshot.RecentAverageFrameTimeMs);
	// Collect compact graphs independently of writer availability.
	if (bFreshTerrain && bHasValidSnapshot) TimelineHistory.CaptureTerrain(Snapshot, LastTerrainSnapshotTime, SessionStartTime);
	if (bHasValidMemorySnapshot) TimelineHistory.CaptureMemory(MemorySnapshot, SessionStartTime);
	if (!ActiveExportRecorder) return;
	// The runtime snapshot exposes its monotonic start; reject changed/reset epochs.
	const bool bSameTimingStart = bHasValidProfilingSnapshot && ProfilingSnapshot.StartTimeSeconds == ExportTimingStartSeconds;
	const bool bTokenMatches = RecordingProfiler.IsValid() && CorrelationRecordingToken != 0
		&& RecordingProfiler->GetRecordingToken() == CorrelationRecordingToken;
	// StopRecording invalidates the active token but preserves the original history.
	const bool bTimingEpochValid = bSameTimingStart && (bFinal || bTokenMatches);
	ActiveExportRecorder->Capture(FrameProfiler, FrameSnapshot, RecordingProfiler, ProfilingSnapshot,
		RecordingRequestTracker, HitchCorrelation, bFreshTerrain && bHasValidSnapshot ? &Snapshot : nullptr, LastTerrainSnapshotTime,
		bHasValidMemorySnapshot ? &MemorySnapshot : nullptr, bTimingEpochValid, bFinal,
		bFinal && bHasValidRequestSnapshot ? &CompletedRecording.RequestSnapshot : nullptr,
		bFinal && bHasValidRequestSnapshot ? &CompletedRecording.RecentRequestRecords : nullptr);
}

void FPWGMonitorSession::PruneExportRecorders()
{
	// Keep the newest recorder for display even after it finishes. Older pending
	// writers continue independently; never destroy one while its worker is active.
	for (int32 Index = ExportRecorders.Num() - 2; Index >= 0; --Index)
	{
		if (ExportRecorders[Index]->IsFinished()) ExportRecorders.RemoveAt(Index);
	}
}

FString FPWGMonitorSession::GetExportDirectory() const
{
	return ExportRecorders.IsEmpty() ? FString() : ExportRecorders.Last()->GetDirectory();
}

FString FPWGMonitorSession::GetExportStatusText() const
{
	return ExportRecorders.IsEmpty() ? FString() : ExportRecorders.Last()->GetStatusText();
}

void FPWGMonitorSession::CopyTimelineRequests(FTerrainRequestSnapshot& OutSnapshot, TArray<FTerrainRequestRecord>& OutRecords) const
{
	check(IsInGameThread());
	OutSnapshot = FTerrainRequestSnapshot();
	OutRecords.Reset();
	if (IsSessionActive() && RecordingRequestTracker.IsValid())
	{
		RecordingRequestTracker->BuildSnapshot(OutSnapshot, &OutRecords);
	}
	else if (CompletedRecording.IsValid() && CompletedRecording.bHasRequestSnapshot)
	{
		OutSnapshot = CompletedRecording.RequestSnapshot;
		OutRecords = CompletedRecording.RecentRequestRecords;
	}
}
