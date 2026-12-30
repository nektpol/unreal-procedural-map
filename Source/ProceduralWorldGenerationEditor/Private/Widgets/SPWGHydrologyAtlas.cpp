// Developed by Neko Creative Technologies
#include "Widgets/SPWGHydrologyAtlas.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Surface/PWGTerrainSurfaceData.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const TCHAR* AtlasTitles[]={TEXT("Rivers"),TEXT("Runoff"),TEXT("Watersheds"),TEXT("Direction"),TEXT("Lakes")};
	const TCHAR* Directions[]={TEXT("SW"),TEXT("S"),TEXT("SE"),TEXT("W"),TEXT("Sink"),TEXT("E"),TEXT("NW"),TEXT("N"),TEXT("NE")};
	const FColor Compass[]={{112,117,230},{58,168,250},{52,214,209},{198,113,216},{31,38,53},
		{106,194,117},{246,123,136},{248,169,94},{224,211,91}};
	int32 Direction(FIntPoint D) { return D.X+1+3*(D.Y+1); }
	FColor Mix(FColor A,FColor B,double T)
	{
		T=FMath::Clamp(T,0.,1.);
		return FColor(uint8(A.R+(B.R-A.R)*T),uint8(A.G+(B.G-A.G)*T),uint8(A.B+(B.B-A.B)*T));
	}
	FIntPoint MapCell(FVector2D UV,FIntPoint Origin,int32 Span)
	{
		auto Axis=[Span](double V){return FMath::Clamp(FMath::FloorToInt(V*Span),0,Span-1);};
		return Origin+FIntPoint(Axis(UV.X),Span-1-Axis(UV.Y));
	}
}

