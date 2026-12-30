// Developed by Neko Creative Technologies
#include "Debug/PWGTerrainDebugCommands.h"
#include "Debug/PWGTerrainDebugComponent.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Actors/PWGTerrainChunk.h"
#include "Engine/World.h"
#include "Terrain/Surface/PWGTerrainSurfaceData.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"

void FPWGTerrainDebugCommands::RegisterModifierCommands()
{
#if !UE_BUILD_SHIPPING
	auto RegisterView = [&](const TCHAR* Name, const TCHAR* Help, FConsoleCommandWithWorldAndArgsDelegate Handler)
	{
		if (auto* C = IConsoleManager::Get().RegisterConsoleCommand(Name,Help,Handler,ECVF_Cheat))
			RegisteredCommands.Add(C);
	};
	RegisterView(TEXT("pwg.Debug.ModifierFilter"),TEXT("Only show the given definition key. No argument clears the filter."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args,UWorld* World)
		{
			ApplyToDebugSettings(World,[&](FTerrainDebugSettings& S)
			{
				S.Modifiers.DefinitionFilter = Args.IsEmpty() ? NAME_None : FName(*Args[0]);
				S.bShowModifiers = true;
			});
		}));
	RegisterView(TEXT("pwg.Debug.ModifierPreview"),TEXT("Preview <key> [length cm] [yaw degrees] at screen centre. Use off to clear."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args,UWorld* World)
		{
			if (!World || !World->IsGameWorld()) return;
			double Length=0, Yaw=0;
			if (Args.Num()>3 || (Args.Num()>1 && (!LexTryParseString(Length,*Args[1]) || !FMath::IsFinite(Length) || Length<=0)) ||
				(Args.Num()>2 && (!LexTryParseString(Yaw,*Args[2]) || !FMath::IsFinite(Yaw) || FMath::Abs(Yaw)>360.)))
			{
				UE_LOG(LogTemp,Warning,TEXT("Use pwg.Debug.ModifierPreview <key> [positive length cm] [yaw -360 to 360]."));
				return;
			}
			for (TActorIterator<APWGTerrainManager> It(World); It; ++It)
			{
				auto* Debug = It->GetTerrainDebugComponent();
				if (!Debug) continue;
				if (Args.IsEmpty() || Args[0].Equals(TEXT("off"),ESearchCase::IgnoreCase))
				{
					Debug->ClearModifierPreview();
					continue;
				}
				const auto* PC = World->GetFirstPlayerController();
				if (!PC || !PC->GetPawn()) continue;
				FPWGModifierRequest R;
				R.DefinitionId = FName(*Args[0]);
				R.YawDegrees = float(Yaw);
				const auto* Lib = It->ModifierLibrary.Get();
				const auto* Def = Lib ? Lib->ResolveModifier(R.DefinitionId) : nullptr;
				if (!Def)
				{
					Debug->ShowModifierPreview(R);
					continue;
				}
				const auto& P = Def->Profile;
				FVector2D Center(PC->GetPawn()->GetActorLocation());
				// The camera pawn can be far above the point the player is looking at.
				FVector Eye;
				FRotator Look;
				PC->GetPlayerViewPoint(Eye,Look);
				FHitResult Hit;
				FCollisionQueryParams Query(SCENE_QUERY_STAT(PWGModifierPreview),true,PC->GetPawn());
				if (World->LineTraceSingleByChannel(Hit,Eye,Eye+Look.Vector()*Debug->GetDebugSettings().InspectionTraceDistance,
					ECC_Visibility,Query))
				{
					const auto* Chunk = Cast<APWGTerrainChunk>(Hit.GetActor());
					if (Chunk && Chunk->GetOwner()==*It) Center=FVector2D(Hit.ImpactPoint);
				}
				const FVector2D X = FVector2D(.5*(Length>0 ? Length : P.Length),0).GetRotated(Yaw);
				const FVector2D Y = FVector2D(0,.5*P.Width).GetRotated(Yaw);
				bool bReady = true;
				auto Point = [&](FVector2D XY)
				{
					FTerrainSurfaceData Data;
					if (!It->TryGetTerrainSurfaceData(XY,Data)) { bReady=false; return; }
					R.Points.AddDefaulted_GetRef().Position = FVector(XY,Data.Height);
					if (R.Points.Num()==1) R.ExplicitHeight=Data.Height;
				};
				switch (P.Shape)
				{
				case EPWGModifierShape::OpenCorridor: Point(Center-X); Point(Center+X); break;
				case EPWGModifierShape::ClosedPolygon:
					Point(Center-X-Y); Point(Center+X-Y); Point(Center+X+Y); Point(Center-X+Y); break;
				default: Point(Center); break;
				}
				if (!bReady)
				{
					Debug->ClearModifierPreview();
					UE_LOG(LogTemp,Warning,TEXT("Preview needs loaded terrain at all points. Move or shorten the path."));
					continue;
				}
				Debug->ShowModifierPreview(R);
			}
		}));
#endif
}
