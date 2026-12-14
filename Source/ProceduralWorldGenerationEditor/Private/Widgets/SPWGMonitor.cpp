// Developed by Neko Creative Technologies

#include "Widgets/SPWGMonitor.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Widgets/SPWGHistoryPanel.h"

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
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/SHeaderRow.h"
#include "Widgets/Views/STableRow.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"

#define LOCTEXT_NAMESPACE "SPWGMonitor"

namespace
{
	struct FPWGDashboardCell
	{
		FString Text;
		double Number = 0.0;
		bool bNumeric = false;
		bool bMissing = false;

		FPWGDashboardCell() = default;
		FPWGDashboardCell(const TCHAR* InText) : Text(InText) {}
		FPWGDashboardCell(FString InText) : Text(MoveTemp(InText)) {}
		bool operator==(const FPWGDashboardCell& Other) const
		{
			return Text == Other.Text && Number == Other.Number && bNumeric == Other.bNumeric && bMissing == Other.bMissing;
		}
	};

	FPWGDashboardCell NumberCell(double Value, int32 Precision = 3)
	{
		FPWGDashboardCell Cell(Precision == 1 ? FString::Printf(TEXT("%.1f"), Value)
			: (Precision == 4 ? FString::Printf(TEXT("%.4f"), Value) : FString::Printf(TEXT("%.3f"), Value)));
		Cell.Number = Value;
		Cell.bNumeric = true;
		return Cell;
	}

	FPWGDashboardCell CountCell(uint64 Value)
	{
		FPWGDashboardCell Cell(FString::Printf(TEXT("%llu"), static_cast<unsigned long long>(Value)));
		Cell.Number = static_cast<double>(Value);
		Cell.bNumeric = true;
		return Cell;
	}

	FPWGDashboardCell MissingCell()
	{
		FPWGDashboardCell Cell(TEXT("--"));
		Cell.bMissing = true;
		return Cell;
	}

	FPWGDashboardCell LODCell(int32 LOD)
	{
		return LOD == INDEX_NONE ? MissingCell() : CountCell(static_cast<uint64>(LOD));
	}

	FPWGDashboardCell MiBCell(uint64 Bytes)
	{
		return NumberCell(static_cast<double>(Bytes) / 1048576.0);
	}

	FPWGDashboardCell FlagCell(bool bValue) { return bValue ? TEXT("Yes") : TEXT("No"); }

	struct FPWGDashboardRow
	{
		FString Key;
		TArray<FPWGDashboardCell> Cells;
		bool operator==(const FPWGDashboardRow& Other) const { return Key == Other.Key && Cells == Other.Cells; }
	};

	struct FPWGDashboardColumn
	{
		const TCHAR* Label;
		float Width = 1.f;
	};

	using FPWGDashboardRowPtr = TSharedPtr<FPWGDashboardRow>;

	class SPWGDashboardRow : public SMultiColumnTableRow<FPWGDashboardRowPtr>
	{
	public:
		SLATE_BEGIN_ARGS(SPWGDashboardRow) {}
			SLATE_ARGUMENT(FPWGDashboardRowPtr, Item)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args, const TSharedRef<STableViewBase>& Owner)
		{
			RowData = Args._Item;
			FSuperRowType::Construct(FTableRowArgs().Padding(FMargin(4.f, 2.f)), Owner);
		}

		virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& ColumnName) override
		{
			const FString ID = ColumnName.ToString();
			const int32 Index = FCString::Atoi(*ID + 1);
			const FString Value = RowData.IsValid() && RowData->Cells.IsValidIndex(Index) ? RowData->Cells[Index].Text : FString();
			return SNew(STextBlock).Text(FText::FromString(Value)).ToolTipText(FText::FromString(Value)).Clipping(EWidgetClipping::ClipToBounds);
		}
	private:
		FPWGDashboardRowPtr RowData;
	};

	// Source rows are value snapshots, not references into the monitor's mutable arrays.
	class SPWGDashboardTable : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPWGDashboardTable) : _SortColumn(0), _Descending(false), _Searchable(false) {}
			SLATE_ARGUMENT(TArray<FPWGDashboardColumn>, Columns)
			SLATE_ARGUMENT(int32, SortColumn)
			SLATE_ARGUMENT(bool, Descending)
			SLATE_ARGUMENT(bool, Searchable)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			check(!Args._Columns.IsEmpty());
			ColumnCount = Args._Columns.Num();
			SortColumn = FMath::Clamp(Args._SortColumn, 0, ColumnCount - 1);
			SortMode = Args._Descending ? EColumnSortMode::Descending : EColumnSortMode::Ascending;
			TSharedRef<SHeaderRow> Header = SNew(SHeaderRow);
			for (int32 Index = 0; Index < Args._Columns.Num(); ++Index)
			{
				const FPWGDashboardColumn& Column = Args._Columns[Index];
				Header->AddColumn(SHeaderRow::Column(FName(*FString::Printf(TEXT("C%d"), Index)))
					.DefaultLabel(FText::FromString(Column.Label)).FillWidth(Column.Width)
					.SortMode_Lambda([this, Index]() { return SortColumn == Index ? SortMode : EColumnSortMode::None; })
					.OnSort_Lambda([this, Index](EColumnSortPriority::Type, const FName&, EColumnSortMode::Type Mode)
					{
						SortColumn = Index;
						SortMode = Mode == EColumnSortMode::None ? EColumnSortMode::Ascending : Mode;
						RebuildVisibleRows();
					}));
			}
			ChildSlot
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
				[
					SNew(SSearchBox).Visibility(Args._Searchable ? EVisibility::Visible : EVisibility::Collapsed)
					.HintText(FText::FromString(TEXT("Filter rows...")))
					.OnTextChanged_Lambda([this](const FText& Text) { Filter = Text.ToString(); RebuildVisibleRows(); })
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SAssignNew(ListView, SListView<FPWGDashboardRowPtr>)
					.ListItemsSource(&VisibleRows).HeaderRow(Header)
					.SelectionMode(ESelectionMode::Single)
					.OnGenerateRow_Lambda([](FPWGDashboardRowPtr Row, const TSharedRef<STableViewBase>& Owner) -> TSharedRef<ITableRow>
					{
						return SNew(SPWGDashboardRow, Owner).Item(Row);
					})
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
				[
					SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("%d / %d rows"), VisibleRows.Num(), Rows.Num())); })
				]
			];
		}

		void SetRows(TArray<FPWGDashboardRow> InRows)
		{
			InRows.RemoveAll([this](const FPWGDashboardRow& Row) { return !ensureMsgf(Row.Cells.Num() == ColumnCount, TEXT("PWG dashboard row column count mismatch")); });
			if (Rows == InRows) return;
			Rows = MoveTemp(InRows);
			RebuildVisibleRows();
		}

		FString GetSelectedKey() const
		{
			if (ListView.IsValid())
			{
				const TArray<FPWGDashboardRowPtr> Selected = ListView->GetSelectedItems();
				if (!Selected.IsEmpty() && Selected[0].IsValid()) return Selected[0]->Key;
			}
			return FString();
		}

	private:
		TArray<FPWGDashboardRow> Rows;
		TArray<FPWGDashboardRowPtr> VisibleRows;
		TSharedPtr<SListView<FPWGDashboardRowPtr>> ListView;
		FString Filter;
		int32 ColumnCount = 0;
		int32 SortColumn = 0;
		EColumnSortMode::Type SortMode = EColumnSortMode::Ascending;

		void RebuildVisibleRows()
		{
			if (!ListView.IsValid()) return;
			const FString SelectedKey = GetSelectedKey();
			TMap<FString, FPWGDashboardRowPtr> PreviousRows;
			PreviousRows.Reserve(VisibleRows.Num());
			for (const FPWGDashboardRowPtr& Row : VisibleRows) PreviousRows.Add(Row->Key, Row);
			ListView->ClearSelection();
			VisibleRows.Reset();
			for (const FPWGDashboardRow& Row : Rows)
			{
				if (!Filter.IsEmpty() && !Row.Cells.ContainsByPredicate([this](const FPWGDashboardCell& Cell) { return Cell.Text.Contains(Filter); })) continue;
				const FPWGDashboardRowPtr* Existing = PreviousRows.Find(Row.Key);
				VisibleRows.Add(Existing && **Existing == Row ? *Existing : MakeShared<FPWGDashboardRow>(Row));
			}
			VisibleRows.Sort([this](const FPWGDashboardRowPtr& A, const FPWGDashboardRowPtr& B)
			{
				const FPWGDashboardCell& Left = A->Cells[SortColumn];
				const FPWGDashboardCell& Right = B->Cells[SortColumn];
				if (Left.bMissing != Right.bMissing) return !Left.bMissing;
				const int32 Compare = Left.bNumeric && Right.bNumeric
					? (Left.Number < Right.Number ? -1 : (Left.Number > Right.Number ? 1 : 0))
					: Left.Text.Compare(Right.Text, ESearchCase::IgnoreCase);
				if (Compare == 0) return A->Key.Compare(B->Key, ESearchCase::CaseSensitive) < 0;
				return SortMode == EColumnSortMode::Descending ? Compare > 0 : Compare < 0;
			});
			ListView->RequestListRefresh();
			if (!SelectedKey.IsEmpty())
			{
				if (const FPWGDashboardRowPtr* Selected = VisibleRows.FindByPredicate([&SelectedKey](const FPWGDashboardRowPtr& Row) { return Row->Key == SelectedKey; }))
				{
					ListView->SetSelection(*Selected, ESelectInfo::Direct);
				}
			}
		}
	};

	FString RecordingRoot()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("ProceduralWorldGeneration/Profiling"));
	}

	FReply OpenRecordingFolder(const FString& Path)
	{
		if (!Path.IsEmpty() && IFileManager::Get().DirectoryExists(*Path)) FPlatformProcess::ExploreFolder(*Path);
		return FReply::Handled();
	}

	const TCHAR* DashboardPageNames[] = { TEXT("Overview"), TEXT("Frames"), TEXT("Generation"), TEXT("Operations"), TEXT("Memory"), TEXT("Streaming"), TEXT("Recordings"), TEXT("History") };
}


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
	TSharedRef<SHorizontalBox> Navigation = SNew(SHorizontalBox);
	for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(DashboardPageNames)); ++Index)
	{
		Navigation->AddSlot().FillWidth(1.f).Padding(1.f)
		[
			SNew(SButton).HAlign(HAlign_Center)
			.Text(FText::FromString(DashboardPageNames[Index]))
			.ButtonColorAndOpacity_Lambda([this, Index]() { return FSlateColor(Index == ActivePage ? FLinearColor(0.35f, 0.58f, 0.88f) : FLinearColor::White); })
			.OnClicked_Lambda([this, Index]() { SwitchPage(Index); return FReply::Handled(); })
		];
	}
	TSharedRef<SWidget> Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Navigation]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 6.f, 0.f, 0.f)
		[
			SAssignNew(PageHost, SBox)
		];
	SwitchPage(ActivePage);
	return Content;
}