void SPWGHydrologyAtlas::Construct(const FArguments&)
{
	auto Tools=SNew(SWrapBox).UseAllottedSize(true);
	auto Actions=SNew(SWrapBox).UseAllottedSize(true);
	auto Button=[](TSharedRef<SWrapBox> Row,const TCHAR* Caption,TFunction<void()> Fn)
	{
		Row->AddSlot().Padding(2)[SNew(SButton).Text(FText::FromString(Caption))
			.OnClicked_Lambda([Fn](){Fn();return FReply::Handled();})];
	};
	for (int32 I=0; I<int32(UE_ARRAY_COUNT(AtlasTitles)); ++I)
		Button(Tools,AtlasTitles[I],[this,I](){Layer=ELayer(I); Draw();});
	auto Toggle=[this,Tools](const TCHAR* Caption,bool* Value)
	{
		Tools->AddSlot().Padding(5,2)[SNew(SCheckBox)
			.IsChecked_Lambda([Value](){return *Value ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
			.OnCheckStateChanged_Lambda([this,Value](ECheckBoxState S){*Value=S==ECheckBoxState::Checked; Draw();})
			[SNew(STextBlock).Text(FText::FromString(Caption))]];
	};
	Toggle(TEXT("Refined"),&Refined);
	Toggle(TEXT("Seams"),&Seams);
	Toggle(TEXT("Markers"),&Markers);
	Toggle(TEXT("Raw flow"),&Raw);
	for (int32 I=0; I<2; ++I)
	{
		Actions->AddSlot().Padding(3,5)[SNew(STextBlock).Text(FText::FromString(I ? TEXT("Y") : TEXT("Center X")))];
		Actions->AddSlot().Padding(2)[SNew(SNumericEntryBox<int32>).MinDesiredValueWidth(48)
			.Value_Lambda([this,I](){return TOptional<int32>(I ? Center.Y : Center.X);})
			.OnValueCommitted_Lambda([this,I](int32 V,ETextCommit::Type){(I ? Center.Y : Center.X)=V;})];
	}
	Button(Actions,TEXT("Refresh"),[this](){Refresh();});
	Button(Actions,TEXT("Zoom +"),[this](){Zoom(true,Pin);});
	Button(Actions,TEXT("Zoom -"),[this](){Zoom(false,Pin);});
	Button(Actions,TEXT("Fit"),[this](){if (Span) {Span=Grid->CellsPerRegion; Origin=FIntPoint::ZeroValue; Draw();}});
	Button(Actions,TEXT("Clear pin"),[this](){Pin={-1,-1}; Draw();});
	auto Navigation=SNew(SWrapBox).UseAllottedSize(true);
	const TCHAR* Names[]={TEXT("Next source"),TEXT("Next join"),TEXT("Next mouth"),TEXT("Next spill"),TEXT("Next crossing")};
	for (int32 I=0; I<int32(EFeature::Count); ++I)
		Button(Navigation,Names[I],[this,I](){Cycle(EFeature(I));});
	Brush.ImageSize=FVector2f(640,640);
	Brush.DrawAs=ESlateBrushDrawType::Image;
	ChildSlot[SNew(SBorder).Padding(8)
		[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Tools]
		+ SVerticalBox::Slot().AutoHeight()[Actions]
		+ SVerticalBox::Slot().AutoHeight().Padding(3)[SAssignNew(Status,STextBlock).AutoWrapText(true)]
		+ SVerticalBox::Slot().FillHeight(1)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
			[SAssignNew(Image,SImage).Image(&Brush)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(3)[SAssignNew(Legend,STextBlock).AutoWrapText(true)]
		+ SVerticalBox::Slot().AutoHeight()[Navigation]
		+ SVerticalBox::Slot().AutoHeight().Padding(3)[SAssignNew(Readout,STextBlock).AutoWrapText(true)]]];
	Refresh();
}

SPWGHydrologyAtlas::~SPWGHydrologyAtlas()
{
	Release();
}

void SPWGHydrologyAtlas::Release()
{
	if (Grid.IsValid()) Grid->CancelGrid();
	Grid.Reset();
	Brush.SetResourceObject(nullptr);
	Texture.Reset();
	Span=0;
	Pin={-1,-1};
	Basins.Empty();
	for (auto& List : Features) List.Empty();
}

void SPWGHydrologyAtlas::Refresh()
{
	Release();
	Image->Invalidate(EInvalidateWidgetReason::Paint);
	Readout->SetText(FText::GetEmpty());
	Legend->SetText(FText::GetEmpty());
	Manager.Reset();
	UWorld* World=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	int32 Count=0;
	if (World)
	{
		for (TActorIterator<APWGTerrainManager> It(World); It; ++It)
		{
			if (It->IsSelected()) { Manager=*It; break; }
			Manager=++Count==1 ? *It : nullptr;
		}
	}
	if (!Manager.IsValid())
	{
		Status->SetText(FText::FromString(TEXT("Select one terrain manager and click Refresh.")));
		return;
	}
	FString Error;
	Grid.Reset(Manager->RequestConnectedHydrologyGrid(Center,Error));
	if (!Grid.IsValid())
	{
		Status->SetText(FText::FromString(Error));
		return;
	}
	Status->SetText(FText::FromString(TEXT("Computing connected hydrology…")));
	if (!Waiting)
	{
		Waiting=true;
		RegisterActiveTimer(0.05f,FWidgetActiveTimerDelegate::CreateSP(this,&SPWGHydrologyAtlas::Poll));
	}
}

EActiveTimerReturnType SPWGHydrologyAtlas::Poll(double,float)
{
	if (Grid.IsValid() && Grid->GetGridState()==EPWGGridState::Pending) return EActiveTimerReturnType::Continue;
	Waiting=false;
	if (!Grid.IsValid()) return EActiveTimerReturnType::Stop;
	FPWGDrainageSummary Summary;
	if (Grid->GetGridState()!=EPWGGridState::Ready || !Manager.IsValid())
		Status->SetText(FText::FromString(TEXT("Grid unavailable. Check the manager and refresh.")));
	else if (!Grid->GetDrainageSummary(Summary))
		Status->SetText(FText::FromString(TEXT("Enable Compute Drainage and refresh.")));
	else
	{
		IndexGrid();
		Draw();
		return EActiveTimerReturnType::Stop;
	}
	Release();
	return EActiveTimerReturnType::Stop;
}

FPWGDrainageCell SPWGHydrologyAtlas::Flow(FIntPoint P) const
{
	FPWGBasinCell B;
	if (!Raw && Grid->ReadBasinCell(P.X,P.Y,B)) return B.Flow;
	FPWGDrainageCell F;
	Grid->ReadDrainageCell(P.X,P.Y,F);
	return F;
}

void SPWGHydrologyAtlas::IndexGrid()
{
	Origin=FIntPoint::ZeroValue;
	Span=Grid->CellsPerRegion;
	int32 Count=0;
	FPWGDrainageSummary Summary;
	HasBasins=Grid->GetBasinSummary(Count,Lakes,Summary);
	HasNetwork=Grid->GetRiverNetworkSummary(Network);
	Basins.SetNum(Count);
	MaxDepth=MaxRunoff=0;
	for (int32 I=0; I<Count; ++I)
	{
		auto& B=Basins[I];
		Grid->ReadBasin(I,B);
		MaxDepth=FMath::Max(MaxDepth,double(B.MaxDepthMeters));
		if (!B.LakeId.IsNone()) Features[int32(EFeature::Spill)].Add(B.SpillFrom);
	}
	for (int32 I=0; I<Network.SegmentCount; ++I)
	{
		FPWGRiverSegment S;
		Grid->ReadRiverSegment(I,S);
		if (!S.UpstreamCount) Features[int32(EFeature::Source)].Add(S.FromCell);
		if (S.UpstreamCount>1) Features[int32(EFeature::Join)].Add(S.FromCell);
		if (S.MouthBasinIndex>=0 || S.EndType==EPWGRiverEnd::Sea) Features[int32(EFeature::Mouth)].Add(S.FromCell);
		if (S.DownstreamIndex>=0 && S.FromCell/Grid->RegionStride!=S.ToCell/Grid->RegionStride)
			Features[int32(EFeature::Crossing)].Add(S.FromCell);
	}
	MinHeight=MAX_flt;
	MaxHeight=-MAX_flt;
	for (int32 Y=0; Y<Span; ++Y)
	for (int32 X=0; X<Span; ++X)
	{
		FPWGHydrologySample S;
		FVector2D XY;
		Grid->ReadGridNode(X,Y,XY,S);
		MinHeight=FMath::Min(MinHeight,S.AltitudeMeters);
		MaxHeight=FMath::Max(MaxHeight,S.AltitudeMeters);
		FPWGDrainageCell F;
		Grid->ReadDrainageCell(X,Y,F);
		MaxRunoff=FMath::Max(MaxRunoff,F.RunoffKm2);
		FPWGBasinCell B;
		if (Grid->ReadBasinCell(X,Y,B)) MaxRunoff=FMath::Max(MaxRunoff,B.Flow.RunoffKm2);
	}
}

void SPWGHydrologyAtlas::Draw()
{
	if (!Span) return;
	const int32 Scale=FMath::Clamp(800/Span,1,16), Size=Scale*Span;
	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(Size*Size);
	const bool IsFlow=Layer!=ELayer::Rivers && Layer!=ELayer::Lakes;
	const FColor Sea(24,56,103), Lake(34,160,197), Channel(116,242,255);
	const int32 Stride=Grid->RegionStride;
	auto Dot=[&](int32 X,int32 Y,FColor C,int32 Radius=0)
	{
		for (int32 J=FMath::Max(Y-Radius,0); J<=FMath::Min(Y+Radius,Size-1); ++J)
		for (int32 I=FMath::Max(X-Radius,0); I<=FMath::Min(X+Radius,Size-1); ++I)
			Pixels[J*Size+I]=C;
	};
	auto Mark=[&](FIntPoint P,FColor C,int32 Radius)
	{
		const auto Q=P-Origin;
		Dot(Q.X*Scale+Scale/2,(Span-1-Q.Y)*Scale+Scale/2,C,Radius);
	};
	for (int32 Y=0; Y<Span; ++Y)
	for (int32 X=0; X<Span; ++X)
	{
		const auto P=Origin+FIntPoint(X,Span-1-Y);
		FPWGBasinCell B;
		Grid->ReadBasinCell(P.X,P.Y,B);
		FPWGDrainageCell F=B.Flow;
		if (Raw || !HasBasins) Grid->ReadDrainageCell(P.X,P.Y,F);
		FColor C;
		if (Layer==ELayer::Direction) C=Compass[Direction(F.DownstreamStep)];
		else if (Layer==ELayer::Runoff)
		{
			const double Unit=FMath::Square(Grid->SpacingCm*.00001);
			const double T=MaxRunoff>0 ? FMath::Loge(1.+F.RunoffKm2/Unit)/FMath::Loge(1.+MaxRunoff/Unit) : 0.;
			C=T<.5 ? Mix({20,31,53},{19,153,174},T*2) : Mix({19,153,174},{255,224,112},T*2-1);
		}
		else if (Layer==ELayer::Watersheds)
		{
			const uint32 H=GetTypeHash(F.WatershedOutlet);
			C=FColor(69+H%145,69+(H>>8)%145,69+(H>>16)%145);
			if (B.bSeaConnected && !Raw) C=Sea;
		}
		else
		{
			FPWGHydrologySample S;
			FVector2D XY;
			Grid->ReadGridNode(P.X,P.Y,XY,S);
			const float T=(S.AltitudeMeters-MinHeight)/FMath::Max(.001f,MaxHeight-MinHeight);
			C=Mix({30,50,54},{154,150,119},FMath::Sqrt(T));
			if (B.bSeaConnected) C=Sea;
			else if (B.BasinIndex!=INDEX_NONE)
			{
				if (!Basins[B.BasinIndex].LakeId.IsNone())
					C=Layer==ELayer::Lakes ? Mix({114,229,226},{28,83,182},FMath::Sqrt(B.DepthMeters/MaxDepth)) : Lake;
				else if (Layer==ELayer::Lakes) C={132,103,141};
			}
		}
		const int32 Left=X*Scale, Top=Y*Scale;
		for (int32 J=0; J<Scale; ++J)
		for (int32 I=0; I<Scale; ++I)
		{
			const bool Line=Seams && ((!I && P.X && P.X%Stride==0) || (J==Scale-1 && P.Y && P.Y%Stride==0));
			Pixels[(Top+J)*Size+Left+I]=Line ? Mix(C,FColor::White,.55) : C;
		}
		if (Layer==ELayer::Direction && Scale>=8 && F.Path!=EPWGFlowPath::Sink)
		{
			const auto D=F.DownstreamStep;
			for (int32 K=-2; K<=2; ++K) Dot(Left+Scale/2+K*D.X,Top+Scale/2-K*D.Y,{25,34,46});
			Dot(Left+Scale/2+2*D.X,Top+Scale/2-2*D.Y,FColor::White,1);
		}
	}
	if (Layer==ELayer::Rivers)
	{
		FVector2D Base;
		FPWGHydrologySample Node;
		Grid->ReadGridNode(Origin.X,Origin.Y,Base,Node);
		auto Pixel=[&](FVector2D World)
		{
			const auto UV=(World-Base)/Grid->SpacingCm;
			return FIntPoint(FMath::FloorToInt((UV.X+.5)*Scale),FMath::FloorToInt((Span-.5-UV.Y)*Scale));
		};
		auto Line=[&](FIntPoint A,FIntPoint B,FColor Color,int32 Radius)
		{
			const FIntPoint Delta=B-A;
			const int32 Steps=FMath::Max3(FMath::Abs(Delta.X),FMath::Abs(Delta.Y),1);
			for (int32 J=0; J<=Steps; ++J)
				Dot(A.X+FMath::RoundToInt(Delta.X*double(J)/Steps),A.Y+FMath::RoundToInt(Delta.Y*double(J)/Steps),Color,Radius);
		};
		for (int32 I=0; I<Network.SegmentCount; ++I)
		{
			FPWGRiverSegment S;
			Grid->ReadRiverSegment(I,S);
			const FIntPoint P=S.FromCell-Origin,D=S.ToCell-S.FromCell;
			if (P.X< -2 || P.Y< -2 || P.X>Span+1 || P.Y>Span+1) continue;
			FPWGRiverSection Section;
			if (Refined && Grid->SampleRiverSection(I,0.,Section))
			{
				auto Last=Pixel(Section.CenterCm);
				const int32 Steps=FMath::Max(Scale,4);
				for (int32 K=1; K<=Steps; ++K)
				{
					if (!Grid->SampleRiverSection(I,double(K)/Steps,Section)) break;
					const auto Next=Pixel(Section.CenterCm);
					const double Radius=Scale*50.*Section.WidthMeters/Grid->SpacingCm;
					Line(Last,Next,Channel,FMath::Clamp(FMath::FloorToInt(FMath::Min(Radius,double(Scale))),1,Scale));
					Last=Next;
				}
				continue;
			}
			const int32 Width=FMath::RoundToInt(Scale*(.12f+.25f*S.NormalizedFlow));
			for (int32 K=0; K<Scale; ++K)
				Dot(P.X*Scale+Scale/2+K*D.X,(Span-1-P.Y)*Scale+Scale/2-K*D.Y,Channel,Width);
		}
		if (Markers)
		{
			for (auto P : Features[int32(EFeature::Source)]) Mark(P,{153,246,108},3);
			for (auto P : Features[int32(EFeature::Join)]) Mark(P,{255,191,74},3);
			for (auto P : Features[int32(EFeature::Mouth)]) Mark(P,{254,140,170},3);
			for (auto P : Features[int32(EFeature::Crossing)]) Mark(P,FColor::White,2);
		}
	}
	if (Layer==ELayer::Lakes && Markers)
		for (auto P : Features[int32(EFeature::Spill)]) Mark(P,{255,193,78},1);
	if (Pin.X>=0)
	{
		auto P=Pin;
		for (int32 I=0; I<Grid->CellsPerRegion*Grid->CellsPerRegion; ++I)
		{
			Mark(P,{255,113,60},FMath::Max(1,Scale/5));
			const auto F=Flow(P);
			if (F.Path!=EPWGFlowPath::Internal) break;
			P+=F.DownstreamStep;
		}
		Mark(Pin,FColor::Black,5);
		Mark(Pin,FColor::White,3);
	}
	Texture.Reset(UTexture2D::CreateTransient(Size,Size,PF_B8G8R8A8,NAME_None,
		TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Pixels.GetData()),Pixels.Num()*sizeof(FColor))));
	// Preserve subpixel tributaries when Slate downsamples the atlas.
	Texture->Filter=Layer==ELayer::Rivers ? TF_Bilinear : TF_Nearest;
	Texture->UpdateResource();
	Brush.SetResourceObject(Texture.Get());
	Image->Invalidate(EInvalidateWidgetReason::Paint);
	const auto Mid=Grid->Region+FIntPoint(1,1)*(Grid->CellsPerRegion/Stride/2);
	Status->SetText(FText::FromString(FString::Printf(TEXT("%s   |   %s   |   Center %d, %d   |   %.3g km across   |   +Y up   |   %s\n%d segments   %d sources   %d joins   %d crossings   %d lakes   %d basins"),
		AtlasTitles[int32(Layer)],Raw || !HasBasins ? (IsFlow ? TEXT("Raw") : TEXT("Raw trace")) : TEXT("Resolved"),
		Mid.X,Mid.Y,Span*Grid->SpacingCm*.00001,Grid->bCacheHit ? TEXT("Cache hit") : TEXT("Fresh grid"),
		Network.SegmentCount,Network.SourceCount,Network.ConfluenceCount,Features[int32(EFeature::Crossing)].Num(),Lakes,Basins.Num())));
	FString Key;
	switch (Layer)
	{
	case ELayer::Rivers:
	{
		Key=HasNetwork ? TEXT("Cyan rivers  •  Blue lakes  •  Navy sea") : TEXT("River network unavailable. Check drainage, basin and river settings.");
		double Length=0;
		int32 Intervals=0;
		if (Network.SegmentCount>0)
			Key+=Refined && Grid->GetRiverPathInfo(0,Length,Intervals) ? TEXT("  •  Refined paths") : TEXT("  •  Grid paths");
		if (Markers && HasNetwork) Key+=TEXT("  •  Green sources  •  Gold joins  •  Pink mouths  •  White region crossings");
		break;
	}
	case ELayer::Runoff:
		Key=FString::Printf(TEXT("Runoff area   •   Log scale from dark through teal to gold   •   0 to %.3g km²"),MaxRunoff);
		break;
	case ELayer::Watersheds: Key=TEXT("Cells sharing an outlet share a color. Inspect the outlet coordinates to identify a catchment."); break;
	case ELayer::Direction: Key=TEXT("N orange  •  NE yellow  •  E green  •  SE teal  •  S blue  •  SW indigo  •  W purple  •  NW rose  •  Dark sinks. Zoom in for direction tips."); break;
	case ELayer::Lakes:
		Key=HasBasins ? TEXT("Aqua to blue by depth  •  Navy sea  •  Violet unclassified depressions") : TEXT("Enable basin analysis and refresh.");
		if (HasBasins && Markers) Key+=TEXT("  •  Gold lake spill points");
		break;
	}
	Legend->SetText(FText::FromString(Key));
	if (Pin.X>=0) Inspect(Pin);
	else Readout->SetText(FText::FromString(TEXT("Hover to inspect. Click to pin an orange downstream trace. Scroll to zoom. Refresh after input changes.")));
}

