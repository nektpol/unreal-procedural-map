// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Modifiers/PWGModifierGeometry.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGCorridorTest,"PWG.Generation.Modifiers.CorridorProfiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGCorridorTest::RunTest(const FString& Parameters)
{
	auto* World = UWorld::CreateWorld(EWorldType::Game,false);
	auto* Manager = World->SpawnActor<APWGTerrainManager>();
	auto* Registry = Manager->ModifierRegistry.Get();
	auto* Lib = NewObject<UPWGModifierLibrary>();
	Manager->ModifierLibrary = Lib;
	auto* Def = NewObject<UPWGModifierDefinition>();
	auto& P = Def->Profile;
	P.Shape = EPWGModifierShape::OpenCorridor;
	P.Operation = EPWGHeightOperation::Grade;
	P.Target = EPWGHeightTarget::PathElevation;
	P.Width = 800;
	P.BlendDistance = 50;
	P.Corridor.bOverrideHeightBlend = true;
	P.Corridor.HeightBlendDistance = 400;
	P.Corridor.FlatCoreFraction = .5;
	P.Corridor.CrownHeight = 8;
	P.Limits.bCheckSlope = true;
	P.Limits.MaxSlopeDegrees = 8;
	FPWGModifierRequest R;
	R.DefinitionId = TEXT("Corridor");
	R.ModifierId = FGuid::NewGuid();
	Lib->Definitions.Add(R.DefinitionId,Def);
	for (FVector V : {FVector(0,0,2200),FVector(1000,0,2100),FVector(2000,0,2000)})
		R.Points.AddDefaulted_GetRef().Position = V;
	FPWGModifierDecision Decision;
	FPWGModifierRecord Record;
	FPWGModifierSample Sample;
	auto At = [&](double Y,double Ground=2000.)
	{
		double Height;
		TestTrue(TEXT("Profile sample"),UPWGModifierGeometry::EvaluateCorridorHeight(Record,{1000,Y},Ground,Height,Sample));
		return Height;
	};
	TestTrue(TEXT("Grade registered"),Registry->RegisterModifier(R,Decision));
	TestTrue(TEXT("Snapshot"),Registry->GetModifier(R.ModifierId,Record));
	TestEqual(TEXT("Length"),Decision.Corridor.LengthXY,2000.);
	TestEqual(TEXT("Flat centre"),At(200),2100.);
	TestEqual(TEXT("Crown midpoint"),At(-300),2096.);
	TestEqual(TEXT("Signed grade"),Sample.GradePercent,-10.);
	TestEqual(TEXT("Height shoulder"),At(600),2046.);
	TestEqual(TEXT("Paint ended"),Sample.Falloff,0.f);
	TestEqual(TEXT("Shoulder indexed"),Registry->GetModifiersAtPoint({1000,600},true).Num(),1);
	R.Points[1].Position.Z = 2500;
	TestFalse(TEXT("Excessive grade"),Registry->UpdateModifier(R,Decision,true));
	TestTrue(TEXT("Grade reason"),Decision.Corridor.Issues.Contains(EPWGSiteIssue::Slope));
	R.Points[1].Position.Z = 2100;
	P.Limits.bCheckEarthwork = true;
	Lib->Settings.MaxCorridorStations = 2;
	TestFalse(TEXT("Station limit"),Registry->UpdateModifier(R,Decision));
	TestTrue(TEXT("Budget reason"),Decision.Corridor.Issues.Contains(EPWGSiteIssue::StationBudget));
	P.Limits.bCheckEarthwork = false;
	P.Operation = EPWGHeightOperation::Carve;
	P.Depth = 200;
	P.Corridor.bRequireDownhill = true;
	P.Corridor.MinimumFallPercent = 1;
	TestTrue(TEXT("Downhill path"),Registry->UpdateModifier(R,Decision));
	Registry->GetModifier(R.ModifierId,Record);
	TestEqual(TEXT("Flat bed"),At(200,2500),1900.);
	TestEqual(TEXT("Bank"),At(300,2500),2000.);
	TestEqual(TEXT("Never fill a hollow"),At(0,1800),1800.);
	R.Points[2].DepthScale = .2f;
	TestFalse(TEXT("Rising bed under descending datum"),Registry->UpdateModifier(R,Decision));
	TestEqual(TEXT("Offending segment"),Decision.Corridor.FirstInsufficientFallSegment,1);
	TestTrue(TEXT("Negative fall"),Decision.Corridor.MinimumBedFallPercent<0.);
	R.Points[2].DepthScale = 1;
	R.Points[2].Position.Z = 2110;
	TestFalse(TEXT("Uphill reference"),Registry->UpdateModifier(R,Decision));
	P.Corridor.bRequireDownhill = false;
	P.Target = EPWGHeightTarget::ExistingGround;
	P.Limits.bCheckSlope = false;
	TestTrue(TEXT("Relative carve"),Registry->UpdateModifier(R,Decision));
	Registry->GetModifier(R.ModifierId,Record);
	TestEqual(TEXT("Depth below input"),At(0,1234),1034.);
	P.Corridor.FlatCoreFraction = 1;
	TestFalse(TEXT("Degenerate cross section"),Registry->UpdateModifier(R,Decision));
	World->DestroyWorld(false);
	return true;
}
#endif
