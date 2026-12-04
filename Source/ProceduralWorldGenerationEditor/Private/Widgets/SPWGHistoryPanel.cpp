// Developed by Neko Creative Technologies
#include "Widgets/SPWGHistoryPanel.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Monitoring/PWGMonitorSession.h"
#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SCheckBox.h"

namespace
{
	const FLinearColor Colors[] = {FLinearColor(0.25f,0.62f,1.f), FLinearColor(0.35f,0.88f,0.5f), FLinearColor(1.f,0.63f,0.23f), FLinearColor(0.83f,0.45f,0.95f), FLinearColor(0.25f,0.88f,0.88f), FLinearColor(1.f,0.45f,0.45f)};
	const TCHAR* ColorNames[] = {TEXT("Blue"),TEXT("Green"),TEXT("Orange"),TEXT("Purple"),TEXT("Cyan"),TEXT("Red")};
	const TCHAR* RequestNames[] = {TEXT("Noise"),TEXT("Visual mesh"),TEXT("Collision")};
	void AddSeries(TArray<FPWGTimelineSeries>& Out, const TCHAR* Name, bool bStep=false, bool bPointsOnly=false)
	{
		FPWGTimelineSeries S;
		S.Name = Name;
		S.Color = Colors[Out.Num() % UE_ARRAY_COUNT(Colors)];
		S.bStep = bStep;
		S.bPointsOnly = bPointsOnly;
		Out.Add(MoveTemp(S));
	}
	void AddSample(FPWGTimelineSeries& Series, double Time, double Value, double MaxGap)
	{
		if (!FMath::IsFinite(Time) || !FMath::IsFinite(Value) || Value < 0.0) return;
		const bool bGap = !Series.bPointsOnly && !Series.Points.IsEmpty() && Time-Series.Points.Last().TimeSeconds > MaxGap;
		Series.Points.Add({Time, Value, bGap});
	}
	FString StatisticsLine(const FString& Name, TArray<double> Values, const TCHAR* Unit)
	{
		const auto S = FPWGTimelineStatistics::Build(MoveTemp(Values));
		if (!S.Count) return Name + TEXT(": no samples in window\n");
		return FString::Printf(TEXT("%s | n=%d | min %.3f | mean %.3f | median %.3f | P95 %.3f | P99 %.3f | max %.3f %s\n"), *Name,S.Count,S.Min,S.Mean,S.Median,S.P95,S.P99,S.Max,Unit);
	}
}

void SPWGHistoryPanel::Construct(const FArguments& InArgs)
{
	Session = InArgs._MonitorSession;
	check(Session.IsValid());
	for (const TCHAR* Name : {TEXT("Frame duration (ms)"),TEXT("Instantaneous FPS"),TEXT("Sampled pending requests"),TEXT("Sampled outstanding tasks"),TEXT("Reconstructed pending requests"),TEXT("Reconstructed dispatched requests"),TEXT("Measured memory (MiB)"),TEXT("Chunk readiness and residency"),TEXT("Applied request latency (ms)"),TEXT("Worker generation duration (ms)")}) Options.Add(MakeShared<FString>(Name));
	TSharedRef<SHorizontalBox> Range = SNew(SHorizontalBox);
	for (double Seconds : {0.0,1.0,5.0,10.0,30.0,60.0})
	{
		Range->AddSlot().AutoWidth().Padding(2.f)
		[SNew(SButton).Text(FText::FromString(Seconds==0.0 ? FString(TEXT("Full")) : FString::Printf(TEXT("%.0fs"),Seconds))).OnClicked_Lambda([this,Seconds]() { WindowSeconds=Seconds; Pan=1.f; Refresh(true); return FReply::Handled(); })];
	}
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f,4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)
			[
				SNew(SComboBox<TSharedPtr<FString>>).OptionsSource(&Options).InitiallySelectedItem(Options[0])
				.OnGenerateWidget_Lambda([](TSharedPtr<FString> Item) { return SNew(STextBlock).Text(FText::FromString(Item.IsValid()?*Item:FString())); })
				.OnSelectionChanged_Lambda([this](TSharedPtr<FString> Item,ESelectInfo::Type) { const int32 Index=Options.IndexOfByKey(Item); if (Index!=INDEX_NONE) { Metric=Index; Refresh(true); } })
				[SNew(STextBlock).Text(this,&SPWGHistoryPanel::GetMetricText)]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.f,2.f)
			[SNew(SCheckBox).IsChecked_Lambda([this]() { return bLogScale?ECheckBoxState::Checked:ECheckBoxState::Unchecked; }).OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bLogScale=State==ECheckBoxState::Checked; Refresh(true); })[SNew(STextBlock).Text(FText::FromString(TEXT("Log(1+y) scale")))]]
		]
		+ SVerticalBox::Slot().AutoHeight()[Range]
		+ SVerticalBox::Slot().AutoHeight().Padding(2.f,4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(TEXT("Pan: ")))]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(SSlider).Value_Lambda([this]() { return Pan; }).IsEnabled_Lambda([this]() { return WindowSeconds>0.0 && Session->GetSessionDuration()>WindowSeconds; }).OnValueChanged_Lambda([this](float Value) { Pan=FMath::Clamp(Value,0.f,1.f); Refresh(true); })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4.f,0.f)[SNew(SButton).Text(FText::FromString(TEXT("Latest"))).OnClicked_Lambda([this]() { Pan=1.f; Refresh(true); return FReply::Handled(); })]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f,4.f)[SNew(STextBlock).AutoWrapText(true).Text(this,&SPWGHistoryPanel::GetStatusText)]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(320.f)[SAssignNew(Graph,SPWGTimelineGraph)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f,4.f)[SNew(STextBlock).AutoWrapText(true).Text(this,&SPWGHistoryPanel::GetLegendText)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f,6.f)[SNew(STextBlock).AutoWrapText(true).Text(this,&SPWGHistoryPanel::GetCursorText)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f,8.f)[SNew(STextBlock).Font(FAppStyle::GetFontStyle("HeadingExtraSmall")).Text(FText::FromString(TEXT("Visible interval statistics")))]
		+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).AutoWrapText(true).Text(this,&SPWGHistoryPanel::GetStatisticsText)]
	];
	Refresh(true);
}