void SPWGHydrologyAtlas::Inspect(FIntPoint P)
{
	FPWGHydrologySample S;
	FVector2D XY;
	if (!Grid->ReadGridNode(P.X,P.Y,XY,S)) return;
	const auto F=Flow(P);
	FIntPoint R,C;
	Grid->GridToRegionCell(P,R,C);
	FString Info=FString::Printf(TEXT("Region %d,%d   Cell %d,%d   Grid %d,%d   XY %.1f, %.1f m   Natural Z %.2f m"),
		R.X,R.Y,C.X,C.Y,P.X,P.Y,XY.X*.01,XY.Y*.01,S.AltitudeMeters+Grid->SeaLevelCm*.01);
	FTerrainSurfaceData Surface;
	if (Manager.IsValid() && Manager->TryGetTerrainSurfaceData(XY,Surface))
		Info+=FString::Printf(TEXT("   Loaded Z %.2f m   Slope %.1f°"),Surface.Height*.01,Surface.SlopeDegrees);
	else Info+=TEXT("   Terrain unloaded");
	Info+=FString::Printf(TEXT("\n%s%s   Outlet %d,%d   %d cells   Catchment %.4g km²   Runoff %.4g km²"),
		Directions[Direction(F.DownstreamStep)],F.Path==EPWGFlowPath::RegionExit ? TEXT(" exit") : TEXT(""),
		F.WatershedOutlet.X,F.WatershedOutlet.Y,F.ContributingCells,F.CatchmentKm2,F.RunoffKm2);
	FPWGBasinCell B;
	if (Grid->ReadBasinCell(P.X,P.Y,B))
	{
		if (B.bSeaConnected) Info+=FString::Printf(TEXT("\nSea   Depth %.2f m"),B.DepthMeters);
		else if (B.BasinIndex!=INDEX_NONE)
		{
			const auto& L=Basins[B.BasinIndex];
			Info+=FString::Printf(TEXT("\nBasin %d   %s%s   Depth %.2f m   %.0f m²   %.0f m³   Spill %.2f m above sea   %d,%d → %d,%d"),
				B.BasinIndex,L.LakeId.IsNone() ? TEXT("Unclassified") : *L.LakeId.ToString(),L.bClosed ? TEXT(" (closed)") : TEXT(""),
				B.DepthMeters,L.AreaM2,L.CapacityM3,L.SpillElevationMeters,L.SpillFrom.X,L.SpillFrom.Y,L.SpillTo.X,L.SpillTo.Y);
		}
	}
	FPWGRiverSegment E;
	const int32 Index=Grid->FindRiverSegment(P.X,P.Y);
	if (Grid->ReadRiverSegment(Index,E))
	{
		const FString Next=E.DownstreamIndex>=0 ? FString::FromInt(E.DownstreamIndex) :
			(E.EndType==EPWGRiverEnd::Sea ? TEXT("Sea") : E.EndType==EPWGRiverEnd::Lake ? TEXT("Lake") : TEXT("Region exit"));
		Info+=FString::Printf(TEXT("\n%s   Segment %d → %s   %d upstream   %.0f m to mouth   Flow %.3f"),
			*E.RiverId.ToString(),Index,*Next,E.UpstreamCount,E.DistanceToMouthMeters,E.NormalizedFlow);
		FPWGRiverSection Section;
		double Length;
		int32 Intervals;
		if (Grid->GetRiverPathInfo(Index,Length,Intervals) && Grid->SampleRiverSection(Index,.5,Section))
			Info+=FString::Printf(TEXT("\nMidpoint   %.2f m wide   %.2f m deep   %.2f m banks   %.2f m/s   Path %.2f m   %d intervals"),
				Section.WidthMeters,Section.DepthMeters,Section.BankWidthMeters,Section.SpeedMetersPerSecond,Length,Intervals);
	}
	Readout->SetText(FText::FromString(Info));
}

