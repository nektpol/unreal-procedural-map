// Developed by Neko Creative Technologies
#include "PWGBiomeTravel.h"
#include "Async/Async.h"
#include "Biomes/PWGBiomeSampler.h"
#include "Containers/Ticker.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Terrain/Actors/PWGTerrainManager.h"

namespace PWGBiomeTravel
{
namespace
{
	using FHit = TOptional<FVector2D>;
	TFuture<FHit> Search;
	FTSTicker::FDelegateHandle Timer;
	TWeakObjectPtr<APawn> SearchPawn, ReturnPawn;
	TWeakObjectPtr<APWGTerrainManager> SearchManager;
	TOptional<FVector> Previous;
	FString Message;
	FName Target;
	bool bRequireCore = false;
	FVector Start;

	APawn* Player()
	{
		auto* World = GEditor ? GEditor->PlayWorld.Get() : nullptr;
		auto* PC = World && World->WorldType == EWorldType::PIE ? World->GetFirstPlayerController() : nullptr;
		return PC ? PC->GetPawn() : nullptr;
	}

	void Notify(const FString& Text)
	{
		Message = Text;
		UE_LOG(LogTemp, Display, TEXT("PWG travel | %s"), *Text);
		if (GEngine) GEngine->AddOnScreenDebugMessage(0x50574742, 5.f, FColor::Yellow, Text);
	}

	// Search concentric rings in increasing distance order, independently of streamed chunks.
	// Use a finer local grid around the first hit to reduce overshoot at biome boundaries.
	FHit Find(const FPWGBiomePreview& Map, FVector2D Origin, int32 Rule, bool bCore)
	{
		auto Matches = [&](FVector2D XY)
		{
			const auto S = Map.Sample(XY);
			return S.Dominant == Rule && S.AltitudeMetres > 0.f &&
				(!bCore || (S.Weights[Rule] >= .7f && S.AltitudeMetres >= 3.f));
		};
		if (Matches(Origin)) return Origin;
		for (double R = 0; R < 2000000.;)
		{
			const double Step = R < 100000. ? 2000. : R < 500000. ? 5000. : 12500.;
			R += Step;
			const int32 N = FMath::CeilToInt(2. * UE_DOUBLE_PI * R / Step);
			for (int32 I = 0; I < N; ++I)
			{
				const double Angle = I * 2. * UE_DOUBLE_PI / N;
				FVector2D Best = Origin + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * R;
				if (!Matches(Best)) continue;
				for (double Grid = Step * .5; Grid >= 200.; Grid *= .5)
				{
					const FVector2D Centre = Best;
					for (int32 Y = -3; Y <= 3; ++Y)
					for (int32 X = -3; X <= 3; ++X)
					{
						const FVector2D P = Centre + FVector2D(X, Y) * Grid;
						if ((P - Origin).SizeSquared() < (Best - Origin).SizeSquared() && Matches(P)) Best = P;
					}
				}
				return Best;
			}
		}
		return {};
	}