FText SPWGHistoryPanel::GetMetricText() const
{
	return Options.IsValidIndex(Metric) ? FText::FromString(*Options[Metric]) : FText::GetEmpty();
}

void SPWGHistoryPanel::Refresh(bool bForce)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_HistoryRefresh);
	if (!Graph.IsValid()) return;
	const auto& Info=Session->GetRecordingInfo();
	const bool bActive=Session->IsSessionActive();
	if (!bForce && !bActive && !bPreviouslyActive && LastRecordingID==Info.RecordingID) return;
	if (LastRecordingID!=Info.RecordingID) { Graph->ClearSelection(); Pan=1.f; }
	LastRecordingID=Info.RecordingID;
	bPreviouslyActive=bActive;
	const double Duration=FMath::Max(0.001,Session->GetSessionDuration());
	const double Width=WindowSeconds>0.0 ? FMath::Min(WindowSeconds,Duration) : Duration;
	const double Start=(Duration-Width)*static_cast<double>(Pan);
	const double End=Start+Width;
	TArray<FPWGTimelineSeries> Series;
	TArray<FPWGTimelineHitchMarker> Markers;
	FString Status, Statistics;
	if (Info.IsValid())
	{
		BuildSeries(Start,End,Series,Status,Statistics);
		const auto& H=Session->GetHitchCorrelation();
		auto AddMarker=[&](const FPWGHitchCorrelationRecord& R) { Markers.Add({R.Hitch.Frame.StartTimeSeconds-Info.StartTimeSeconds,R.Hitch.Frame.EndTimeSeconds-Info.StartTimeSeconds,R.Hitch.Frame.FrameNumber}); };
		for (const auto& R : H.Records) AddMarker(R);
		if (H.TotalRecords && !H.Records.ContainsByPredicate([&H](const auto& R){ return R.Hitch.Frame.Sequence==H.Worst.Hitch.Frame.Sequence; })) AddMarker(H.Worst);
		Status+=FString::Printf(TEXT("\nWindow %.3f - %.3f s / %.3f s. Red bands: retained hitch intervals (%d of %llu)."),Start,End,Duration,Markers.Num(),static_cast<unsigned long long>(H.TotalRecords));
	}
	else Status=TEXT("Start a recording to populate the history.");
	FString Legend;
	for (int32 I=0;I<Series.Num();++I) { if (I) Legend+=TEXT("    |    "); Legend+=FString::Printf(TEXT("%s: %s"),ColorNames[I%UE_ARRAY_COUNT(ColorNames)],*Series[I].Name); }
	StatusText=FText::FromString(Status);
	LegendText=FText::FromString(Legend);
	StatisticsText=FText::FromString(Statistics);
	Graph->SetData(MoveTemp(Series),MoveTemp(Markers),Start,End,bLogScale);
}

