// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/SPWGTimelineGraph.h"

class FPWGMonitorSession;
class SPWGHistoryPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPWGHistoryPanel) {}
		SLATE_ARGUMENT(TSharedPtr<FPWGMonitorSession>, MonitorSession)
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);
	void Refresh(bool bForce = false);
private:
	TSharedPtr<FPWGMonitorSession> Session;
	TSharedPtr<SPWGTimelineGraph> Graph;
	TArray<TSharedPtr<FString>> Options;
	int32 Metric = 0;
	double WindowSeconds = 0.0;
	float Pan = 1.f;
	bool bLogScale = false;
	FGuid LastRecordingID;
	bool bPreviouslyActive = false;
	FText StatusText, LegendText, StatisticsText;
	FText GetMetricText() const;
	FText GetStatusText() const { return StatusText; }
	FText GetLegendText() const { return LegendText; }
	FText GetStatisticsText() const { return StatisticsText; }
	FText GetCursorText() const { return Graph.IsValid() ? Graph->GetSelectionText() : FText::GetEmpty(); }
	void BuildSeries(double Start, double End, TArray<FPWGTimelineSeries>& OutSeries, FString& OutStatus, FString& OutStatistics) const;
};