void SPWGHydrologyAtlas::Focus(FIntPoint P)
{
	Pin=P;
	const int32 Max=Grid->CellsPerRegion-Span;
	Origin={FMath::Clamp(P.X-Span/2,0,Max),FMath::Clamp(P.Y-Span/2,0,Max)};
	Draw();
}

void SPWGHydrologyAtlas::Cycle(EFeature Feature)
{
	if (!Span) return;
	const auto& List=Features[int32(Feature)];
	if (List.IsEmpty())
	{
		Readout->SetText(FText::FromString(TEXT("No matching feature in this grid.")));
		return;
	}
	Layer=Feature==EFeature::Spill ? ELayer::Lakes : ELayer::Rivers;
	Raw=false;
	Focus(List[(List.IndexOfByKey(Pin)+1)%List.Num()]);
}

void SPWGHydrologyAtlas::Zoom(bool In,FIntPoint P)
{
	if (!Span) return;
	if (P.X<0) P=Origin+FIntPoint(Span/2,Span/2);
	Span=FMath::Min(Grid->CellsPerRegion,In ? FMath::Max(8,Span/2) : Span*2);
	const int32 Max=Grid->CellsPerRegion-Span;
	Origin={FMath::Clamp(P.X-Span/2,0,Max),FMath::Clamp(P.Y-Span/2,0,Max)};
	Draw();
}