void SPWGHistoryPanel::BuildSeries(double Start,double End,TArray<FPWGTimelineSeries>& OutSeries,FString& OutStatus,FString& OutStatistics) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_HistoryBuildSeries);
	const double Origin=Session->GetRecordingInfo().StartTimeSeconds;
	const auto& History=Session->GetTimelineHistory();
	const TCHAR* Unit=TEXT("");
	bool bPercentiles=true;
	if (Metric<=1)
	{
		TArray<FPWGFrameSample> Frames;
		Session->GetFrameProfiler().CopyRecentFrames(Frames);
		AddSeries(OutSeries,Metric==0?TEXT("Frame duration (ms)"):TEXT("Instantaneous FPS"));
		uint64 PreviousSequence=0;
		double PreviousEnd=0.0;
		for (const auto& F:Frames)
		{
			if (!FMath::IsFinite(F.DurationMs) || F.DurationMs<=0.0) continue;
			const bool bBreak=PreviousSequence!=0 && (F.Sequence!=PreviousSequence+1 || F.StartTimeSeconds-PreviousEnd>0.000001);
			OutSeries[0].Points.Add({F.EndTimeSeconds-Origin,Metric==0?F.DurationMs:1000.0/F.DurationMs,bBreak});
			PreviousSequence=F.Sequence;
			PreviousEnd=F.EndTimeSeconds;
		}
		OutStatus=FString::Printf(TEXT("Retained frames: %d / %llu. Samples are positioned at frame end; gaps are not connected across paused or missing frames."),Frames.Num(),static_cast<unsigned long long>(Session->GetFrameSnapshot().TotalFrames));
		if (!Frames.IsEmpty()) OutStatus+=FString::Printf(TEXT(" Retained range %.3f - %.3f s."),Frames[0].StartTimeSeconds-Origin,Frames.Last().EndTimeSeconds-Origin);
		Unit=Metric==0?TEXT("ms"):TEXT("FPS");
		if (Metric==1) OutStatus+=TEXT(" FPS here is 1000 / individual frame ms, not the session's aggregate FPS.");
		if (Metric==0)
		{
			double Sum=0.0; int32 Count=0, Hitches=0;
			for (const auto& F:Frames) if (F.EndTimeSeconds-Origin>=Start && F.EndTimeSeconds-Origin<=End && F.DurationMs>0.0 && FMath::IsFinite(F.DurationMs)) { Sum+=F.DurationMs; ++Count; if (F.bIsHitch) ++Hitches; }
			if (Count && Sum>0.0) OutStatistics+=FString::Printf(TEXT("Aggregate FPS: %.2f | Hitches: %d | Frames: %d\n"),1000.0*Count/Sum,Hitches,Count);
		}
	}
	else if (Metric==2 || Metric==3 || Metric==7)
	{
		if (Metric==7) for (const TCHAR* Name:{TEXT("Assigned"),TEXT("Visible"),TEXT("Noise ready"),TEXT("Visual ready"),TEXT("Collision ready"),TEXT("Pooled")}) AddSeries(OutSeries,Name);
		else { for (const TCHAR* Name:RequestNames) AddSeries(OutSeries,Name); if (Metric==3) AddSeries(OutSeries,TEXT("Completed results")); }
		for (const auto& S:History.Terrain)
		{
			if (Metric==7) { const int32 V[]={S.Assigned,S.Visible,S.NoiseReady,S.VisualReady,S.CollisionReady,S.Pooled}; for (int32 I=0;I<6;++I) AddSample(OutSeries[I],S.TimeSeconds,V[I],0.65); }
			else { for (int32 I=0;I<3;++I) AddSample(OutSeries[I],S.TimeSeconds,Metric==2?S.Pending[I]:S.Outstanding[I],0.65); if (Metric==3) AddSample(OutSeries[3],S.TimeSeconds,S.CompletedResults,0.65); }
		}
		OutStatus=FString::Printf(TEXT("Terrain snapshots: %d retained; %llu removed by graph history limit. Nominal 5 Hz. Values between samples are visual guides, not measured queue events."),History.Terrain.Num(),static_cast<unsigned long long>(History.DroppedTerrain));
		Unit=TEXT("count");
	}
	else if (Metric==6)
	{
		for (const TCHAR* Name:{TEXT("Total measured"),TEXT("Resident"),TEXT("Current async"),TEXT("Texture estimate (separate)")}) AddSeries(OutSeries,Name);
		for (const auto& S:History.Memory)
		{
			const uint64 V[]={S.MeasuredBytes,S.ResidentBytes,S.AsyncBytes,S.TextureBytes};
			for (int32 I=0;I<4;++I) AddSample(OutSeries[I],S.TimeSeconds,static_cast<double>(V[I])/1048576.0,2.5);
		}
		OutStatus=FString::Printf(TEXT("Memory snapshots: %d retained; %llu removed by graph history limit. Nominal 1 Hz. Texture estimates are excluded from measured allocations; GPU/physics allocations are not tracked."),History.Memory.Num(),static_cast<unsigned long long>(History.DroppedMemory));
		Unit=TEXT("MiB");
	}
	else
	{
		FTerrainRequestSnapshot RequestSnapshot;
		TArray<FTerrainRequestRecord> Records;
		Session->CopyTimelineRequests(RequestSnapshot,Records);
		uint64 Outstanding=0;
		for (const auto& S:RequestSnapshot.Statistics) Outstanding+=S.Outstanding;
		const bool bOccupancy=Metric==4 || Metric==5;
		for (const TCHAR* Name:RequestNames) AddSeries(OutSeries,Name,bOccupancy,!bOccupancy);
		if (bOccupancy)
		{
			if (!Records.IsEmpty()) for (int32 I=0;I<3;++I) PWGTimeline::BuildRequestOccupancy(Records,static_cast<ETerrainGenerationTaskType>(I),Origin,Metric==5,OutSeries[I].Points);
			OutStatus=FString::Printf(TEXT("Reconstructed from %d / %llu terminal records; %llu requests still outstanding at the snapshot. Lower-bound view of retained finalized requests only; excludes work enqueued outside recording. %s"),Records.Num(),static_cast<unsigned long long>(RequestSnapshot.TotalTerminalRecords),static_cast<unsigned long long>(Outstanding),Metric==4?TEXT("Enqueue to dispatch (or cancellation before dispatch). "):TEXT("Dispatch to terminal outcome, including result waiting/submission. "));
			bPercentiles=false; // Event-point percentiles are not time-weighted queue percentiles.
			Unit=TEXT("count");
		}
		else
		{
			for (const auto& R:Records)
			{
				const int32 I=static_cast<int32>(R.Type);
				if (!OutSeries.IsValidIndex(I)) continue;
				if (Metric==8 && R.Outcome==ETerrainRequestOutcome::Applied) AddSample(OutSeries[I],R.TerminalTimeSeconds-Origin,R.GetLatencyMs(),0.0);
				else if (Metric==9 && R.bWorkerCompleted) AddSample(OutSeries[I],R.WorkerEndTimeSeconds-Origin,R.GetGenerationDurationMs(),0.0);
			}
			for (auto& S:OutSeries) S.Points.Sort([](const FPWGTimelinePoint& A,const FPWGTimelinePoint& B){return A.TimeSeconds<B.TimeSeconds;});
			OutStatus=FString::Printf(TEXT("Retained terminal requests: %d / %llu. %s. Each point is one recorded request; outstanding and overwritten records are excluded."),Records.Num(),static_cast<unsigned long long>(RequestSnapshot.TotalTerminalRecords),Metric==8?TEXT("Applied request latency at terminal time"):TEXT("Completed worker duration at worker end, including discarded results"));
			Unit=TEXT("ms");
		}
	}
	for (const auto& S:OutSeries)
	{
		TArray<FPWGTimelinePoint> Clipped;
		PWGTimeline::ClipSeries(S,Start,End,Clipped);
		if (bPercentiles)
		{
			TArray<double> Values;
			for (const auto& P:Clipped) Values.Add(P.Value);
			OutStatistics+=StatisticsLine(S.Name,MoveTemp(Values),Unit);
		}
		else if (!Clipped.IsEmpty())
		{
			double Peak=0.0, Area=0.0;
			for (int32 I=0;I<Clipped.Num();++I) { Peak=FMath::Max(Peak,Clipped[I].Value); if (I>0) Area+=(Clipped[I].TimeSeconds-Clipped[I-1].TimeSeconds)*Clipped[I-1].Value; }
			OutStatistics+=FString::Printf(TEXT("%s | reconstructed peak %.0f | time-weighted mean %.3f\n"),*S.Name,Peak,Area/(End-Start));
		}
	}
}
