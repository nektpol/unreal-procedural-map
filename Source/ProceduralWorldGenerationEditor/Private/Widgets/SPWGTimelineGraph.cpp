// Developed by Neko Creative Technologies
#include "Widgets/SPWGTimelineGraph.h"
#include "Rendering/DrawElementTypes.h"
#include "Rendering/SlateLayoutTransform.h"
#include "Styling/AppStyle.h"
#include "InputCoreTypes.h"
#include "Input/Reply.h"
#include "Input/Events.h"

void SPWGTimelineGraph::Construct(const FArguments& InArgs)
{
	SetClipping(EWidgetClipping::ClipToBounds);
}

void SPWGTimelineGraph::SetData(TArray<FPWGTimelineSeries> InSeries, TArray<FPWGTimelineHitchMarker> InMarkers, double InStart, double InEnd, bool bInLogScale)
{
	StartSeconds = InStart;
	EndSeconds = FMath::Max(InStart + 0.000001, InEnd);
	bLogScale = bInLogScale;
	Markers = MoveTemp(InMarkers);
	Series.Reset();
	MaxValue = 0.0;
	for (auto& S : InSeries)
	{
		TArray<FPWGTimelinePoint> Clipped;
		PWGTimeline::ClipSeries(S, StartSeconds, EndSeconds, Clipped);
		S.Points = MoveTemp(Clipped);
		for (const auto& P : S.Points) MaxValue = FMath::Max(MaxValue, P.Value);
		Series.Add(MoveTemp(S));
	}
	MaxValue = FMath::Max(1.0, MaxValue * 1.05);
	if (bHasSelection && (SelectedTime < StartSeconds || SelectedTime > EndSeconds)) bHasSelection = false;
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SPWGTimelineGraph::ClearSelection()
{
	bHasSelection = false;
	Invalidate(EInvalidateWidgetReason::Paint);
}

FVector2D SPWGTimelineGraph::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
	return FVector2D(640.0, 300.0);
}

FReply SPWGTimelineGraph::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	const auto Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	const double Width = MyGeometry.GetLocalSize().X - Left - Right;
	const double Height = MyGeometry.GetLocalSize().Y - Top - Bottom;
	if (Width <= 0.0 || Height <= 0.0 || Local.X < Left || Local.X > Left + Width || Local.Y < Top || Local.Y > Top + Height) return FReply::Unhandled();
	SelectedTime = StartSeconds + FMath::Clamp((static_cast<double>(Local.X) - Left) / Width, 0.0, 1.0) * (EndSeconds - StartSeconds);
	bHasSelection = true;
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled();
}

FText SPWGTimelineGraph::GetSelectionText() const
{
	if (!bHasSelection) return FText::FromString(TEXT("Click the plot to inspect nearby samples and hitch intervals."));
	FString Text = FString::Printf(TEXT("Cursor: %.4f s"), SelectedTime);
	for (const auto& S : Series)
	{
		if (S.Points.IsEmpty()) continue;
		// Lower bound by timestamp. For sampled lines, report the actual sample
		// time instead of inventing an interpolated value.
		int32 Low = 0, High = S.Points.Num();
		while (Low < High)
		{
			const int32 Mid = Low + (High - Low) / 2;
			if (S.Points[Mid].TimeSeconds <= SelectedTime) Low = Mid + 1; else High = Mid;
		}
		int32 Index = Low - 1;
		if (!S.bStep)
		{
			if (Index < 0 || (Low < S.Points.Num() && FMath::Abs(S.Points[Low].TimeSeconds - SelectedTime) < FMath::Abs(S.Points[Index].TimeSeconds - SelectedTime))) Index = Low;
		}
		if (S.Points.IsValidIndex(Index))
		{
			const auto& P = S.Points[Index];
			Text += S.bStep ? FString::Printf(TEXT("\n%s: %.3f (reconstructed)"), *S.Name, P.Value) : FString::Printf(TEXT("\n%s: %.3f at %.4f s"), *S.Name, P.Value, P.TimeSeconds);
		}
	}
	for (const auto& H : Markers)
		if (SelectedTime >= H.StartSeconds && SelectedTime <= H.EndSeconds)
		{
			Text += FString::Printf(TEXT("\nHitch frame %llu: %.3f ms (%.4f - %.4f s)"), static_cast<unsigned long long>(H.FrameNumber), (H.EndSeconds - H.StartSeconds) * 1000.0, H.StartSeconds, H.EndSeconds);
			break;
		}
	return FText::FromString(Text);
}