	bool Poll(float)
	{
		if (!Search.IsReady()) return true;
		const FHit Hit = Search.Get();
		Search = {};
		Timer.Reset();
		APawn* Pawn = SearchPawn.Get();
		auto* Manager = SearchManager.Get();
		if (!Pawn || Pawn != Player() || !Manager || Manager->GetWorld() != Pawn->GetWorld()) return false;
		if (!Hit)
		{
			Notify(FString::Printf(TEXT("No matching %s within 20 km.%s"), *Target.ToString(), bRequireCore ? TEXT(" Try without 70%+ only.") : TEXT("")));
			return false;
		}
		FPWGEnvironmentData Here, There;
		if (!Manager->TryGetEnvironmentData(FVector2D(Start), Here) ||
			!Manager->TryGetEnvironmentData(*Hit, There) || There.DominantBiomeId != Target || There.AltitudeMetres <= 0 ||
			(bRequireCore && (There.DominantWeight < .7f || There.AltitudeMetres < 3.f)))
		{
			Notify(TEXT("Could not verify the destination. Refresh the atlas and retry."));
			return false;
		}
		const double Distance = (*Hit - FVector2D(Start)).Size() * .01;
		if (Distance > 0.)
		{
			const double Clearance = FMath::Max(100., Start.Z - Here.Surface.Height);
			const FVector Destination(Hit->X, Hit->Y, There.Surface.Height + Clearance);
			if (!Pawn->SetActorLocation(Destination, false, nullptr, ETeleportType::TeleportPhysics))
			{
				Notify(TEXT("The play pawn could not move."));
				return false;
			}
			Previous = Start;
			ReturnPawn = Pawn;
		}
		Notify(FString::Printf(TEXT("%s %.0f%%  |  %.0f m away  |  X %.0f m   Y %.0f m"),
			*Target.ToString(), There.DominantWeight * 100, Distance, Hit->X * .01, Hit->Y * .01));
		return false;
	}
}

void Go(FName Id, bool bCore)
{
	if (Search.IsValid()) return;
	APawn* Pawn = Player();
	if (!Pawn) return Notify(TEXT("Start Play In Editor with a possessed camera pawn."));
	APWGTerrainManager* Manager = nullptr;
	for (TActorIterator<APWGTerrainManager> It(Pawn->GetWorld()); It; ++It)
	{
		if (Manager) return Notify(TEXT("Biome travel requires one manager in the play world."));
		Manager = *It;
	}
	if (!Manager) return Notify(TEXT("No PWG manager in the play world."));
	auto Map = Manager->MakeBiomePreview();
	if (!Map.Terrain.IsValid() || Map.CellCm <= 0 || Map.MapSize < 2) return Notify(TEXT("Invalid terrain settings."));
	const auto& Rules = Map.Biomes.GetRules();
	const int32 Index = Rules.IndexOfByPredicate([Id](const auto& Rule){ return Rule.Id == Id; });
	if (Index == INDEX_NONE)
	{
		TArray<FString> Names;
		for (const auto& Rule : Rules) Names.Add(Rule.Id.ToString());
		return Notify(TEXT("Choose a biome: ") + FString::Join(Names, TEXT(", ")));
	}
	Target = Rules[Index].Id;
	bRequireCore = bCore;
	Start = Pawn->GetActorLocation();
	SearchPawn = Pawn;
	SearchManager = Manager;
	Notify(FString::Printf(TEXT("Searching for %s..."), *Target.ToString()));
	Search = Async(EAsyncExecution::ThreadPool, [Map = MoveTemp(Map), Origin = FVector2D(Start), Index, bCore]()
	{
		return Find(Map, Origin, Index, bCore);
	});
	Timer = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Poll), .03f);
}

void Back()
{
	if (Search.IsValid()) return;
	APawn* Pawn = Player();
	if (!Pawn || Pawn != ReturnPawn.Get() || !Previous) return Notify(TEXT("No previous jump in this play session."));
	const auto From = Pawn->GetActorLocation();
	if (!Pawn->SetActorLocation(*Previous, false, nullptr, ETeleportType::TeleportPhysics))
		return Notify(TEXT("The play pawn could not move."));
	Previous = From;
	Notify(TEXT("Returned to the previous location."));
}

FText Status()
{
	return FText::FromString(Player() && SearchPawn == Player() ? Message :
		TEXT("Play In Editor: click a biome below to travel to the nearest dry sample."));
}

void Shutdown()
{
	if (Timer.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(Timer);
	if (Search.IsValid()) Search.Wait();
	Search = {};
}

static FAutoConsoleCommand GoCommand(TEXT("pwg.Biome.Go"), TEXT("Jump to a dominant biome in PIE. Omit the ID to list choices."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		Go(FName(*FString::Join(Args, TEXT(""))));
	}));
static FAutoConsoleCommand CoreCommand(TEXT("pwg.Biome.Core"), TEXT("Jump to land with at least 70 percent biome weight in PIE."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		Go(FName(*FString::Join(Args, TEXT(""))), true);
	}));
static FAutoConsoleCommand BackCommand(TEXT("pwg.Biome.Back"), TEXT("Return to the previous PIE camera location."),
	FConsoleCommandDelegate::CreateStatic(&Back));
}
