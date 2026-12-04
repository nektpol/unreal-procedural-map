// Developed by Neko Creative Technologies

#include "Monitoring/PWGMonitorSession.h"

#include "Generation/TerrainManager.h"

#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"

void FPWGMonitorSession::Initialize()
{
	if (bInitialized)
	{
		return;
	}

	bInitialized = true;

	FrameProfiler.Initialize();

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
				StartSession();
				break;
			}
		}
	}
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

	StopSession();

	FrameProfiler.Shutdown();

	OnSessionUpdated.Clear();
	OnSelectionOptionsChanged.Clear();
}

void FPWGMonitorSession::HandlePIEStarted(bool bIsSimulating)
{
	StartSession();
}

void FPWGMonitorSession::HandlePIEEnded(bool bIsSimulating)
{
	StopSession();
}

void FPWGMonitorSession::HandlePIEPaused(bool bIsSimulating)
{
	if (!IsSessionActive())
	{
		return;
	}

	SessionState = EPWGMonitorSessionState::Paused;

	FrameProfiler.PauseRecording();

	FrameProfiler.BuildSnapshot(FrameSnapshot);

	RefreshSnapshot();

	OnSessionUpdated.Broadcast();
}

void FPWGMonitorSession::HandlePIEResumed(bool bIsSimulating)
{
	if (!IsSessionActive())
	{
		return;
	}

	SessionState = EPWGMonitorSessionState::Running;

	FrameProfiler.ResumeRecording();

	FrameProfiler.BuildSnapshot(FrameSnapshot);

	OnSessionUpdated.Broadcast();
}

void FPWGMonitorSession::StartSession()
{
	if (IsSessionActive())
	{
		return;
	}

	SessionState = EPWGMonitorSessionState::Running;

	SessionStartTime = FPlatformTime::Seconds();
	FinalSessionDuration = 0.0;

	DiscoveryElapsedTime = 0.f;

	SelectedWorld.Reset();
	SelectedManager.Reset();

	AvailableWorlds.Reset();
	AvailableManagers.Reset();

	InvalidateSnapshot();

	FrameProfiler.StartRecording();

	FrameProfiler.BuildSnapshot(FrameSnapshot);

	RefreshAvailableWorlds();
	RefreshAvailableManagers();
	RefreshSnapshot();

	OnSelectionOptionsChanged.Broadcast();
	OnSessionUpdated.Broadcast();
}

void FPWGMonitorSession::StopSession()
{
	if (IsSessionActive())
	{
		FinalSessionDuration = GetSessionDuration();
	}

	FrameProfiler.StopRecording();

	FrameProfiler.BuildSnapshot(FrameSnapshot);

	SessionState = EPWGMonitorSessionState::Inactive;

	SelectedWorld.Reset();
	SelectedManager.Reset();

	AvailableWorlds.Reset();
	AvailableManagers.Reset();

	InvalidateSnapshot();

	OnSelectionOptionsChanged.Broadcast();
	OnSessionUpdated.Broadcast();
}

bool FPWGMonitorSession::RefreshAvailableWorlds()
{
	TArray<TSharedPtr<FPWGMonitorWorldEntry>> NewWorlds;

	if (GEngine)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();

			if (Context.WorldType != EWorldType::PIE || !IsValid(World))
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

			Entry->DisplayName = FString::Printf(
				TEXT("PIE %d - %s"),
				Context.PIEInstance,
				*World->GetName());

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
	TArray<TSharedPtr<FPWGMonitorManagerEntry>> NewManagers;

	UWorld* World = SelectedWorld.IsValid() ? SelectedWorld->World.Get() : nullptr;

	if (IsValid(World))
	{
		for (TActorIterator<ATerrainManager> It(World); It; ++It)
		{
			ATerrainManager* Manager = *It;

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
	check(IsInGameThread());

	if (!IsSessionActive() || !SelectedManager.IsValid())
	{
		InvalidateSnapshot();

		return;
	}

	const ATerrainManager* Manager = SelectedManager->Manager.Get();

	if (!IsValid(Manager) || Manager->IsActorBeingDestroyed())
	{
		InvalidateSnapshot();

		return;
	}

	Manager->BuildDebugSnapshot(Snapshot);

	bHasValidSnapshot = true;

	RefreshMemorySnapshot();

	Manager->BuildProfilingSnapshot(ProfilingSnapshot);

	bHasValidProfilingSnapshot = !ProfilingSnapshot.OperationStatistics.IsEmpty();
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

	InvalidateMemorySnapshot();
}

bool FPWGMonitorSession::Tick(float DeltaTime)
{
	check(IsInGameThread());

	if (!IsSessionActive())
	{
		return true;
	}

	DiscoveryElapsedTime += DeltaTime;

	if (DiscoveryElapsedTime >= DiscoveryInterval)
	{
		DiscoveryElapsedTime = 0.f;

		const bool bWorldsChanged = RefreshAvailableWorlds();
		const bool bManagersChanged = RefreshAvailableManagers();

		if (bWorldsChanged || bManagersChanged)
		{
			OnSelectionOptionsChanged.Broadcast();
		}
	}

	RefreshSnapshot();

	FrameProfiler.BuildSnapshot(FrameSnapshot);

	OnSessionUpdated.Broadcast();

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
	return bHasValidSnapshot;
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
	return Snapshot;
}

const FPWGFrameProfilingSnapshot& FPWGMonitorSession::GetFrameSnapshot() const
{
	return FrameSnapshot;
}

const FPWGFrameProfiler& FPWGMonitorSession::GetFrameProfiler() const
{
	return FrameProfiler;
}

void FPWGMonitorSession::SetHitchThreshold(double ThresholdMs)
{
	FrameProfiler.SetHitchThreshold(ThresholdMs);

	FrameProfiler.BuildSnapshot(FrameSnapshot);

	OnSessionUpdated.Broadcast();
}

bool FPWGMonitorSession::HasValidProfilingSnapshot() const
{
	return bHasValidProfilingSnapshot;
}

const FTerrainProfilingSnapshot& FPWGMonitorSession::GetProfilingSnapshot() const
{
	return ProfilingSnapshot;
}

void FPWGMonitorSession::RefreshMemorySnapshot()
{
	check(IsInGameThread());

	if (!IsSessionActive() || !SelectedManager.IsValid())
	{
		InvalidateMemorySnapshot();

		return;
	}

	const ATerrainManager* Manager = SelectedManager->Manager.Get();

	if (!IsValid(Manager) || Manager->IsActorBeingDestroyed())
	{
		InvalidateMemorySnapshot();

		return;
	}

	const double CurrentTime = FPlatformTime::Seconds();

	if (bHasValidMemorySnapshot
		&& CurrentTime - LastMemorySnapshotTime < MemorySnapshotInterval)
	{
		return;
	}

	Manager->BuildMemorySnapshot(MemorySnapshot);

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
	return bHasValidMemorySnapshot;
}

const FTerrainMemorySnapshot& FPWGMonitorSession::GetMemorySnapshot() const
{
	return MemorySnapshot;
}

uint64 FPWGMonitorSession::GetPeakMeasuredMemoryBytes() const
{
	return PeakMeasuredMemoryBytes;
}

uint64 FPWGMonitorSession::GetPeakEstimatedTextureBytes() const
{
	return PeakEstimatedTextureBytes;
}