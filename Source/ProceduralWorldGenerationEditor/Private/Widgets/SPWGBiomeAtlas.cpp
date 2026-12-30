// Developed by Neko Creative Technologies
#include "Widgets/SPWGBiomeAtlas.h"
#include "PWGBiomeTravel.h"
#include "Async/Async.h"
#include "Biomes/PWGBiomeSampler.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Editor.h"
#include "Styling/CoreStyle.h"
#include "EngineUtils.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void SPWGBiomeAtlas::Construct(const FArguments& Args)
{
	auto Tools = SNew(SWrapBox).UseAllottedSize(true);
	auto Button = [&Tools](const TCHAR* Label, FOnClicked Action)
	{
		Tools->AddSlot().Padding(2)[SNew(SButton).Text(FText::FromString(Label)).OnClicked(Action)];
	};
	auto Mode = [this, &Button](const TCHAR* Label, EView Value)
	{
		Button(Label, FOnClicked::CreateLambda([this, Value]()
		{
			View = Value;
			DrawMap();
			return FReply::Handled();
		}));
	};
	Mode(TEXT("Biome blend"), EView::Blend);
	Mode(TEXT("Dominant"), EView::Dominant);
	Mode(TEXT("Temperature"), EView::Temperature);
	Mode(TEXT("Precipitation"), EView::Precipitation);
	Mode(TEXT("Moisture"), EView::Moisture);
	auto Zoom = [this](double Scale)
	{
		if (!Pending.IsValid())
		{
			SpanKm = FMath::Clamp(SpanKm * Scale, .375, 192.);
			return Refresh();
		}
		return FReply::Handled();
	};
	Button(TEXT("Zoom +"), FOnClicked::CreateLambda([Zoom]() { return Zoom(.5); }));
	Button(TEXT("Zoom -"), FOnClicked::CreateLambda([Zoom]() { return Zoom(2.); }));
	Tools->AddSlot().Padding(5,2)
	[
		SNew(SCheckBox)
		.ToolTipText(FText::FromString(TEXT("Require at least 70% biome weight and 3 m above water. Clear for nearest dominant land.")))
		.OnCheckStateChanged_Lambda([this](ECheckBoxState State){ bCore = State == ECheckBoxState::Checked; })
		[SNew(STextBlock).Text(FText::FromString(TEXT("70%+ only")))]
	];
	Button(TEXT("Back"), FOnClicked::CreateLambda([]()
	{
		PWGBiomeTravel::Back();
		return FReply::Handled();
	}));
	Button(TEXT("Refresh"), FOnClicked::CreateSP(this, &SPWGBiomeAtlas::Refresh));

	Brush.ImageSize = FVector2f(Size, Size);
	Brush.DrawAs = ESlateBrushDrawType::Image;
	ChildSlot
	[
		SNew(SBorder).Padding(10)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Tools]
			+ SVerticalBox::Slot().AutoHeight().Padding(3)[SAssignNew(Status, STextBlock).AutoWrapText(true)]
			+ SVerticalBox::Slot().FillHeight(1)
			[
				SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
				[SAssignNew(Image, SImage).Image(&Brush)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(3)
			[SNew(STextBlock).AutoWrapText(true).Text_Static(&PWGBiomeTravel::Status)]
			+ SVerticalBox::Slot().AutoHeight().Padding(3)[SAssignNew(Legend, SWrapBox).UseAllottedSize(true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(3)[SAssignNew(Readout, STextBlock).AutoWrapText(true)]
		]
	];
	Refresh();
}

SPWGBiomeAtlas::~SPWGBiomeAtlas()
{
	if (Pending.IsValid()) Pending.Wait();
}

FReply SPWGBiomeAtlas::Refresh()
{
	if (Pending.IsValid()) return FReply::Handled();
	Pixels.Reset();
	Brush.SetResourceObject(nullptr);
	Texture.Reset();
	Image->Invalidate(EInvalidateWidgetReason::Paint);
	Legend->ClearChildren();
	Readout->SetText(FText::GetEmpty());
	APWGTerrainManager* Manager = nullptr;
	int32 Count = 0;
	for (TActorIterator<APWGTerrainManager> It(GEditor->GetEditorWorldContext().World()); It; ++It)
	{
		if (It->IsSelected()) { Manager = *It; break; }
		Manager = ++Count == 1 ? *It : nullptr;
	}
	if (!Manager)
	{
		Status->SetText(FText::FromString(TEXT("Select a PWG terrain manager and click Refresh.")));
		return FReply::Handled();
	}
	auto Snapshot = Manager->MakeBiomePreview();
	if (!Snapshot.Terrain.IsValid() || Snapshot.CellCm <= 0 || Snapshot.MapSize < 2)
	{
		Status->SetText(FText::FromString(TEXT("Check the terrain noise settings and grid size.")));
		return FReply::Handled();
	}
	Centre = FVector2D(Manager->GetActorLocation());
	Rules = Snapshot.Biomes.GetRules();
	Status->SetText(FText::FromString(TEXT("Sampling the terrain and regional climate…")));
	Pending = Async(EAsyncExecution::ThreadPool, [Snapshot = MoveTemp(Snapshot), Origin = Centre, Width = SpanKm * 100000.]()
	{
		TArray<FPixel> Result;
		Result.Reserve(Size * Size);
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const FVector2D Point = Origin + FVector2D(X / double(Size-1) - .5, .5 - Y / double(Size-1)) * Width;
				const auto S = Snapshot.Sample(Point);
				auto Weight = [&S](int32 I) { return S.Weights.IsValidIndex(I) ? S.Weights[I] : 0.f; };
				Result.Add(FPixel{Snapshot.Biomes.BlendColor(S), S.Temperature, S.Precipitation, S.Moisture, S.AltitudeMetres,
					Weight(S.Dominant), Weight(S.Secondary), S.Dominant, S.Secondary});
			}
		}
		return Result;
	});
	RegisterActiveTimer(.05f, FWidgetActiveTimerDelegate::CreateSP(this, &SPWGBiomeAtlas::Poll));
	return FReply::Handled();
}

