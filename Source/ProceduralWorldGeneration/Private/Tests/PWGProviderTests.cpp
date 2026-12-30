// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGProviderTest,"PWG.Generation.Hydrology.CarvingProvider",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGProviderTest::RunTest(const FString& Parameters)
{
	auto* World=UWorld::CreateWorld(EWorldType::Game,false);
	auto* M=World->SpawnActor<APWGTerrainManager>();
	M->ModifierLibrary=NewObject<UPWGModifierLibrary>();
	auto* Registry=M->ModifierRegistry.Get();
	auto* Channel=NewObject<UPWGModifierDefinition>();
	auto& P=Channel->Profile;
	P.Shape=EPWGModifierShape::OpenCorridor;
	P.Operation=EPWGHeightOperation::Carve;
	P.Target=EPWGHeightTarget::ExistingGround;
	P.Width=1200;
	P.Depth=100;
	P.Strength=.75f;
	P.Layer=EPWGModifierLayer::Hydrology;
	P.Overlap=EPWGModifierOverlap::RequireReview;
	auto* Road=NewObject<UPWGModifierDefinition>();
	Road->Profile.Shape=EPWGModifierShape::OpenCorridor;
	Road->Profile.Operation=EPWGHeightOperation::Grade;
	Road->Profile.Target=EPWGHeightTarget::PathElevation;
	Road->Profile.Layer=EPWGModifierLayer::Infrastructure;
	Road->Profile.Overlap=EPWGModifierOverlap::RequireReview;
	Road->Profile.Limits.bAllowUnderwater=true;
	M->ModifierLibrary->Definitions.Add(TEXT("Channel"),Channel);
	M->ModifierLibrary->Definitions.Add(TEXT("Road"),Road);
	TArray<FPWGModifierRequest> Cuts;
	for (int32 I=0; I<2; ++I)
	{
		auto& Q=Cuts.AddDefaulted_GetRef();
		Q.DefinitionId=TEXT("Channel");
		Q.ModifierId=FGuid(1,2,3,I);
		Q.Points.AddDefaulted_GetRef().Position=FVector(-1000,0,0);
		Q.Points.AddDefaulted_GetRef().Position=FVector(1000,0,0);
	}
	FString Error;
	auto Replace=[&](bool Approve=false)
	{
		return Registry->ReplaceProceduralCarves(TEXT("PWG.River"),Cuts,80,Approve,Error);
	};
	FTerrainSurfaceData Base,Current;
	const FVector2D XY(0,0);
	TestTrue(TEXT("Natural"),M->TryEvaluateOriginalSurfaceData(XY,Base));
	TestTrue(TEXT("Two reaches"),Replace() && M->GetRiverCarvingCount()==2);
	TestTrue(TEXT("One capped cut"),M->TryEvaluateProceduralSurfaceData(XY,Current) &&
		FMath::IsNearlyEqual(Current.Height,Base.Height-60.f,.01f));
	TestTrue(TEXT("No duplicate after replacement"),Replace() && Registry->GetModifierCount()==2);
	TestTrue(TEXT("Not persisted"),Registry->CaptureModifierState().Modifiers.IsEmpty());
	TestFalse(TEXT("Owned"),Registry->RemoveModifier(Cuts[0].ModifierId));
	FPWGModifierRequest Grade;
	Grade.DefinitionId=TEXT("Road");
	Grade.ModifierId=FGuid(4,5,6,7);
	Grade.Points.AddDefaulted_GetRef().Position=FVector(0,-1000,Base.Height+300);
	Grade.Points.AddDefaulted_GetRef().Position=FVector(0,1000,Base.Height+300);
	FPWGModifierDecision Decision;
	TestTrue(TEXT("Road review"),!Registry->RegisterModifier(Grade,Decision) && Decision.ReviewWith.Num()==2);
	TestTrue(TEXT("Approved grade"),Registry->RegisterModifier(Grade,Decision,true));
	TestTrue(TEXT("Protected channel"),M->TryEvaluateProceduralSurfaceData(XY,Current) &&
		FMath::IsNearlyEqual(Current.Height,Base.Height-60.f,.01f));
	const auto Revision=Registry->GetModifierRevision();
	TestTrue(TEXT("Atomic review"),!Replace() && Registry->GetModifierRevision()==Revision);
	TestTrue(TEXT("Approved replacement"),Replace(true));
	P.Overlap=EPWGModifierOverlap::Reject;
	TestFalse(TEXT("Cannot approve a rejection"),Replace(true));
	M->ClearRiverCarving();
	TestTrue(TEXT("Road retained"),Registry->GetModifierCount()==1 && M->GetRiverCarvingCount()==0);
	Registry->RemoveModifier(Grade.ModifierId);
	TestTrue(TEXT("Restored"),M->TryEvaluateProceduralSurfaceData(XY,Current) && Current.Height==Base.Height);
	World->DestroyWorld(false);
	return true;
}
#endif
