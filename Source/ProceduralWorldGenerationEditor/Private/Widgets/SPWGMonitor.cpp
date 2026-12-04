// Developed by Neko Creative Technologies

#include "Widgets/SPWGMonitor.h"

#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Misc/Timespan.h"

#define LOCTEXT_NAMESPACE "SPWGMonitor"

void SPWGMonitor::Construct(const FArguments& InArgs)
{
	MonitorSession = InArgs._MonitorSession;

	check(MonitorSession.IsValid());

	ChildSlot
	[
		SNew(SBorder)
		.Padding(12.f)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				BuildHeader()
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 12.f)
			[
				SNew(SSeparator)
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				BuildToolbar()
			]

			+ SVerticalBox::Slot()
			.FillHeight(1.f)
			.Padding(0.f, 12.f)
			[
				BuildContent()
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SSeparator)
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 8.f, 0.f, 0.f)
			[
				BuildFooter()
			]
		]
	];

	SessionUpdatedHandle = MonitorSession->OnSessionUpdated.AddSP(this, &SPWGMonitor::HandleSessionUpdated);

	SelectionOptionsChangedHandle = MonitorSession->OnSelectionOptionsChanged.AddSP(this, &SPWGMonitor::HandleSelectionOptionsChanged);

	HandleSelectionOptionsChanged();
}

SPWGMonitor::~SPWGMonitor()
{
	if (MonitorSession.IsValid())
	{
		MonitorSession->OnSessionUpdated.Remove(SessionUpdatedHandle);

		MonitorSession->OnSelectionOptionsChanged.Remove(SelectionOptionsChangedHandle);
	}
}

TSharedRef<SWidget> SPWGMonitor::BuildHeader()
{
	return SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("MonitorTitle", "Procedural World Generation Monitor"))
			.Font(FAppStyle::GetFontStyle("HeadingExtraSmall"))
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.f, 4.f, 0.f, 0.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("MonitorSubtitle", "Terrain streaming, generation and performance diagnostics"))
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
		];
}