EActiveTimerReturnType SPWGBiomeAtlas::Poll(double Time, float DeltaTime)
{
	if (!Pending.IsReady()) return EActiveTimerReturnType::Continue;
	Pixels = Pending.Get();
	Pending = {};
	DrawMap();
	return EActiveTimerReturnType::Stop;
}

FString SPWGBiomeAtlas::NameOf(int32 Index) const
{
	return Rules.IsValidIndex(Index) ? FName::NameToDisplayString(Rules[Index].Id.ToString(), false) : TEXT("Unclassified");
}

void SPWGBiomeAtlas::DrawMap()
{
	if (Pixels.IsEmpty()) return;
	const bool bHeat = View == EView::Temperature;
	const bool bBiomes = View == EView::Dominant || View == EView::Blend;
	const FColor Low = bHeat ? FColor(54, 91, 187) : FColor(196, 126, 54);
	const FColor High = bHeat ? FColor(213, 59, 29) : FColor(18, 88, 178);
	auto Ramp = [Low, High](float T)
	{
		const auto A = FLinearColor::FromSRGBColor(Low), B = FLinearColor::FromSRGBColor(High);
		const FLinearColor Mid(.84f, .86f, .65f);
		return (T < .5f ? FMath::Lerp(A, Mid, T*2) : FMath::Lerp(Mid, B, T*2-1)).ToFColorSRGB();
	};
	TArray<FColor> Colors;
	Colors.Reserve(Pixels.Num());
	for (const auto& P : Pixels)
	{
		if (View == EView::Blend) Colors.Add(P.Blend);
		else if (View == EView::Dominant) Colors.Add(Rules.IsValidIndex(P.Primary) ? Rules[P.Primary].DebugColor : FColor::Magenta);
		else Colors.Add(Ramp(bHeat ? P.Heat : View == EView::Precipitation ? P.Rain : P.Wet));
	}
	Texture.Reset(UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8, NAME_None,
		TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Colors.GetData()), Colors.Num() * sizeof(FColor))));
	Texture->UpdateResource();
	Brush.SetResourceObject(Texture.Get());
	Image->Invalidate(EInvalidateWidgetReason::Paint);
	Legend->ClearChildren();
	auto Key = [this](FColor Color, FString Label)
	{
		Legend->AddSlot().Padding(5,2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).DesiredSizeOverride(FVector2D(14,14)).ColorAndOpacity(FLinearColor::FromSRGBColor(Color))]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4,0)[SNew(STextBlock).Text(FText::FromString(Label))]
		];
	};
	if (bBiomes)
	{
		for (int32 I = 0; I < Rules.Num(); ++I)
		{
			Legend->AddSlot().Padding(2)
			[
				SNew(SButton)
				.ToolTipText(FText::FromString(TEXT("Travel in Play In Editor. Search up to 20 km from the camera pawn.")))
				.OnClicked_Lambda([this, Id = Rules[I].Id]()
				{
					PWGBiomeTravel::Go(Id, bCore);
					return FReply::Handled();
				})
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).DesiredSizeOverride(FVector2D(14,14)).ColorAndOpacity(FLinearColor::FromSRGBColor(Rules[I].DebugColor))]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4,0)[SNew(STextBlock).Text(FText::FromString(NameOf(I)))]
				]
			];
		}
	}
	else
	{
		Key(Low, bHeat ? TEXT("Cold (0)") : TEXT("Dry (0)"));
		Key(High, bHeat ? TEXT("Hot (1)") : TEXT("Wet (1)"));
	}
	const TCHAR* Titles[] = {TEXT("Biome blend"), TEXT("Dominant biome"), TEXT("Temperature"), TEXT("Precipitation"), TEXT("Moisture")};
	Status->SetText(FText::FromString(FString::Printf(TEXT("%s   |   %.3g km across   |   +Y up   |   Refresh after editing the manager"), Titles[int32(View)], SpanKm)));
	Readout->SetText(FText::FromString(TEXT("Hover over the map to inspect a sample.")));
}

