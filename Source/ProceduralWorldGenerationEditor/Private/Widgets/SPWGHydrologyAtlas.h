// Developed by Neko Creative Technologies
#pragma once
#include "Widgets/SCompoundWidget.h"
#include "Hydrology/PWGHydrologyGrid.h"
#include "Engine/Texture2D.h"

class APWGTerrainManager;
class SImage;
class STextBlock;

class SPWGHydrologyAtlas : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPWGHydrologyAtlas) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual ~SPWGHydrologyAtlas() override;
	virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event) override;
	virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent& Event) override;

private:
	enum class ELayer { Rivers, Runoff, Watersheds, Direction, Lakes };
	enum class EFeature { Source, Join, Mouth, Spill, Crossing, Count };
	void Release();
	void Refresh();
	EActiveTimerReturnType Poll(double Time, float Delta);
	void IndexGrid();
	void Draw();
	void Inspect(FIntPoint P);
	void Focus(FIntPoint P);
	void Cycle(EFeature Feature);
	void Zoom(bool In, FIntPoint P);
	bool Hit(const FPointerEvent& Event,FIntPoint& Cell) const;
	FPWGDrainageCell Flow(FIntPoint P) const;

	TWeakObjectPtr<APWGTerrainManager> Manager;
	TStrongObjectPtr<UPWGHydrologyGrid> Grid;
	TStrongObjectPtr<UTexture2D> Texture;
	FSlateBrush Brush;
	TSharedPtr<SImage> Image;
	TSharedPtr<STextBlock> Status,Legend,Readout;
	TArray<FIntPoint> Features[int32(EFeature::Count)];
	TArray<FPWGBasin> Basins;
	FPWGRiverNetworkSummary Network;
	FIntPoint Center=FIntPoint::ZeroValue, Origin=FIntPoint::ZeroValue;
	FIntPoint Pin=FIntPoint(-1,-1);
	int32 Span=0, Lakes=0;
	double MaxRunoff=0, MaxDepth=0;
	float MinHeight=0, MaxHeight=0;
	bool Refined=true, Raw=false, Seams=true, Markers=true, Waiting=false;
	bool HasBasins=false, HasNetwork=false;
	ELayer Layer=ELayer::Rivers;
};