int32 SPWGTimelineGraph::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const auto Size = AllottedGeometry.GetLocalSize();
	const float W = static_cast<float>(Size.X) - Left - Right;
	const float H = static_cast<float>(Size.Y) - Top - Bottom;
	if (W < 20.f || H < 20.f) return LayerId;
	const double Span = EndSeconds - StartSeconds;
	const double Scale = bLogScale ? FMath::Loge(1.0 + MaxValue) : MaxValue;
	auto X = [&](double Time) { return Left + W * static_cast<float>(FMath::Clamp((Time - StartSeconds) / Span, 0.0, 1.0)); };
	auto Y = [&](double Value) { const double V = FMath::Clamp(Value, 0.0, MaxValue); return Top + H * static_cast<float>(1.0 - (bLogScale ? FMath::Loge(1.0 + V) : V) / Scale); };
	auto Line = [&](FVector2f A, FVector2f B, int32 Layer, FLinearColor Color, float Thickness = 1.f)
	{
		TArray<FVector2f> Points = {A, B};
		FSlateDrawElement::MakeLines(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None, Color, true, Thickness);
	};
	const FSlateFontInfo Font = FAppStyle::GetFontStyle("SmallFont");
	auto Label = [&](const FString& Text, float PX, float PY)
	{
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 4, AllottedGeometry.ToPaintGeometry(FVector2f(90.f, 16.f), FSlateLayoutTransform(FVector2f(PX, PY))), Text, Font, ESlateDrawEffect::None, FLinearColor(0.73f,0.73f,0.73f,1.f));
	};
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(FVector2f(W,H), FSlateLayoutTransform(FVector2f(Left,Top))), FAppStyle::GetBrush("WhiteBrush"), ESlateDrawEffect::None, FLinearColor(0.025f,0.025f,0.025f,1.f));
	for (const auto& Marker : Markers)
	{
		if (Marker.EndSeconds < StartSeconds || Marker.StartSeconds > EndSeconds) continue;
		const float A = X(Marker.StartSeconds), B = X(Marker.EndSeconds);
		const float Band = FMath::Min(FMath::Max(1.f, B - A), Left + W - A);
		if (Band > 0.f) FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(FVector2f(Band,H), FSlateLayoutTransform(FVector2f(A,Top))), FAppStyle::GetBrush("WhiteBrush"), ESlateDrawEffect::None, FLinearColor(0.65f,0.12f,0.12f,0.19f));
		Line({A,Top},{A,Top+H},LayerId+1,FLinearColor(0.85f,0.30f,0.28f,0.5f));
	}
	const FLinearColor Grid(0.38f,0.38f,0.38f,0.32f);
	for (int32 I=0; I<=4; ++I)
	{
		const double T = static_cast<double>(I)/4.0;
		const double V = bLogScale ? FMath::Exp(Scale*T)-1.0 : MaxValue*T;
		const float PY = Y(V);
		Line({Left,PY},{Left+W,PY},LayerId+2,Grid);
		Label(FString::Printf(TEXT("%.2f"), V), 2.f, FMath::Max(0.f,PY-7.f));
		const float PX = Left + W*static_cast<float>(T);
		Line({PX,Top},{PX,Top+H},LayerId+2,Grid);
		Label(FString::Printf(TEXT("%.2fs"), StartSeconds+Span*T), FMath::Clamp(PX-18.f, 0.f, FMath::Max(0.f,static_cast<float>(Size.X)-58.f)), Top+H+6.f);
	}
	bool bAny = false;
	for (const auto& S : Series)
	{
		if (S.Points.IsEmpty()) continue;
		bAny = true;
		TArray<FPWGTimelinePoint> Reduced;
		PWGTimeline::ReducePoints(S.Points, StartSeconds, EndSeconds, FMath::Clamp(FMath::CeilToInt(W), 32, 1024), Reduced);
		TArray<FVector2f> Path;
		auto Flush = [&]()
		{
			if (Path.Num() == 1) Line(Path[0], {FMath::Min(Path[0].X+2.f,Left+W),Path[0].Y}, LayerId+3, S.Color, 2.f);
			else if (Path.Num() > 1) FSlateDrawElement::MakeLines(OutDrawElements, LayerId+3, AllottedGeometry.ToPaintGeometry(), MoveTemp(Path), ESlateDrawEffect::None, S.Color, true, 1.3f);
			Path.Reset();
		};
		for (const auto& P : Reduced)
		{
			const FVector2f Pos(X(P.TimeSeconds), Y(P.Value));
			if (S.bPointsOnly)
			{
				Line({FMath::Max(Left,Pos.X-1.6f),Pos.Y},{FMath::Min(Left+W,Pos.X+1.6f),Pos.Y},LayerId+3,S.Color,2.f);
				continue;
			}
			if (P.bBreakBefore) Flush();
			if (S.bStep && !Path.IsEmpty()) Path.Add({Pos.X, Path.Last().Y});
			Path.Add(Pos);
		}
		Flush();
	}
	if (!bAny) Label(TEXT("No retained samples in this interval"), Left+8.f, Top+8.f);
	if (bHasSelection) Line({X(SelectedTime),Top},{X(SelectedTime),Top+H},LayerId+4,FLinearColor::White,1.f);
	return LayerId+4;
}