void SPWGMonitor::SwitchPage(int32 Index)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_DashboardSwitchPage);
	check(IsInGameThread());
	if (!PageHost.IsValid() || Index < 0 || Index >= static_cast<int32>(UE_ARRAY_COUNT(DashboardPageNames))) return;
	if (bPageBuilt && ActivePage == Index) return;
	bPageBuilt = true;
	PageRefreshers.Reset();
	ActivePage = Index;
	PageHost->SetContent(BuildPage());
	RefreshPage();
}

void SPWGMonitor::RefreshPage()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_DashboardRefreshPage);
	for (const TFunction<void()>& Refresh : PageRefreshers) Refresh();
}

TSharedRef<SWidget> SPWGMonitor::BuildPage()
{
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
	auto Heading = [&Body](const TCHAR* Label)
	{
		Body->AddSlot().AutoHeight().Padding(0.f, 12.f, 0.f, 5.f)
		[SNew(STextBlock).Font(FAppStyle::GetFontStyle("HeadingExtraSmall")).Text(FText::FromString(Label))];
	};
	auto Note = [&Body](const TCHAR* Label)
	{
		Body->AddSlot().AutoHeight().Padding(0.f, 3.f)
		[SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Text(FText::FromString(Label))];
	};
	auto LiveText = [&Body](TFunction<FString()> Provider)
	{
		Body->AddSlot().AutoHeight().Padding(0.f, 4.f)
		[SNew(STextBlock).AutoWrapText(true).Text_Lambda([Provider = MoveTemp(Provider)]() { return FText::FromString(Provider()); })];
	};
	auto Table = [this, &Body](TArray<FPWGDashboardColumn> Columns, TFunction<TArray<FPWGDashboardRow>()> Provider, float Height, int32 Sort = 0, bool bDescending = false, bool bSearch = false)
	{
		TSharedRef<SPWGDashboardTable> Widget = SNew(SPWGDashboardTable).Columns(MoveTemp(Columns)).SortColumn(Sort).Descending(bDescending).Searchable(bSearch);
		Body->AddSlot().AutoHeight().Padding(0.f, 3.f)[SNew(SBox).HeightOverride(Height)[Widget]];
		PageRefreshers.Add([Widget, Provider = MoveTemp(Provider)]() { Widget->SetRows(Provider()); });
		return Widget;
	};
	auto Details = [&Body](const TCHAR* Label, TFunction<FString()> Provider)
	{
		Body->AddSlot().AutoHeight().Padding(0.f, 8.f)
		[
			SNew(SExpandableArea).AreaTitle(FText::FromString(Label)).InitiallyCollapsed(true)
			.BodyContent()
			[SNew(STextBlock).AutoWrapText(true).Text_Lambda([Provider = MoveTemp(Provider)]() { return FText::FromString(Provider()); })]
		];
	};

	if (ActivePage == 0)
	{
		Heading(TEXT("Performance overview"));
		LiveText([this]()
		{
			const auto& Info = MonitorSession->GetRecordingInfo();
			if (!Info.IsValid()) return FString(TEXT("Select a terrain manager and start recording, or start PIE with automatic recording enabled."));
			return FString::Printf(TEXT("%s | %s | %s\nExport: %s"), Info.bCompleted ? TEXT("Last completed recording") : TEXT("Active recording"), *Info.WorldName, *Info.ManagerName, *MonitorSession->GetExportStatusText());
		});
		auto Metric = [](const TCHAR* Label, TFunction<FString()> Value) -> TSharedRef<SWidget>
		{
			return SNew(SBorder).Padding(12.f).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Text(FText::FromString(Label))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f)[SNew(STextBlock).Font(FAppStyle::GetFontStyle("HeadingExtraSmall")).Text_Lambda([Value = MoveTemp(Value)]() { return FText::FromString(Value()); })]
			];
		};
		Body->AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)[Metric(TEXT("Recent FPS"), [this]() { const auto& F = MonitorSession->GetFrameSnapshot(); return F.TotalFrames ? FString::Printf(TEXT("%.1f"), F.RecentAverageFPS) : FString(TEXT("--")); })]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)[Metric(TEXT("Worst frame"), [this]() { const auto& F = MonitorSession->GetFrameSnapshot(); return F.TotalFrames ? FString::Printf(TEXT("%.2f ms"), F.MaxFrameTimeMs) : FString(TEXT("--")); })]
		];
		Body->AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)[Metric(TEXT("Tracked memory / observed peak"), [this]() { return MonitorSession->HasValidMemorySnapshot() ? FString::Printf(TEXT("%.2f / %.2f MiB"), MonitorSession->GetMemorySnapshot().GetTotalMeasuredBytes() / 1048576.0, MonitorSession->GetPeakMeasuredMemoryBytes() / 1048576.0) : FString(TEXT("--")); })]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)[Metric(TEXT("Hitches"), [this]() { const auto& F = MonitorSession->GetFrameSnapshot(); return F.TotalFrames ? CountCell(F.TotalHitches).Text : FString(TEXT("--")); })]
		];
		Body->AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)[Metric(TEXT("Assigned chunks"), [this]() { return MonitorSession->HasValidSnapshot() ? FString::FromInt(MonitorSession->GetSnapshot().AssignedChunkCount) : FString(TEXT("--")); })]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)[Metric(TEXT("Applied requests"), [this]() { uint64 Total = 0; if (!MonitorSession->HasValidRequestSnapshot()) return FString(TEXT("--")); for (const auto& Stats : MonitorSession->GetRequestSnapshot().Statistics) Total += Stats.GetOutcomeCount(ETerrainRequestOutcome::Applied); return CountCell(Total).Text; })]
		];
		Note(TEXT("Metrics refer to the current or last completed recording. Select a page for detailed statistics."));
	}
	else if (ActivePage == 1)
	{
		Heading(TEXT("Frame performance"));
		Table({{TEXT("Metric"),2.f},{TEXT("Value"),1.f}}, [this]()
		{
			TArray<FPWGDashboardRow> Rows;
			const auto& F = MonitorSession->GetFrameSnapshot();
			if (!F.TotalFrames) return Rows;
			auto Add = [&Rows](const TCHAR* Name, FPWGDashboardCell Cell) { Rows.Add({Name,{Name,MoveTemp(Cell)}}); };
			Add(TEXT("Recent FPS"),NumberCell(F.RecentAverageFPS,1)); Add(TEXT("Average FPS"),NumberCell(F.AverageFPS,1));
			Add(TEXT("Last frame (ms)"),NumberCell(F.LastFrameTimeMs)); Add(TEXT("Recent average (ms)"),NumberCell(F.RecentAverageFrameTimeMs));
			Add(TEXT("Average frame (ms)"),NumberCell(F.AverageFrameTimeMs)); Add(TEXT("Minimum frame (ms)"),NumberCell(F.MinFrameTimeMs)); Add(TEXT("Maximum frame (ms)"),NumberCell(F.MaxFrameTimeMs));
			Add(TEXT("Recorded frames"),CountCell(F.TotalFrames)); Add(TEXT("Stored frames"),CountCell(F.StoredFrames)); Add(TEXT("Hitches"),CountCell(F.TotalHitches));
			Add(TEXT("Hitch threshold (ms)"),NumberCell(F.HitchThresholdMs)); Add(TEXT("Hitch percentage (%)"),NumberCell(F.GetHitchPercentage())); Add(TEXT("Total hitch time (ms)"),NumberCell(F.TotalHitchTimeMs));
			return Rows;
		}, 380.f);
		Heading(TEXT("Retained hitch correlations"));
		Note(TEXT("Select a hitch to inspect its measured coverage. Without a selection, the worst and latest hitches are shown."));
		const auto HitchTable = Table({{TEXT("Frame"),1.2f},{TEXT("Frame ms"),1.f},{TEXT("Covered ms"),1.f},{TEXT("Unattributed ms"),1.3f},{TEXT("Coverage"),1.5f}}, [this]()
		{
			TArray<FPWGDashboardRow> Rows;
			const auto& H = MonitorSession->GetHitchCorrelation();
			const FString Prefix = MonitorSession->GetRecordingInfo().RecordingID.ToString() + TEXT(":");
			auto Add = [&Rows,&Prefix](const FPWGHitchCorrelationRecord& R)
			{
				Rows.Add({Prefix + CountCell(R.Hitch.Frame.Sequence).Text, {CountCell(R.Hitch.Frame.FrameNumber), NumberCell(R.Hitch.Frame.DurationMs), R.bProfilerAvailable ? NumberCell(R.AttributedGameThreadMs) : MissingCell(), R.bProfilerAvailable ? NumberCell(R.UnattributedMs) : MissingCell(), !R.bProfilerAvailable ? TEXT("Unavailable") : (R.HasCompleteAvailableHistory() ? TEXT("Available") : TEXT("Partial"))}});
			};
			for (const auto& Record : H.Records) Add(Record);
			if (H.TotalRecords && !H.Records.ContainsByPredicate([&H](const auto& Record) { return Record.Hitch.Frame.Sequence == H.Worst.Hitch.Frame.Sequence; })) Add(H.Worst);
			return Rows;
		}, 280.f, 1, true, true);
		LiveText([this, HitchTable]()
		{
			const FString Key = HitchTable->GetSelectedKey();
			if (Key.IsEmpty()) return BuildHitchCorrelationText();
			const FString Prefix = MonitorSession->GetRecordingInfo().RecordingID.ToString() + TEXT(":");
			const auto& H = MonitorSession->GetHitchCorrelation();
			if (!Key.StartsWith(Prefix)) return BuildHitchCorrelationText();
			const uint64 Sequence = static_cast<uint64>(FCString::Atoi64(*Key + Prefix.Len()));
			const auto* Selected = H.Records.FindByPredicate([Sequence](const auto& Record) { return Record.Hitch.Frame.Sequence == Sequence; });
			if (!Selected && H.TotalRecords && Sequence == H.Worst.Hitch.Frame.Sequence) Selected = &H.Worst;
			return BuildHitchCorrelationText(Selected);
		});
		Details(TEXT("Additional frame and hitch statistics"), [this]() { return BuildFrameStatisticsText() + TEXT("\n") + BuildHitchStatisticsText(); });
	}
	else if (ActivePage == 2)
	{
		Heading(TEXT("Scheduler"));
		Table({{TEXT("Request type"),2.f},{TEXT("Pending"),1.f},{TEXT("Outstanding"),1.f}}, [this]()
		{
			TArray<FPWGDashboardRow> Rows;
			if (!MonitorSession->HasValidSnapshot()) return Rows;
			const auto& S = MonitorSession->GetSnapshot().SchedulerData;
			Rows.Add({TEXT("Noise"),{TEXT("Noise"),CountCell(S.PendingNoiseTasks),CountCell(S.ActiveNoiseTasks)}});
			Rows.Add({TEXT("Mesh"),{TEXT("Visual mesh"),CountCell(S.PendingMeshTasks),CountCell(S.ActiveMeshTasks)}});
			Rows.Add({TEXT("Collision"),{TEXT("Collision"),CountCell(S.PendingCollisionTasks),CountCell(S.ActiveCollisionTasks)}});
			return Rows;
		}, 130.f);
		LiveText([this]() { return MonitorSession->HasValidSnapshot() ? FString::Printf(TEXT("Completed results awaiting submission: %d"),MonitorSession->GetSnapshot().SchedulerData.CompletedResults) : FString(TEXT("No scheduler snapshot available.")); });
		Heading(TEXT("Generation pipeline — average stage duration (ms)"));
		Table({{TEXT("Stage"),2.f},{TEXT("Noise"),1.f},{TEXT("Visual mesh"),1.f},{TEXT("Collision"),1.f}}, [this]()
		{
			TArray<FPWGDashboardRow> Rows;
			if (!MonitorSession->HasValidProfilingSnapshot()) return Rows;
			using Op = ETerrainProfilingOperation;
			const auto& S = MonitorSession->GetProfilingSnapshot();
			auto Cell = [&S](Op Operation) { const auto* V = S.FindStatistics(Operation); return V && V->HasSamples() ? NumberCell(V->GetAverageDurationMs(),4) : MissingCell(); };
			auto Add = [&Rows,&Cell](const TCHAR* Name, Op Noise, Op Mesh, Op Collision) { Rows.Add({Name,{Name,Cell(Noise),Cell(Mesh),Cell(Collision)}}); };
			Add(TEXT("Scheduler wait"),Op::NoiseQueueWait,Op::MeshQueueWait,Op::CollisionQueueWait);
			Add(TEXT("Worker wait"),Op::NoiseWorkerWait,Op::MeshWorkerWait,Op::CollisionWorkerWait);
			Add(TEXT("Generation"),Op::NoiseGeneration,Op::MeshGeneration,Op::CollisionGeneration);
			Add(TEXT("Result delivery"),Op::NoiseResultDelivery,Op::MeshResultDelivery,Op::CollisionResultDelivery);
			Add(TEXT("Submission wait"),Op::NoiseSubmissionWait,Op::MeshSubmissionWait,Op::CollisionSubmissionWait);
			Add(TEXT("Submission"),Op::NoiseSubmission,Op::MeshSubmission,Op::CollisionSubmission);
			return Rows;
		}, 215.f);
		Note(TEXT("Stage averages can represent different request populations. They are not summed as end-to-end latency."));
		Heading(TEXT("Request outcomes"));
		Table({{TEXT("Metric"),2.f},{TEXT("Noise"),1.f},{TEXT("Visual mesh"),1.f},{TEXT("Collision"),1.f}}, [this]()
		{
			TArray<FPWGDashboardRow> Rows;
			if (!MonitorSession->HasValidRequestSnapshot()) return Rows;
			const auto& R = MonitorSession->GetRequestSnapshot();
			const auto& N = R.GetStatistics(ETerrainGenerationTaskType::Noise);
			const auto& M = R.GetStatistics(ETerrainGenerationTaskType::Mesh);
			const auto& C = R.GetStatistics(ETerrainGenerationTaskType::Collision);
			auto Add = [&Rows](const TCHAR* Name, FPWGDashboardCell A, FPWGDashboardCell B, FPWGDashboardCell D) { Rows.Add({Name,{Name,MoveTemp(A),MoveTemp(B),MoveTemp(D)}}); };
			Add(TEXT("Enqueued"),CountCell(N.Enqueued),CountCell(M.Enqueued),CountCell(C.Enqueued));
			Add(TEXT("Dispatched"),CountCell(N.Dispatched),CountCell(M.Dispatched),CountCell(C.Dispatched));
			Add(TEXT("Worker completed"),CountCell(N.WorkerCompleted),CountCell(M.WorkerCompleted),CountCell(C.WorkerCompleted));
			Add(TEXT("Outstanding"),CountCell(N.Outstanding),CountCell(M.Outstanding),CountCell(C.Outstanding));
			Add(TEXT("Terminal"),CountCell(N.Terminal),CountCell(M.Terminal),CountCell(C.Terminal));
			for (int32 I = static_cast<int32>(ETerrainRequestOutcome::Applied); I < static_cast<int32>(ETerrainRequestOutcome::Count); ++I)
			{
				const auto O = static_cast<ETerrainRequestOutcome>(I);
				Add(GetTerrainRequestOutcomeName(O), CountCell(N.GetOutcomeCount(O)), CountCell(M.GetOutcomeCount(O)), CountCell(C.GetOutcomeCount(O)));
			}
			auto Latency = [](const FTerrainRequestStatistics& S) { return S.GetOutcomeCount(ETerrainRequestOutcome::Applied) ? NumberCell(S.GetAverageAppliedLatencyMs()) : MissingCell(); };
			Add(TEXT("Average applied latency (ms)"),Latency(N),Latency(M),Latency(C));
			Add(TEXT("Applied generation (ms)"),NumberCell(N.AppliedGenerationMs),NumberCell(M.AppliedGenerationMs),NumberCell(C.AppliedGenerationMs));
			Add(TEXT("Discarded generation (ms)"),NumberCell(N.DiscardedGenerationMs),NumberCell(M.DiscardedGenerationMs),NumberCell(C.DiscardedGenerationMs));
			return Rows;
		}, 450.f);
		Details(TEXT("Full request statistics"), [this]() { return BuildRequestStatisticsText(); });
	}
	else if (ActivePage == 3)
	{
		Heading(TEXT("Operation timings"));
		LiveText([this]()
		{
			if (!MonitorSession->HasValidProfilingSnapshot()) return FString(TEXT("No operation data available."));
			const auto& S = MonitorSession->GetProfilingSnapshot();
			return FString::Printf(TEXT("Duration: %.2f s | Samples: %llu | Retained: %d | Overwritten: %llu"), S.DurationSeconds, static_cast<unsigned long long>(S.TotalSamples), S.StoredSamples, static_cast<unsigned long long>(S.OverwrittenSamples));
		});
		Table({{TEXT("Operation"),3.2f},{TEXT("Count"),1.f},{TEXT("Avg ms"),1.f},{TEXT("Max ms"),1.f},{TEXT("Min ms"),1.f},{TEXT("Last ms"),1.f},{TEXT("Total ms"),1.2f}}, [this]()
		{
			TArray<FPWGDashboardRow> Rows;
			if (!MonitorSession->HasValidProfilingSnapshot()) return Rows;
			const auto& S = MonitorSession->GetProfilingSnapshot();
			for (int32 I = 0; I < static_cast<int32>(ETerrainProfilingOperation::Count); ++I)
			{
				const auto O = static_cast<ETerrainProfilingOperation>(I);
				const auto* V = S.FindStatistics(O);
				if (!V || !V->HasSamples()) continue;
				const TCHAR* Name = GetTerrainProfilingOperationName(O);
				Rows.Add({Name,{Name,CountCell(V->SampleCount),NumberCell(V->GetAverageDurationMs(),4),NumberCell(V->MaxDurationMs,4),NumberCell(V->MinDurationMs,4),NumberCell(V->LastDurationMs,4),NumberCell(V->TotalDurationMs,4)}});
			}
			return Rows;
		}, 600.f, 3, true, true);
		Note(TEXT("Click a column to sort. Durations are inclusive elapsed time; queue waits and overlapping worker scopes are not CPU totals."));
	}
	else if (ActivePage == 4)
	{
		Heading(TEXT("Memory accounting (MiB)"));
		Table({{TEXT("Allocation / estimate"),3.f},{TEXT("MiB"),1.f}}, [this]()
		{
			TArray<FPWGDashboardRow> Rows;
			if (!MonitorSession->HasValidMemorySnapshot()) return Rows;
			const auto& S = MonitorSession->GetMemorySnapshot();
			auto Add = [&Rows](const TCHAR* Name, uint64 Bytes) { Rows.Add({Name,{Name,MiBCell(Bytes)}}); };
			Add(TEXT("Measured total"),S.GetTotalMeasuredBytes()); Add(TEXT("Observed measured peak"),MonitorSession->GetPeakMeasuredMemoryBytes());
			Add(TEXT("Resident measured"),S.GetTotalResidentMeasuredBytes()); Add(TEXT("Assigned chunks"),S.GetAssignedChunkBytes()); Add(TEXT("Pooled chunks"),S.GetPooledChunkBytes());
			Add(TEXT("Noise arrays"),S.GetTotalNoiseBytes()); Add(TEXT("Visual mesh buffers"),S.GetTotalVisualMeshBytes()); Add(TEXT("Collision mesh buffers"),S.GetTotalCollisionMeshBytes());
			Add(TEXT("Cached mesh data"),S.AssignedChunks.CachedMeshDataBytes + S.PooledChunks.CachedMeshDataBytes);
			Add(TEXT("Manager containers"),S.ManagerContainerBytes); Add(TEXT("Scheduler containers"),S.SchedulerContainerBytes); Add(TEXT("Profiler and request arrays"),S.ProfilerAllocatedBytes);
			Add(TEXT("Current async"),S.GetTotalAsyncBytes()); Add(TEXT("Async peak (scheduler lifetime)"),S.GetPeakAsyncBytes());
			Add(TEXT("Texture pixel payload (estimate)"),S.GetTotalEstimatedTextureBytes()); Add(TEXT("Observed texture peak (estimate)"),MonitorSession->GetPeakEstimatedTextureBytes());
			return Rows;
		}, 425.f);
		Note(TEXT("Rows include subtotals and their components. Do not add them. Texture estimates are excluded from measured allocations; GPU and cooked physics memory are untracked."));
		Heading(TEXT("Asynchronous payloads"));
		Table({{TEXT("Category"),2.6f},{TEXT("Current MiB"),1.f},{TEXT("Peak MiB"),1.f},{TEXT("Active"),0.8f},{TEXT("Registered"),1.f},{TEXT("Cumulative MiB"),1.3f}}, [this]()
		{
			TArray<FPWGDashboardRow> Rows;
			if (!MonitorSession->HasValidMemorySnapshot()) return Rows;
			const auto& A = MonitorSession->GetMemorySnapshot().AsyncMemory;
			auto Add = [&Rows](const TCHAR* Name, const FTerrainAsyncMemoryStatistics& S) { Rows.Add({Name,{Name,MiBCell(S.CurrentBytes),MiBCell(S.PeakBytes),CountCell(S.ActivePayloads),CountCell(S.TotalRegisteredPayloads),MiBCell(S.TotalRegisteredBytes)}}); };
			Add(TEXT("Total"),A.Total);
			Add(TEXT("Visual mesh input"),A.GetStatistics(ETerrainAsyncMemoryCategory::VisualMeshWorkerInput)); Add(TEXT("Collision input"),A.GetStatistics(ETerrainAsyncMemoryCategory::CollisionWorkerInput));
			Add(TEXT("Noise result"),A.GetStatistics(ETerrainAsyncMemoryCategory::NoiseResult)); Add(TEXT("Visual mesh result"),A.GetStatistics(ETerrainAsyncMemoryCategory::VisualMeshResult)); Add(TEXT("Collision result"),A.GetStatistics(ETerrainAsyncMemoryCategory::CollisionResult));
			Add(TEXT("Texture upload buffers"), A.GetStatistics(ETerrainAsyncMemoryCategory::TextureUploadBuffer));
			return Rows;
		}, 215.f);
		Note(TEXT("Async peaks cover the scheduler lifetime. Total peak is not the sum of category peaks."));
		Details(TEXT("Full memory and geometry statistics"), [this]() { return BuildMemoryStatisticsText() + TEXT("\n") + BuildAsyncMemoryStatisticsText(); });
	}
	else if (ActivePage == 5)
	{
		Heading(TEXT("Terrain streaming"));
		Table({{TEXT("Metric"),2.f},{TEXT("Count"),1.f}}, [this]()
		{
			TArray<FPWGDashboardRow> Rows;
			if (!MonitorSession->HasValidSnapshot()) return Rows;
			const auto& S = MonitorSession->GetSnapshot();
			auto Add = [&Rows](const TCHAR* Name, int32 Value) { Rows.Add({Name,{Name,CountCell(Value)}}); };
			Add(TEXT("Assigned chunks"),S.AssignedChunkCount); Add(TEXT("Pooled chunks"),S.PooledChunkCount); Add(TEXT("Visible chunks"),S.VisibleChunkCount);
			Add(TEXT("Noise ready"),S.NoiseReadyChunkCount); Add(TEXT("Visual ready"),S.VisualReadyChunkCount); Add(TEXT("Collision ready"),S.CollisionReadyChunkCount);
			Add(TEXT("Streaming sources"),S.StreamingSourceCount); Add(TEXT("Required chunks"),S.StreamingRequirementCount); Add(TEXT("Readiness requests"),S.ReadinessRequestCount);
			return Rows;
		}, 270.f);
		Heading(TEXT("Assigned chunk inventory"));
		Table({{TEXT("Coordinate"),1.4f},{TEXT("Current LOD"),1.f},{TEXT("Desired LOD"),1.f},{TEXT("Requested LOD"),1.2f},{TEXT("Visible"),0.8f},{TEXT("Noise"),0.8f},{TEXT("Visual"),0.8f},{TEXT("Collision"),0.9f},{TEXT("Required"),0.9f}}, [this]()
		{
			TArray<FPWGDashboardRow> Rows;
			if (!MonitorSession->HasValidSnapshot()) return Rows;
			for (const auto& C : MonitorSession->GetSnapshot().Chunks)
			{
				const FString Name = FString::Printf(TEXT("[%d, %d]"),C.ChunkCoordinate.X,C.ChunkCoordinate.Y);
				Rows.Add({Name,{Name,LODCell(C.CurrentLOD),LODCell(C.DesiredLOD),LODCell(C.RequestedLOD),FlagCell(C.bVisible),FlagCell(C.bNoiseReady),FlagCell(C.bVisualReady),FlagCell(C.bCollisionReady),FlagCell(C.bRequiredByStreamingSource)}});
			}
			return Rows;
		}, 450.f, 0, false, true);
		Note(TEXT("Required means referenced by a gameplay streaming source. Readiness is the latest sampled state, not a guarantee of future residency."));
	}
	else if (ActivePage == 6)
	{
		Heading(TEXT("Current / last recording"));
		LiveText([this]() { return BuildRecordingText(); });
		Body->AddSlot().AutoHeight().Padding(0.f, 5.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[SNew(SButton).Text(FText::FromString(TEXT("Open current folder"))).IsEnabled_Lambda([this]() { return !MonitorSession->GetExportDirectory().IsEmpty(); }).OnClicked_Lambda([this]() { return OpenRecordingFolder(MonitorSession->GetExportDirectory()); })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[SNew(SButton).Text(FText::FromString(TEXT("Open recordings root"))).OnClicked_Lambda([]() { return OpenRecordingFolder(RecordingRoot()); })]
		];
		Heading(TEXT("Saved session directories"));
		Note(TEXT("Refresh to discover exports. A finalization marker may describe a complete or partial export; inspect ExportStatus.json for details."));
		const auto Recordings = Table({{TEXT("Session directory"),4.f},{TEXT("Status"),2.f}}, []() { return TArray<FPWGDashboardRow>(); }, 350.f, 0, true, true);
		// Directory scanning is explicitly triggered. Do not perform disk I/O in the live refresh delegate.
		PageRefreshers.Pop();
		auto Scan = [Recordings]()
		{
			TArray<FString> Directories;
			const FString Root = RecordingRoot();
			IFileManager::Get().FindFiles(Directories, *(Root / TEXT("Session_*")), false, true);
			TArray<FPWGDashboardRow> Rows;
			for (const FString& Name : Directories)
			{
				const FString Path = Root / Name;
				const bool bMarker = IFileManager::Get().FileExists(*(Path / TEXT("ExportStatus.json")));
				Rows.Add({Path,{Name,bMarker ? TEXT("Marker present") : TEXT("Not finalized / unknown")}});
			}
			Recordings->SetRows(MoveTemp(Rows));
		};
		Scan();
		Body->AddSlot().AutoHeight().Padding(0.f, 5.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[SNew(SButton).Text(FText::FromString(TEXT("Refresh directories"))).OnClicked_Lambda([Scan]() { Scan(); return FReply::Handled(); })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[SNew(SButton).Text(FText::FromString(TEXT("Open selected folder"))).IsEnabled_Lambda([Recordings]() { return !Recordings->GetSelectedKey().IsEmpty(); }).OnClicked_Lambda([Recordings]() { return OpenRecordingFolder(Recordings->GetSelectedKey()); })]
		];
		Note(TEXT("Saved directories can be opened here; loading older recordings into the live dashboard is not implemented in this step."));
	}

	else if (ActivePage == 7)
	{
		Heading(TEXT("Historical graphs"));
		const auto HistoryPanel = SNew(SPWGHistoryPanel).MonitorSession(MonitorSession);
		Body->AddSlot().AutoHeight()[HistoryPanel];
		PageRefreshers.Add([HistoryPanel]() { HistoryPanel->Refresh(); });
	}

	return SNew(SBorder).Padding(12.f).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
	[
		SNew(SScrollBox) + SScrollBox::Slot()[Body]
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
	RefreshPage();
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

FString SPWGMonitor::BuildRecordingText() const
{
	if (!MonitorSession.IsValid())
	{
		return TEXT("No monitoring session available.");
	}
	const FPWGMonitorRecordingInfo& Info = MonitorSession->GetRecordingInfo();
	if (!Info.IsValid())
	{
		return TEXT("Select a terrain manager and start recording, or start PIE with automatic recording enabled.");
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
	return Text;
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

	AppendCategory(TEXT("Texture upload buffers"), ETerrainAsyncMemoryCategory::TextureUploadBuffer);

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

FString SPWGMonitor::BuildHitchCorrelationText(const FPWGHitchCorrelationRecord* Selected) const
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

	if (Selected)
	{
		AppendHitch(TEXT("Selected hitch"), *Selected);
	}
	else
	{
		AppendHitch(TEXT("Worst hitch"), History.Worst);
		if (History.Latest.Hitch.Frame.Sequence != History.Worst.Hitch.Frame.Sequence)
		{
			AppendHitch(TEXT("Latest hitch"), History.Latest);
		}
	}
	Text += TEXT("Coverage is measured elapsed time, not CPU utilization or proof of causation.\n");
	Text += TEXT("Worker overlap is a partial observation at capture and is not included in frame coverage.\n");
	Text += TEXT("Unattributed includes uninstrumented work and any missing samples.\n");
	return Text;
}

#undef LOCTEXT_NAMESPACE
