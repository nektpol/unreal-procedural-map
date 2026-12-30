// Developed by Neko Creative Technologies
#pragma once

#include "Async/Future.h"
#include "Widgets/SCompoundWidget.h"
#include "Engine/Texture2D.h"
#include "Biomes/PWGBiomeSettings.h"

class SImage;
class STextBlock;
class SWrapBox;

class SPWGBiomeAtlas : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPWGBiomeAtlas) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual ~SPWGBiomeAtlas() override;
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	enum class EView { Blend, Dominant, Temperature, Precipitation, Moisture };
	struct FPixel
	{
		FColor Blend;
		float Heat, Rain, Wet, Altitude, PrimaryWeight, SecondaryWeight;
		int32 Primary, Secondary;
	};

	static constexpr int32 Size = 384;
	FReply Refresh();
	EActiveTimerReturnType Poll(double Time, float DeltaTime);
	void DrawMap();
	FString NameOf(int32 Index) const;

	TFuture<TArray<FPixel>> Pending;
	TArray<FPixel> Pixels;
	TArray<FPWGBiomeRule> Rules;
	TStrongObjectPtr<UTexture2D> Texture;
	FSlateBrush Brush;
	TSharedPtr<SImage> Image;
	TSharedPtr<STextBlock> Status;
	TSharedPtr<STextBlock> Readout;
	TSharedPtr<SWrapBox> Legend;
	FVector2D Centre = FVector2D::ZeroVector;
	double SpanKm = 12;
	EView View = EView::Blend;
	bool bCore = false;
};
