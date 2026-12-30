// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGFoundationTest,"PWG.Generation.Modifiers.FoundationPreview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGFoundationTest::RunTest(const FString& Parameters)
{
	auto* World = UWorld::CreateWorld(EWorldType::Game,false);
	auto* Manager = World->SpawnActor<APWGTerrainManager>();
	auto& P = Manager->ChunkGenerationParameters;
	P.MapChunkSize = 33;
	P.CellSize = 100;
	P.GlobalScale = 1.f;
	P.WaterLevel = -10000;
	P.NoiseGenerationParameters = FNoiseMapGenerationParameters(117,80.f,4,.5f,2.f,FVector2D(13,-61));
	P.NoiseGenerationParameters.bUseRegionalTerrain = false;
	Manager->HeightCurve = NewObject<UCurveFloat>(Manager);
	Manager->HeightCurve->FloatCurve.AddKey(0,.1f);
	Manager->HeightCurve->FloatCurve.AddKey(1,.9f);
	P.HeightCurve = Manager->HeightCurve->FloatCurve;
	Manager->ModifierLibrary = NewObject<UPWGModifierLibrary>();
	auto* Def = NewObject<UPWGModifierDefinition>();
	auto* Registry = Manager->ModifierRegistry.Get();
	FPWGModifierRequest Request;
	Request.DefinitionId = TEXT("Pad");
	Request.ModifierId = FGuid::NewGuid();
	Manager->ModifierLibrary->Definitions.Add(Request.DefinitionId,Def);
	auto& Profile = Def->Profile;
	auto& L = Profile.Limits;
	Profile.Operation = EPWGHeightOperation::Flatten;
	Profile.Overlap = EPWGModifierOverlap::Allow;
	Profile.HeightOffset = 10;
	for (FVector V : {FVector(1000,-600,0),FVector(2200,-600,0),FVector(2200,0,0),
		FVector(1600,0,0),FVector(1600,600,0),FVector(1000,600,0)})
		Request.Points.AddDefaulted_GetRef().Position = V;

	const auto Initial = Registry->PreviewModifier(Request);
	TestTrue(TEXT("Concave cross-chunk footprint"),Initial.Policy == EPWGModifierOverlap::Allow &&
		Initial.Foundation.SampleCount > 0 && Initial.Foundation.HeightRange > 0);
	TestEqual(TEXT("No changes"),Registry->GetModifierRevision(),int64(0));
	TestTrue(TEXT("No streaming needed"),Manager->TerrainMap.IsEmpty());
	FPWGModifierDecision Decision;
	TestTrue(TEXT("Register"),Registry->RegisterModifier(Request,Decision));
	TestEqual(TEXT("Preview matches commit"),Decision.Foundation.TargetHeight,Initial.Foundation.TargetHeight);
	FPWGModifierRecord Stored;
	TestTrue(TEXT("Stored"),Registry->GetModifier(Request.ModifierId,Stored));
	TestEqual(TEXT("Offset once"),Stored.FoundationHeight+10,Initial.Foundation.TargetHeight);
	const auto Same = Registry->PreviewModifier(Request,true);
	TestEqual(TEXT("Ignore own edit"),Same.Foundation.HeightRange,Initial.Foundation.HeightRange);
	auto Second = Request;
	Second.ModifierId = FGuid::NewGuid();
	const auto Other = Registry->PreviewModifier(Second);
	TestTrue(TEXT("Other edits included"),Other.Foundation.HeightRange < .001);

	using Issue = EPWGSiteIssue;
	L.bCheckSlope = L.bCheckEarthwork = true;
	L.MaxSlopeDegrees = L.MaxHeightRange = L.MaxCut = L.MaxFill = 0;
	Profile.Target = EPWGHeightTarget::Explicit;
	Request.ExplicitHeight = Initial.Foundation.LowestHeight - 100;
	TestFalse(TEXT("Review cannot bypass limits"),Registry->UpdateModifier(Request,Decision,true));
	TestTrue(TEXT("Combined failures"),Decision.Foundation.Issues.Contains(Issue::Cut) &&
		Decision.Foundation.Issues.Contains(Issue::Slope) && Decision.Foundation.Issues.Contains(Issue::HeightRange));
	Request.ExplicitHeight = Initial.Foundation.HighestHeight + 100;
	TestTrue(TEXT("Fill"),Registry->PreviewModifier(Request,true).Foundation.Issues.Contains(Issue::Fill));
	TestEqual(TEXT("No mutation on refusal"),Registry->GetModifierRevision(),int64(1));
	TestTrue(TEXT("Old edit remains"),Registry->GetModifier(Request.ModifierId,Stored) &&
		Stored.FoundationHeight+10 == Initial.Foundation.TargetHeight);
	L.bCheckSlope = L.bCheckEarthwork = false;
	Request.ExplicitHeight = -11000;
	TestTrue(TEXT("Submerged target"),Registry->PreviewModifier(Request,true).Foundation.Issues.Contains(Issue::Underwater));
	Request.ExplicitHeight = 12000;
	P.WaterLevel = 10000;
	TestTrue(TEXT("Submerged site"),Registry->PreviewModifier(Request,true).Foundation.Issues.Contains(Issue::Underwater));
	L.bAllowUnderwater = true;
	TestTrue(TEXT("Water opt-in"),Registry->UpdateModifier(Request,Decision));
	Profile.Shape = EPWGModifierShape::Box;
	Request.Points.SetNum(1);
	Request.YawDegrees = 37;
	TestTrue(TEXT("Rotated box"),Registry->PreviewModifier(Request,true).Policy == EPWGModifierOverlap::Allow);
	P.MapChunkSize = 1;
	TestTrue(TEXT("Unavailable samples reject"),Registry->PreviewModifier(Request,true).Foundation.Issues.Contains(Issue::TerrainUnavailable));
	World->DestroyWorld(false);
	return true;
}
#endif
