// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"
#include "Terrain/Surface/PWGSurfaceLibrary.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGSurfaceMaskTest,"PWG.Generation.Modifiers.SurfaceMasks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGSurfaceMaskTest::RunTest(const FString& Parameters)
{
	auto* World = UWorld::CreateWorld(EWorldType::Game,false);
	auto* Manager = World->SpawnActor<APWGTerrainManager>();
	auto* Registry = Manager->ModifierRegistry.Get();
	auto* Library = NewObject<UPWGSurfaceLibrary>(Manager);
	Manager->SurfaceLibrary = Library;
	Manager->ModifierLibrary = NewObject<UPWGModifierLibrary>(Manager);
	auto* Def = NewObject<UPWGModifierDefinition>(Manager);
	auto& P = Def->Profile;
	P.Shape = EPWGModifierShape::Circle;
	P.Width = 200;
	P.BlendDistance = 100;
	P.WetnessReach = 400;
	P.SurfaceId = TEXT("Soil");
	P.Wetness = .8f;
	P.SnowSuppression = .5f;
	P.RockSuppression = .25f;
	P.Overlap = EPWGModifierOverlap::Allow;
	FPWGModifierRequest R;
	R.DefinitionId = TEXT("Paint");
	R.ModifierId = FGuid::NewGuid();
	R.Points.AddDefaulted_GetRef().Position = FVector(1000,0,0);
	Manager->ModifierLibrary->Definitions.Add(R.DefinitionId,Def);
	FPWGModifierDecision Decision;
	TestFalse(TEXT("Unknown recipe"),Registry->RegisterModifier(R,Decision));
	TestTrue(TEXT("No silent fallback"),!Decision.Error.IsEmpty() && !Registry->GetModifierCount());
	FPWGSurfacePlan Plan;
	Plan.Cells = 1;
	for (FName Id : TArray<FName>{TEXT("Base"),TEXT("Soil"),TEXT("Gravel")})
	{
		Library->Surfaces.Add(Id,NewObject<UPWGSurfaceDefinition>(Library));
		auto& S = Library->BuiltSlices.Add(Id);
		S.Primary = S.Secondary = Plan.Table.Num();
		auto& Row = Plan.Table.AddDefaulted_GetRef();
		Row.SurfaceIndex = S.Primary;
		Row.SurfaceId = Id;
	}
	TestTrue(TEXT("Register soil"),Registry->RegisterModifier(R,Decision));
	auto Build = [&](double X)
	{
		FPWGSurfaceGrid Grid;
		Grid.Table = Plan.Table;
		Grid.Cells = 1;
		Grid.Points.SetNum(4);
		for (auto& Pt : Grid.Points) Pt.Weights[0] = 255;
		Registry->CaptureSurfaceMasks(Plan,FBox2D({X-1000,-1000},{X+1000,1000}),80);
		if (Plan.BuildPatch) Plan.BuildPatch(Grid.Patch);
		return Grid;
	};
	const auto A = Build(0), B = Build(2000);
	TestTrue(TEXT("Cropped"),A.Patch.Pixels.Num()>0 && A.Patch.Pixels.Num()<81*81);
	TestEqual(TEXT("Wet bank beyond material"),Registry->SampleEnvironmentMask({1300,0}).Wetness,.4f,.001f);
	TestEqual(TEXT("Outside bank"),Registry->SampleEnvironmentMask({1501,0}).Wetness,0.f);
	auto Env = A.Patch.Sample({1,.5},[](int32,float){});
	TestEqual(TEXT("Snow"),Env.SnowSuppression,.5f,.003f);
	TestEqual(TEXT("Rock"),Env.RockSuppression,.25f,.003f);
	TestEqual(TEXT("Wet"),Env.Wetness,.8f,.001f);
	for (int32 I=0; I<=80; ++I)
	{
		auto L = A.Sample({1,I/80.}), H = B.Sample({0,I/80.});
		TestEqual(TEXT("Same count"),L.Num(),H.Num());
		for (int32 J=0; J<FMath::Min(L.Num(),H.Num()); ++J)
			TestTrue(TEXT("Same blend"),L[J].SurfaceId==H[J].SurfaceId && L[J].Weight==H[J].Weight);
	}
	P.SurfaceId = TEXT("Gravel");
	P.SurfaceCoverage = .25f;
	P.Priority = 10;
	P.Wetness = .1f;
	const FGuid Old = R.ModifierId;
	R.ModifierId = FGuid::NewGuid();
	TestTrue(TEXT("Overlay"),Registry->RegisterModifier(R,Decision));
	auto Mixed = Build(0).Sample({1,.5});
	TestTrue(TEXT("Ordered alpha"),Mixed.Num()==2 && Mixed[0].SurfaceId==TEXT("Soil") && FMath::IsNearlyEqual(Mixed[0].Weight,.75f,.003f));
	TestEqual(TEXT("Wettest influence wins"),Registry->SampleEnvironmentMask({1000,0}).Wetness,.8f);
	Registry->RemoveModifier(Old);
	P.SurfaceId = NAME_None;
	R.Points[0].Position.X = 2600;
	TestTrue(TEXT("Wetness-only move"),Registry->UpdateModifier(R,Decision));
	TestTrue(TEXT("Old area cleared"),Build(0).Patch.Pixels.IsEmpty());
	TestEqual(TEXT("Wetness-only preserved"),Registry->SampleEnvironmentMask({2600,0}).Wetness,.1f);
	Registry->RemoveModifier(R.ModifierId);
	TestTrue(TEXT("Removal releases patch"),Build(2000).Patch.Pixels.IsEmpty());
	World->DestroyWorld(false);
	return true;
}
#endif