TSharedRef<SWidget> SPWGMonitor::BuildToolbar()
{
	return SNew(SBorder)
		.Padding(8.f)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("WorldLabel", "World:"))
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			[
				SAssignNew(WorldComboBox, SComboBox<TSharedPtr<FPWGMonitorWorldEntry>>)
				.OptionsSource(&MonitorSession->GetAvailableWorlds())
				.IsEnabled_Lambda([this]() { return !MonitorSession->IsSessionActive(); })
				.OnGenerateWidget(this, &SPWGMonitor::GenerateWorldOption)
				.OnSelectionChanged(this, &SPWGMonitor::HandleWorldSelectionChanged)
				[
					SNew(STextBlock)
					.Text(this, &SPWGMonitor::GetSelectedWorldText)
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(16.f, 0.f, 8.f, 0.f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ManagerLabel", "Manager:"))
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			[
				SAssignNew(ManagerComboBox, SComboBox<TSharedPtr<FPWGMonitorManagerEntry>>)
				.OptionsSource(&MonitorSession->GetAvailableManagers())
				.IsEnabled_Lambda([this]() { return !MonitorSession->IsSessionActive(); })
				.OnGenerateWidget(this, &SPWGMonitor::GenerateManagerOption)
				.OnSelectionChanged(this, &SPWGMonitor::HandleManagerSelectionChanged)
				[
					SNew(STextBlock)
					.Text(this, &SPWGMonitor::GetSelectedManagerText)
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(16.f, 0.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text(this, &SPWGMonitor::GetSessionStatusText)
				.ColorAndOpacity(this, &SPWGMonitor::GetSessionStatusColor)
			]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SButton)
					.Text(LOCTEXT("StartRecording", "Start Recording"))
					.IsEnabled_Lambda([this]() { return MonitorSession->CanStartRecording(); })
					.OnClicked_Lambda([this]() { MonitorSession->StartManualRecording(); return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)
				[
					SNew(SButton)
					.Text(LOCTEXT("StopRecording", "Stop"))
					.IsEnabled_Lambda([this]() { return MonitorSession->IsSessionActive(); })
					.OnClicked_Lambda([this]() { MonitorSession->StopRecording(); return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([this]() { return MonitorSession->IsAutomaticPIEEnabled() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { MonitorSession->SetAutomaticPIEEnabled(State == ECheckBoxState::Checked); })
					[
						SNew(STextBlock).Text(LOCTEXT("AutoPIE", "Auto-record PIE"))
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(STextBlock).Text(LOCTEXT("HitchThreshold", "Hitch threshold (ms):"))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SSpinBox<double>)
					.MinValue(1.0).MaxValue(10000.0).MinSliderValue(1.0).MaxSliderValue(250.0)
					.Value_Lambda([this]() { return MonitorSession->GetFrameProfiler().GetHitchThreshold(); })
					.IsEnabled_Lambda([this]() { return !MonitorSession->IsSessionActive(); })
					.OnValueChanged_Lambda([this](double Value) { MonitorSession->SetHitchThreshold(Value); })
				]
			]
		];
}

TSharedRef<SWidget> SPWGMonitor::BuildContent()
{
	return SNew(SBorder)
		.Padding(16.f)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		[
			SNew(SScrollBox)

			+ SScrollBox::Slot()
			[
				SNew(STextBlock)
				.Text(this, &SPWGMonitor::GetContentText)
				.AutoWrapText(true)
			]
		];
}

TSharedRef<SWidget> SPWGMonitor::BuildFooter()
{
	return SNew(SHorizontalBox)

		+ SHorizontalBox::Slot()
		.FillWidth(1.f)
		[
			SNew(STextBlock)
			.Text(this, &SPWGMonitor::GetSessionDurationText)
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
		]

		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("FooterRefreshRate", "Snapshot refresh: 5 Hz"))
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
		];
}

TSharedRef<SWidget> SPWGMonitor::GenerateWorldOption(TSharedPtr<FPWGMonitorWorldEntry> Entry) const
{
	return SNew(STextBlock)
		.Text(Entry.IsValid()
			? FText::FromString(Entry->DisplayName)
			: LOCTEXT("InvalidWorld", "Invalid World"));
}

TSharedRef<SWidget> SPWGMonitor::GenerateManagerOption(TSharedPtr<FPWGMonitorManagerEntry> Entry) const
{
	return SNew(STextBlock)
		.Text(Entry.IsValid()
			? FText::FromString(Entry->DisplayName)
			: LOCTEXT("InvalidManager", "Invalid Manager"));
}

void SPWGMonitor::HandleWorldSelectionChanged(TSharedPtr<FPWGMonitorWorldEntry> Entry, ESelectInfo::Type SelectInfo)
{
	if (bUpdatingSelection || !MonitorSession.IsValid())
	{
		return;
	}

	MonitorSession->SelectWorld(Entry);
}

void SPWGMonitor::HandleManagerSelectionChanged(TSharedPtr<FPWGMonitorManagerEntry> Entry, ESelectInfo::Type SelectInfo)
{
	if (bUpdatingSelection || !MonitorSession.IsValid())
	{
		return;
	}

	MonitorSession->SelectManager(Entry);
}

void SPWGMonitor::HandleSelectionOptionsChanged()
{
	if (!MonitorSession.IsValid())
	{
		return;
	}

	TGuardValue<bool> SelectionGuard(bUpdatingSelection, true);

	if (WorldComboBox.IsValid())
	{
		WorldComboBox->RefreshOptions();

		WorldComboBox->SetSelectedItem(MonitorSession->GetSelectedWorld());
	}

	if (ManagerComboBox.IsValid())
	{
		ManagerComboBox->RefreshOptions();

		ManagerComboBox->SetSelectedItem(MonitorSession->GetSelectedManager());
	}
}

void SPWGMonitor::HandleSessionUpdated()
{
	Invalidate(EInvalidateWidgetReason::Paint);
}

FText SPWGMonitor::GetSelectedWorldText() const
{
	if (MonitorSession.IsValid())
	{
		const auto Entry = MonitorSession->GetSelectedWorld();

		if (Entry.IsValid())
		{
			return FText::FromString(Entry->DisplayName);
		}
	}

	return LOCTEXT("NoWorldSelected", "No World");
}

FText SPWGMonitor::GetSelectedManagerText() const
{
	if (MonitorSession.IsValid())
	{
		const auto Entry = MonitorSession->GetSelectedManager();

		if (Entry.IsValid())
		{
			return FText::FromString(Entry->DisplayName);
		}
	}

	return LOCTEXT("NoManagerSelected", "No Manager");
}

FText SPWGMonitor::GetSessionStatusText() const
{
	if (!MonitorSession.IsValid())
	{
		return LOCTEXT("StatusInactive", "Inactive");
	}

	switch (MonitorSession->GetSessionState())
	{
	case EPWGMonitorSessionState::Running:
		return LOCTEXT("StatusRunning", "Running");

	case EPWGMonitorSessionState::Paused:
		return LOCTEXT("StatusPaused", "Paused");

	case EPWGMonitorSessionState::Inactive:
	default:
		return LOCTEXT("StatusInactive", "Inactive");
	}
}

FSlateColor SPWGMonitor::GetSessionStatusColor() const
{
	if (!MonitorSession.IsValid())
	{
		return FSlateColor(FLinearColor::Gray);
	}

	switch (MonitorSession->GetSessionState())
	{
	case EPWGMonitorSessionState::Running:
		return FSlateColor(FLinearColor(0.2f, 0.8f, 0.3f));

	case EPWGMonitorSessionState::Paused:
		return FSlateColor(FLinearColor(0.9f, 0.7f, 0.2f));

	case EPWGMonitorSessionState::Inactive:
	default:
		return FSlateColor(FLinearColor::Gray);
	}
}

FText SPWGMonitor::GetSessionDurationText() const
{
	const double Duration = MonitorSession.IsValid()
		? MonitorSession->GetSessionDuration()
		: 0.0;

	const FTimespan Timespan = FTimespan::FromSeconds(Duration);

	return FText::FromString(FString::Printf(
		TEXT("Session: %02d:%02d:%02d"),
		static_cast<int32>(Timespan.GetTotalHours()),
		Timespan.GetMinutes(),
		Timespan.GetSeconds()));
}

FText SPWGMonitor::GetContentText() const
{
	if (!MonitorSession.IsValid())
	{
		return LOCTEXT("NoMonitorSession", "No monitoring session available.");
	}
	const FPWGMonitorRecordingInfo& Info = MonitorSession->GetRecordingInfo();
	if (!Info.IsValid())
	{
		return LOCTEXT("NoSession", "Select a terrain manager and start recording, or start PIE with automatic recording enabled.");
	}
	const TCHAR* Mode = TEXT("None");
	switch (Info.Mode)
	{
	case EPWGMonitorRecordingMode::AutomaticPIE: Mode = TEXT("Automatic PIE"); break;
	case EPWGMonitorRecordingMode::ManualEditor: Mode = TEXT("Manual Editor"); break;
	case EPWGMonitorRecordingMode::ManualPIE: Mode = TEXT("Manual PIE"); break;
	default: break;
	}
	const TCHAR* Reason = TEXT("None");
	switch (Info.EndReason)
	{
	case EPWGMonitorRecordingEndReason::ManualStop: Reason = TEXT("Manual stop"); break;
	case EPWGMonitorRecordingEndReason::PIEStarted: Reason = TEXT("PIE started"); break;
	case EPWGMonitorRecordingEndReason::PIEEnded: Reason = TEXT("PIE ended"); break;
	case EPWGMonitorRecordingEndReason::ManagerDestroyed: Reason = TEXT("Manager destroyed"); break;
	case EPWGMonitorRecordingEndReason::WorldDestroyed: Reason = TEXT("World destroyed"); break;
	case EPWGMonitorRecordingEndReason::ModuleShutdown: Reason = TEXT("Module shutdown"); break;
	default: break;
	}
	FString Text = Info.bCompleted ? TEXT("LAST COMPLETED SESSION\n\n") : TEXT("ACTIVE RECORDING\n\n");
	Text += FString::Printf(TEXT("Recording: %s\nMode: %s\nWorld: %s\nManager: %s\nStarted (UTC): %s\n"), *Info.RecordingID.ToString(), Mode, *Info.WorldName, *Info.ManagerName, *Info.StartDateTime.ToIso8601());
	if (Info.bCompleted)
	{
		Text += FString::Printf(TEXT("Ended (UTC): %s\nReason: %s\n"), *Info.EndDateTime.ToIso8601(), Reason);
	}
	if (Info.bAdoptedExistingTerrainRecording)
	{
		Text += TEXT("Terrain timing includes samples from before monitor recording began.\n");
	}
	Text += FString::Printf(TEXT("Export: %s\nDirectory: %s\n"), *MonitorSession->GetExportStatusText(), *MonitorSession->GetExportDirectory());
	Text += TEXT("\n");
	Text += BuildFrameStatisticsText() + TEXT("\n");
	Text += BuildHitchStatisticsText() + TEXT("\n");
	Text += BuildHitchCorrelationText() + TEXT("\n");
	Text += BuildTerrainStatisticsText() + TEXT("\n");
	Text += BuildMemoryStatisticsText() + TEXT("\n");
	Text += BuildAsyncMemoryStatisticsText() + TEXT("\n");
	Text += BuildRequestStatisticsText() + TEXT("\n");
	Text += BuildProfilingStatisticsText();
	return FText::FromString(Text);
}

FString SPWGMonitor::BuildFrameStatisticsText() const
{
	if (!MonitorSession.IsValid())
	{
		return FString();
	}

	const FPWGFrameProfilingSnapshot& Frame = MonitorSession->GetFrameSnapshot();

	FString Text = TEXT("FRAME PERFORMANCE\n\n");

	if (Frame.TotalFrames == 0)
	{
		Text += TEXT("No frame measurements available.\n");

		return Text;
	}

	Text += FString::Printf(TEXT("Recent FPS: %.1f\n"), Frame.RecentAverageFPS);
	Text += FString::Printf(TEXT("Average FPS: %.1f\n\n"), Frame.AverageFPS);
	Text += FString::Printf(TEXT("Last frame: %.3f ms\n"), Frame.LastFrameTimeMs);
	Text += FString::Printf(TEXT("Recent average: %.3f ms\n"), Frame.RecentAverageFrameTimeMs);
	Text += FString::Printf(TEXT("Session average: %.3f ms\n"), Frame.AverageFrameTimeMs);
	Text += FString::Printf(TEXT("Minimum: %.3f ms\n"), Frame.MinFrameTimeMs);
	Text += FString::Printf(TEXT("Maximum: %.3f ms\n\n"), Frame.MaxFrameTimeMs);
	Text += FString::Printf(TEXT("Recorded frames: %llu\n"), static_cast<unsigned long long>(Frame.TotalFrames));
	Text += FString::Printf(TEXT("Stored frames: %d\n"), Frame.StoredFrames);

	return Text;
}

FString SPWGMonitor::BuildHitchStatisticsText() const
{
	if (!MonitorSession.IsValid())
	{
		return FString();
	}

	const FPWGFrameProfilingSnapshot& Frame = MonitorSession->GetFrameSnapshot();

	FString Text = TEXT("HITCH DETECTION\n\n");

	Text += FString::Printf(TEXT("Threshold: %.1f ms\n"), Frame.HitchThresholdMs);
	Text += FString::Printf(TEXT("Total hitches: %llu\n"), static_cast<unsigned long long>(Frame.TotalHitches));
	Text += FString::Printf(TEXT("Hitch percentage: %.3f%%\n"), Frame.GetHitchPercentage());
	Text += FString::Printf(TEXT("Total hitch time: %.3f ms\n"), Frame.TotalHitchTimeMs);
	Text += FString::Printf(TEXT("Stored hitches: %d\n\n"), Frame.StoredHitches);

	if (Frame.TotalHitches > 0)
	{
		Text += FString::Printf(TEXT("Last hitch: %.3f ms\n"), Frame.LastHitchTimeMs);
		Text += FString::Printf(TEXT("Maximum hitch: %.3f ms\n"), Frame.MaxHitchTimeMs);
		Text += FString::Printf(TEXT("Last hitch frame: %llu\n"), static_cast<unsigned long long>(Frame.LastHitchFrameNumber));
	}
	else
	{
		Text += TEXT("No hitches detected.\n");
	}

	return Text;
}

FString SPWGMonitor::BuildTerrainStatisticsText() const
{
	if (!MonitorSession.IsValid() || !MonitorSession->HasValidSnapshot())
	{
		return TEXT("TERRAIN OVERVIEW\n\nNo terrain manager data available.\n");
	}

	const FTerrainDebugSnapshot& Snapshot = MonitorSession->GetSnapshot();

	const FTerrainDebugSchedulerData& Scheduler = Snapshot.SchedulerData;

	FString Text = TEXT("TERRAIN OVERVIEW\n\n");

	Text += FString::Printf(TEXT("Assigned chunks: %d\n"), Snapshot.AssignedChunkCount);
	Text += FString::Printf(TEXT("Visible chunks: %d\n"), Snapshot.VisibleChunkCount);
	Text += FString::Printf(TEXT("Pooled chunks: %d\n\n"), Snapshot.PooledChunkCount);
	Text += TEXT("TERRAIN READINESS\n\n");
	Text += FString::Printf(TEXT("Noise ready: %d\n"), Snapshot.NoiseReadyChunkCount);
	Text += FString::Printf(TEXT("Visual ready: %d\n"), Snapshot.VisualReadyChunkCount);
	Text += FString::Printf(TEXT("Collision ready: %d\n\n"), Snapshot.CollisionReadyChunkCount);
	Text += TEXT("GENERATION SCHEDULER\n\n");
	Text += FString::Printf(TEXT("Pending noise tasks: %d\n"), Scheduler.PendingNoiseTasks);
	Text += FString::Printf(TEXT("Pending mesh tasks: %d\n"), Scheduler.PendingMeshTasks);
	Text += FString::Printf(TEXT("Pending collision tasks: %d\n\n"), Scheduler.PendingCollisionTasks);
	Text += FString::Printf(TEXT("Outstanding noise tasks: %d\n"), Scheduler.ActiveNoiseTasks);
	Text += FString::Printf(TEXT("Outstanding mesh tasks: %d\n"), Scheduler.ActiveMeshTasks);
	Text += FString::Printf(TEXT("Outstanding collision tasks: %d\n\n"), Scheduler.ActiveCollisionTasks);
	Text += FString::Printf(TEXT("Completed results: %d\n\n"), Scheduler.CompletedResults);
	Text += TEXT("STREAMING\n\n");
	Text += FString::Printf(TEXT("Streaming sources: %d\n"), Snapshot.StreamingSourceCount);
	Text += FString::Printf(TEXT("Required chunks: %d\n"), Snapshot.StreamingRequirementCount);
	Text += FString::Printf(TEXT("Readiness requests: %d\n"), Snapshot.ReadinessRequestCount);

	return Text;
}

FString SPWGMonitor::BuildProfilingStatisticsText() const
{
	FString Text = TEXT("TERRAIN PROFILING\n\n");

	if (!MonitorSession.IsValid() || !MonitorSession->HasValidProfilingSnapshot())
	{
		Text += TEXT("No terrain profiling data available.\n");

		return Text;
	}

	const FTerrainProfilingSnapshot& Snapshot = MonitorSession->GetProfilingSnapshot();

	Text += FString::Printf(TEXT("Recording: %s\n"), Snapshot.bEnabled ? TEXT("Enabled") : TEXT("Disabled"));
	Text += FString::Printf(TEXT("Duration: %.2f s\n"), Snapshot.DurationSeconds);
	Text += FString::Printf(TEXT("Total samples: %llu\n"), static_cast<unsigned long long>(Snapshot.TotalSamples));
	Text += FString::Printf(TEXT("Stored samples: %d\n"), Snapshot.StoredSamples);
	Text += FString::Printf(TEXT("Overwritten samples: %llu\n\n"), static_cast<unsigned long long>(Snapshot.OverwrittenSamples));

	for (int32 Index = 0; Index < static_cast<int32>(ETerrainProfilingOperation::Count); ++Index)
	{
		const ETerrainProfilingOperation Operation = static_cast<ETerrainProfilingOperation>(Index);

		const FTerrainProfilingStatistics* Statistics = Snapshot.FindStatistics(Operation);

		if (!Statistics || !Statistics->HasSamples())
		{
			continue;
		}

		Text += FString::Printf(TEXT("%s\n"), GetTerrainProfilingOperationName(Operation));
		Text += FString::Printf(
			TEXT("  Count: %llu\n"),
			static_cast<unsigned long long>(Statistics->SampleCount));
		Text += FString::Printf(
			TEXT("  Avg: %.4f | Max: %.4f ms\n"),
			Statistics->GetAverageDurationMs(),
			Statistics->MaxDurationMs);
		Text += FString::Printf(
			TEXT("  Min: %.4f | Last: %.4f ms\n"),
			Statistics->MinDurationMs,
			Statistics->LastDurationMs);
		Text += FString::Printf(
			TEXT("  Total: %.4f ms\n\n"),
			Statistics->TotalDurationMs);
	}

	return Text;
}

FString SPWGMonitor::BuildMemoryStatisticsText() const
{
	FString Text = TEXT("MEMORY STATISTICS\n\n");

	if (!MonitorSession.IsValid() || !MonitorSession->HasValidMemorySnapshot())
	{
		Text += TEXT("No memory measurements available.\n");

		return Text;
	}

	const FTerrainMemorySnapshot& Snapshot = MonitorSession->GetMemorySnapshot();

	auto ToMiB = [](uint64 Bytes) -> double
	{
		return static_cast<double>(Bytes) / (1024.0 * 1024.0);
	};

	Text += FString::Printf(
		TEXT("Measured allocations: %.3f MiB\n"),
		ToMiB(Snapshot.GetTotalMeasuredBytes()));
	Text += FString::Printf(
		TEXT("Observed peak: %.3f MiB\n\n"),
		ToMiB(MonitorSession->GetPeakMeasuredMemoryBytes()));
	Text += TEXT("CHUNK MEMORY\n\n");
	Text += FString::Printf(
		TEXT("Assigned chunks: %.3f MiB\n"),
		ToMiB(Snapshot.GetAssignedChunkBytes()));
	Text += FString::Printf(
		TEXT("Pooled chunks: %.3f MiB\n\n"),
		ToMiB(Snapshot.GetPooledChunkBytes()));
	Text += FString::Printf(
		TEXT("Noise data: %.3f MiB\n"),
		ToMiB(Snapshot.GetTotalNoiseBytes()));
	Text += FString::Printf(
		TEXT("Visual mesh buffers: %.3f MiB\n"),
		ToMiB(Snapshot.GetTotalVisualMeshBytes()));
	Text += FString::Printf(
		TEXT("Collision mesh buffers: %.3f MiB\n"),
		ToMiB(Snapshot.GetTotalCollisionMeshBytes()));
	Text += FString::Printf(
		TEXT("Cached mesh data: %.3f MiB\n\n"),
		ToMiB(
			Snapshot.AssignedChunks.CachedMeshDataBytes
			+ Snapshot.PooledChunks.CachedMeshDataBytes));
	Text += TEXT("NATIVE INFRASTRUCTURE\n\n");
	Text += FString::Printf(
		TEXT("Manager containers: %.3f MiB\n"),
		ToMiB(Snapshot.ManagerContainerBytes));
	Text += FString::Printf(
		TEXT("Scheduler containers: %.3f MiB\n"),
		ToMiB(Snapshot.SchedulerContainerBytes));
	Text += FString::Printf(
		TEXT("Profiler and request history arrays: %.3f MiB\n\n"),
		ToMiB(Snapshot.ProfilerAllocatedBytes));
	Text += TEXT("TEXTURE ESTIMATES\n\n");
	Text += FString::Printf(
		TEXT("Texture count: %d\n"),
		Snapshot.AssignedChunks.TextureCount
		+ Snapshot.PooledChunks.TextureCount);
	Text += FString::Printf(
		TEXT("Base-level pixel payload: %.3f MiB\n"),
		ToMiB(Snapshot.GetTotalEstimatedTextureBytes()));
	Text += FString::Printf(
		TEXT("Observed texture peak: %.3f MiB\n\n"),
		ToMiB(MonitorSession->GetPeakEstimatedTextureBytes()));
	Text += TEXT("GEOMETRY STATISTICS\n\n");

	const uint64 VisualVertices =
		Snapshot.AssignedChunks.VisualMesh.VertexCount
		+ Snapshot.PooledChunks.VisualMesh.VertexCount;
	const uint64 VisualTriangles =
		Snapshot.AssignedChunks.VisualMesh.GetTriangleCount()
		+ Snapshot.PooledChunks.VisualMesh.GetTriangleCount();
	const uint64 CollisionVertices =
		Snapshot.AssignedChunks.CollisionMesh.VertexCount
		+ Snapshot.PooledChunks.CollisionMesh.VertexCount;
	const uint64 CollisionTriangles =
		Snapshot.AssignedChunks.CollisionMesh.GetTriangleCount()
		+ Snapshot.PooledChunks.CollisionMesh.GetTriangleCount();

	Text += FString::Printf(TEXT("Visual vertices: %llu\n"),static_cast<unsigned long long>(VisualVertices));
	Text += FString::Printf(TEXT("Visual triangles: %llu\n"),static_cast<unsigned long long>(VisualTriangles));
	Text += FString::Printf(TEXT("Collision vertices: %llu\n"),static_cast<unsigned long long>(CollisionVertices));
	Text += FString::Printf(TEXT("Collision triangles: %llu\n\n"),static_cast<unsigned long long>(CollisionTriangles));
	Text += TEXT("Memory refresh: 1 Hz\n");
	Text += TEXT("GPU, cooked physics and untracked temporary allocations excluded.\n");

	return Text;
}

FString SPWGMonitor::BuildAsyncMemoryStatisticsText() const
{
	FString Text = TEXT("ASYNCHRONOUS PAYLOAD MEMORY\n\n");

	if (!MonitorSession.IsValid() || !MonitorSession->HasValidMemorySnapshot())
	{
		Text += TEXT("No asynchronous memory measurements available.\n");

		return Text;
	}

	const FTerrainMemorySnapshot& Memory = MonitorSession->GetMemorySnapshot();

	const FTerrainAsyncMemorySnapshot& AsyncMemory = Memory.AsyncMemory;

	auto ToMiB = [](uint64 Bytes) -> double
	{
		return static_cast<double>(Bytes) / (1024.0 * 1024.0);
	};

	Text += FString::Printf(
		TEXT("Resident measured: %.3f MiB\n"),
		ToMiB(Memory.GetTotalResidentMeasuredBytes()));

	Text += FString::Printf(
		TEXT("Current async: %.3f MiB\n"),
		ToMiB(AsyncMemory.Total.CurrentBytes));

	Text += FString::Printf(
		TEXT("Peak async: %.3f MiB\n"),
		ToMiB(AsyncMemory.Total.PeakBytes));

	Text += FString::Printf(
		TEXT("Cumulative registered: %.3f MiB\n\n"),
		ToMiB(AsyncMemory.Total.TotalRegisteredBytes));

	Text += FString::Printf(
		TEXT("Active payloads: %llu\n"),
		static_cast<unsigned long long>(AsyncMemory.Total.ActivePayloads));

	Text += FString::Printf(
		TEXT("Total registered payloads: %llu\n\n"),
		static_cast<unsigned long long>(AsyncMemory.Total.TotalRegisteredPayloads));

	auto AppendCategory = [&Text, &AsyncMemory, &ToMiB](const TCHAR* Name, ETerrainAsyncMemoryCategory Category)
	{
		const FTerrainAsyncMemoryStatistics& Statistics =
			AsyncMemory.GetStatistics(Category);

		Text += FString::Printf(TEXT("%s\n"), Name);

		Text += FString::Printf(
			TEXT("  Current: %.3f MiB\n"),
			ToMiB(Statistics.CurrentBytes));

		Text += FString::Printf(
			TEXT("  Peak: %.3f MiB\n"),
			ToMiB(Statistics.PeakBytes));

		Text += FString::Printf(
			TEXT("  Active payloads: %llu\n"),
			static_cast<unsigned long long>(Statistics.ActivePayloads));

		Text += FString::Printf(
			TEXT("  Total payloads: %llu\n"),
			static_cast<unsigned long long>(Statistics.TotalRegisteredPayloads));

		Text += FString::Printf(
			TEXT("  Cumulative: %.3f MiB\n\n"),
			ToMiB(Statistics.TotalRegisteredBytes));
	};

	AppendCategory(TEXT("Visual mesh worker input"), ETerrainAsyncMemoryCategory::VisualMeshWorkerInput);

	AppendCategory(TEXT("Collision worker input"), ETerrainAsyncMemoryCategory::CollisionWorkerInput);

	AppendCategory(TEXT("Generated noise results"), ETerrainAsyncMemoryCategory::NoiseResult);

	AppendCategory(TEXT("Generated visual mesh results"), ETerrainAsyncMemoryCategory::VisualMeshResult);

	AppendCategory(TEXT("Generated collision results"), ETerrainAsyncMemoryCategory::CollisionResult);

	Text += TEXT("Async peaks cover the scheduler lifetime.\n");

	return Text;
}



FString SPWGMonitor::BuildRequestStatisticsText() const
{
	FString Text = TEXT("GENERATION REQUEST OUTCOMES\n\n");

	if (!MonitorSession.IsValid() || !MonitorSession->HasValidRequestSnapshot())
	{
		return Text + TEXT("No request tracking data available.\n");
	}

	const FTerrainRequestSnapshot& Requests = MonitorSession->GetRequestSnapshot();

	auto AppendType = [&Text, &Requests](const TCHAR* Name, ETerrainGenerationTaskType Type)
	{
		const FTerrainRequestStatistics& Stats = Requests.GetStatistics(Type);
		const uint64 Applied = Stats.GetOutcomeCount(ETerrainRequestOutcome::Applied);
		const double FinalizedGenerationMs = Stats.AppliedGenerationMs + Stats.DiscardedGenerationMs;
		const double ApplicationRate = Stats.Terminal > 0 ? 100.0 * static_cast<double>(Applied) / static_cast<double>(Stats.Terminal) : 0.0;
		const double DiscardedTimeRate = FinalizedGenerationMs > 0.0 ? 100.0 * Stats.DiscardedGenerationMs / FinalizedGenerationMs : 0.0;

		Text += FString::Printf(TEXT("%s\n"), Name);
		Text += FString::Printf(TEXT("  Enqueued: %llu | Dispatched: %llu\n"), static_cast<unsigned long long>(Stats.Enqueued), static_cast<unsigned long long>(Stats.Dispatched));
		Text += FString::Printf(TEXT("  Worker completed: %llu | Delivered: %llu\n"), static_cast<unsigned long long>(Stats.WorkerCompleted), static_cast<unsigned long long>(Stats.Delivered));
		Text += FString::Printf(TEXT("  Terminal: %llu | Outstanding: %llu\n"), static_cast<unsigned long long>(Stats.Terminal), static_cast<unsigned long long>(Stats.Outstanding));

		for (int32 Index = static_cast<int32>(ETerrainRequestOutcome::Applied); Index < static_cast<int32>(ETerrainRequestOutcome::Count); ++Index)
		{
			const ETerrainRequestOutcome Outcome = static_cast<ETerrainRequestOutcome>(Index);
			Text += FString::Printf(TEXT("    %s: %llu\n"), GetTerrainRequestOutcomeName(Outcome), static_cast<unsigned long long>(Stats.GetOutcomeCount(Outcome)));
		}

		Text += FString::Printf(TEXT("  Terminal before dispatch: %llu\n"), static_cast<unsigned long long>(Stats.TerminalWithoutDispatch));
		Text += FString::Printf(TEXT("  Discarded after generation: %llu\n"), static_cast<unsigned long long>(Stats.DiscardedAfterGeneration));
		Text += FString::Printf(TEXT("  Applied / terminal: %.2f%%\n"), ApplicationRate);
		Text += FString::Printf(TEXT("  All completed worker generation: %.3f ms\n"), Stats.TotalWorkerGenerationMs);
		Text += FString::Printf(TEXT("  Applied generation: %.3f ms | Discarded generation: %.3f ms\n"), Stats.AppliedGenerationMs, Stats.DiscardedGenerationMs);
		Text += FString::Printf(TEXT("  Discarded share of finalized generation time: %.2f%%\n"), DiscardedTimeRate);
		Text += FString::Printf(TEXT("  Average terminal latency: %.3f ms | Max: %.3f ms\n"), Stats.GetAverageTerminalLatencyMs(), Stats.MaxTerminalLatencyMs);
		Text += FString::Printf(TEXT("  Average applied latency: %.3f ms\n\n"), Stats.GetAverageAppliedLatencyMs());
	};

	AppendType(TEXT("Noise requests"), ETerrainGenerationTaskType::Noise);
	AppendType(TEXT("Visual mesh requests"), ETerrainGenerationTaskType::Mesh);
	AppendType(TEXT("Collision requests"), ETerrainGenerationTaskType::Collision);

	Text += FString::Printf(TEXT("Terminal records: %llu | Stored: %d | Not retained: %llu\n"), static_cast<unsigned long long>(Requests.TotalTerminalRecords), Requests.StoredRecords, static_cast<unsigned long long>(Requests.OverwrittenRecords));
	Text += TEXT("Requests are attributed at enqueue. Outstanding requests at stop are not classified as discarded.\n");
	return Text;
}

FString SPWGMonitor::BuildHitchCorrelationText() const
{
	FString Text = TEXT("HITCH / OPERATION CORRELATION\n\n");
	if (!MonitorSession.IsValid())
	{
		return Text;
	}
	const FPWGHitchCorrelationHistory& History = MonitorSession->GetHitchCorrelation();
	if (History.TotalRecords == 0)
	{
		return Text + TEXT("No frame hitches recorded yet.\n");
	}
	Text += FString::Printf(TEXT("Hitches analyzed: %llu | Stored: %d | Overwritten: %llu\n"),
		static_cast<unsigned long long>(History.TotalRecords), History.Records.Num(),
		static_cast<unsigned long long>(History.TotalRecords - static_cast<uint64>(History.Records.Num())));
	Text += FString::Printf(TEXT("Potentially incomplete: %llu | Profiler unavailable: %llu\n"),
		static_cast<unsigned long long>(History.IncompleteRecords), static_cast<unsigned long long>(History.UnavailableRecords));
	Text += FString::Printf(TEXT("Correlation cost avg: %.3f ms | Max: %.3f ms\n\n"),
		History.TotalCorrelationCostMs / static_cast<double>(History.TotalRecords), History.MaxCorrelationCostMs);

	auto AppendHitch = [&Text](const TCHAR* Label, const FPWGHitchCorrelationRecord& Record)
	{
		const FPWGFrameSample& Frame = Record.Hitch.Frame;
		Text += FString::Printf(TEXT("%s - frame %llu | %.3f ms\n"), Label,
			static_cast<unsigned long long>(Frame.FrameNumber), Frame.DurationMs);
		if (!Record.bProfilerAvailable)
		{
			Text += TEXT("Timing profiler unavailable or recording changed; attribution not available.\n\n");
			return;
		}
		if (!Record.bRecordingCoversFrame)
		{
			Text += TEXT("Warning: terrain recording does not cover the whole frame.\n");
		}
		if (Record.bHistoryMayBeIncomplete)
		{
			Text += TEXT("Warning: relevant operation history may have been overwritten.\n");
		}
		const double Coverage = Frame.DurationMs > 0.0 ? 100.0 * Record.AttributedGameThreadMs / Frame.DurationMs : 0.0;
		Text += FString::Printf(TEXT("Measured game-thread coverage: %.3f ms (%.2f%%)\n"), Record.AttributedGameThreadMs, Coverage);
		Text += FString::Printf(TEXT("Unattributed: %.3f ms\n"), Record.UnattributedMs);
		Text += FString::Printf(TEXT("Inclusive sum: %.3f ms | Samples: %d\n"), Record.InclusiveGameThreadMs, Record.GameThreadSampleCount);
		Text += FString::Printf(TEXT("Observed worker overlap: %.3f ms | Samples: %d\n"), Record.ObservedWorkerOverlapMs, Record.ObservedWorkerSampleCount);
		Text += FString::Printf(TEXT("Capture cost: %.3f ms\n\n"), Record.CorrelationCostMs);
		if (!Record.Operations.IsEmpty())
		{
			Text += TEXT("Operation breakdown (sorted by exclusive coverage):\n");
			for (const FPWGHitchOperationStatistics& Entry : Record.Operations)
			{
				Text += FString::Printf(TEXT("  %s | Exclusive: %.3f ms | Inclusive: %.3f ms | Count: %d\n"),
					GetTerrainProfilingOperationName(Entry.Operation), Entry.ExclusiveMs, Entry.InclusiveMs, Entry.SampleCount);
			}
			Text += TEXT("\nLargest individual overlaps (inclusive):\n");
			for (const FPWGHitchOperationOverlap& Overlap : Record.LargestOverlaps)
			{
				const FTerrainProfilingSample& Sample = Overlap.Sample;
				Text += FString::Printf(TEXT("  %s | %.3f ms"), GetTerrainProfilingOperationName(Sample.Operation), Overlap.OverlapMs);
				if (Sample.bHasChunkCoordinate)
				{
					Text += FString::Printf(TEXT(" | Chunk [%d, %d]"), Sample.ChunkCoordinate.X, Sample.ChunkCoordinate.Y);
				}
				if (Sample.LOD != INDEX_NONE) Text += FString::Printf(TEXT(" | LOD %d"), Sample.LOD);
				if (Sample.RequestID != 0) Text += FString::Printf(TEXT(" | Request %llu"), static_cast<unsigned long long>(Sample.RequestID));
				Text += TEXT("\n");
			}
		}
		Text += TEXT("\n");
	};

	AppendHitch(TEXT("Worst hitch"), History.Worst);
	if (History.Latest.Hitch.Frame.Sequence != History.Worst.Hitch.Frame.Sequence)
	{
		AppendHitch(TEXT("Latest hitch"), History.Latest);
	}
	Text += TEXT("Coverage is measured elapsed time, not CPU utilization or proof of causation.\n");
	Text += TEXT("Worker overlap is a partial observation at capture and is not included in frame coverage.\n");
	Text += TEXT("Unattributed includes uninstrumented work and any missing samples.\n");
	return Text;
}

#undef LOCTEXT_NAMESPACE