FReply SPWGBiomeAtlas::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FGeometry& Map = Image->GetCachedGeometry();
	if (!Pixels.IsEmpty() && Map.IsUnderLocation(Event.GetScreenSpacePosition()))
	{
		const FVector2D UV = Map.AbsoluteToLocal(Event.GetScreenSpacePosition()) / Map.GetLocalSize();
		auto Index = [](double U) { return FMath::Clamp(FMath::RoundToInt(U * (Size - 1)), 0, Size - 1); };
		const int32 X = Index(UV.X), Y = Index(UV.Y);
		const FPixel& P = Pixels[Y * Size + X];
		const FVector2D Metres = Centre * .01 + FVector2D(X / double(Size-1) - .5, .5 - Y / double(Size-1)) * (SpanKm * 1000.);
		FString Names = FString::Printf(TEXT("%s %.0f%%"), *NameOf(P.Primary), P.PrimaryWeight * 100);
		if (P.Secondary != INDEX_NONE) Names += FString::Printf(TEXT("  /  %s %.0f%%"), *NameOf(P.Secondary), P.SecondaryWeight * 100);
		Readout->SetText(FText::FromString(FString::Printf(TEXT("%s    X %.0f m   Y %.0f m   Height above water %.1f m\nTemperature %.2f    Precipitation %.2f    Moisture %.2f"),
			*Names, Metres.X, Metres.Y, P.Altitude, P.Heat, P.Rain, P.Wet)));
	}
	return FReply::Unhandled();
}