bool SPWGHydrologyAtlas::Hit(const FPointerEvent& Event,FIntPoint& Cell) const
{
	const auto& Map=Image->GetCachedGeometry();
	if (!Span || !Map.IsUnderLocation(Event.GetScreenSpacePosition())) return false;
	const FVector2D UV=Map.AbsoluteToLocal(Event.GetScreenSpacePosition())/Map.GetLocalSize();
	Cell=MapCell(UV,Origin,Span);
	return true;
}

FReply SPWGHydrologyAtlas::OnMouseMove(const FGeometry&,const FPointerEvent& Event)
{
	FIntPoint P=FIntPoint::ZeroValue;
	if (Pin.X<0 && Hit(Event,P)) Inspect(P);
	return FReply::Unhandled();
}

FReply SPWGHydrologyAtlas::OnMouseButtonDown(const FGeometry&,const FPointerEvent& Event)
{
	FIntPoint P=FIntPoint::ZeroValue;
	if (Event.GetEffectingButton()!=EKeys::LeftMouseButton || !Hit(Event,P)) return FReply::Unhandled();
	Pin=P;
	Draw();
	return FReply::Handled();
}

FReply SPWGHydrologyAtlas::OnMouseWheel(const FGeometry&,const FPointerEvent& Event)
{
	FIntPoint P=FIntPoint::ZeroValue;
	if (!Hit(Event,P)) return FReply::Unhandled();
	Zoom(Event.GetWheelDelta()>0,P);
	return FReply::Handled();
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGAtlasMappingTest,"PWG.Generation.Hydrology.AtlasMapping",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPWGAtlasMappingTest::RunTest(const FString&)
{
	TestTrue(TEXT("North up"),MapCell({0,0},{10,20},5)==FIntPoint(10,24));
	TestTrue(TEXT("South east edge"),MapCell({1,1},{10,20},5)==FIntPoint(14,20));
	TestTrue(TEXT("Zoomed center"),MapCell({.5,.5},{10,20},5)==FIntPoint(12,22));
	TestTrue(TEXT("North-east label"),FString(Directions[Direction({1,1})])==TEXT("NE"));
	TestTrue(TEXT("Sink label"),FString(Directions[Direction({0,0})])==TEXT("Sink"));
	return true;
}
#endif
