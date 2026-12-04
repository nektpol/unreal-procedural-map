// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
#include "Profiling/PWGTimelineHistory.h"

struct FPWGTimelineHitchMarker
{
	double StartSeconds = 0.0;
	double EndSeconds = 0.0;
	uint64 FrameNumber = 0;
};

// A reusable native Slate graph; accepts relative seconds and nonnegative values.
class SPWGTimelineGraph : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPWGTimelineGraph) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);
	void SetData(TArray<FPWGTimelineSeries> InSeries, TArray<FPWGTimelineHitchMarker> InMarkers, double InStart, double InEnd, bool bInLogScale);
	void ClearSelection();
	FText GetSelectionText() const;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
private:
	TArray<FPWGTimelineSeries> Series;
	TArray<FPWGTimelineHitchMarker> Markers;
	double StartSeconds = 0.0, EndSeconds = 1.0, MaxValue = 1.0;
	double SelectedTime = 0.0;
	bool bHasSelection = false, bLogScale = false;
	static constexpr float Left = 74.f, Right = 24.f, Top = 12.f, Bottom = 32.f;
};
