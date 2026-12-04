// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Input/SComboBox.h"

#include "Monitoring/PWGMonitorSession.h"

class SPWGMonitor : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPWGMonitor)
	{
	}
	SLATE_ARGUMENT(TSharedPtr<FPWGMonitorSession>, MonitorSession)
SLATE_END_ARGS()

void Construct(const FArguments& InArgs);

	virtual ~SPWGMonitor() override;

private:
	TSharedPtr<FPWGMonitorSession> MonitorSession;

	TSharedPtr<SComboBox<TSharedPtr<FPWGMonitorWorldEntry>>> WorldComboBox;

	TSharedPtr<SComboBox<TSharedPtr<FPWGMonitorManagerEntry>>> ManagerComboBox;

	FDelegateHandle SessionUpdatedHandle;
	FDelegateHandle SelectionOptionsChangedHandle;

	bool bUpdatingSelection = false;

	TSharedRef<SWidget> BuildHeader();
	TSharedRef<SWidget> BuildToolbar();
	TSharedRef<SWidget> BuildContent();
	TSharedRef<SWidget> BuildFooter();
	TSharedRef<SWidget> GenerateWorldOption(TSharedPtr<FPWGMonitorWorldEntry> Entry) const;
	TSharedRef<SWidget> GenerateManagerOption(TSharedPtr<FPWGMonitorManagerEntry> Entry) const;

	void HandleWorldSelectionChanged(TSharedPtr<FPWGMonitorWorldEntry> Entry, ESelectInfo::Type SelectInfo);
	void HandleManagerSelectionChanged(TSharedPtr<FPWGMonitorManagerEntry> Entry, ESelectInfo::Type SelectInfo);
	void HandleSessionUpdated();
	void HandleSelectionOptionsChanged();

	FText GetSelectedWorldText() const;
	FText GetSelectedManagerText() const;
	FText GetSessionStatusText() const;
	FSlateColor GetSessionStatusColor() const;
	FText GetSessionDurationText() const;
	FText GetContentText() const;
	
	FString BuildFrameStatisticsText() const;
	FString BuildHitchStatisticsText() const;
	FString BuildHitchCorrelationText() const;
	FString BuildTerrainStatisticsText() const;
	FString BuildProfilingStatisticsText() const;
	FString BuildRequestStatisticsText() const;
	FString BuildMemoryStatisticsText() const;
	FString BuildAsyncMemoryStatisticsText() const;
};
