// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Modifiers/PWGHeightEdits.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"
#include "Terrain/Surface/PWGTerrainHeightEvaluator.h"
#include "NoiseMap/PWGNoiseMap.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGHeightEditTest,"PWG.Generation.Modifiers.Heights",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGHeightEditTest::RunTest(const FString& Parameters)
{
	auto* World = UWorld::CreateWorld(EWorldType::Game,false);
	auto* Manager = World->SpawnActor<APWGTerrainManager>();
	auto& P = Manager->ChunkGenerationParameters;
	P.MapChunkSize = 33;
	P.CellSize = 100;
	P.GlobalScale = 1.f;
	P.NoiseGenerationParameters = FNoiseMapGenerationParameters(117,80.f,4,.5f,2.f,FVector2D(13,-61));
	Manager->HeightCurve = NewObject<UCurveFloat>(Manager);
	Manager->HeightCurve->FloatCurve.AddKey(0,.1f);
	Manager->HeightCurve->FloatCurve.AddKey(1,.9f);
	P.HeightCurve = Manager->HeightCurve->FloatCurve;
	Manager->ModifierLibrary = NewObject<UPWGModifierLibrary>();
	auto* Def = NewObject<UPWGModifierDefinition>();
	auto* Registry = Manager->ModifierRegistry.Get();
	FPWGModifierRequest Request;
	Request.DefinitionId = TEXT("Test");
	Request.ModifierId = FGuid::NewGuid();
	Manager->ModifierLibrary->Definitions.Add(Request.DefinitionId,Def);
	FPWGModifierDecision Decision;
	auto& Profile = Def->Profile;
	Profile.Shape = EPWGModifierShape::Circle;
	Profile.Width = 800;
	Profile.Limits.bAllowUnderwater = true; // Height math fixture includes submerged terrain.
	Profile.Depth = 75;
	Profile.BlendDistance = 200;
	Request.Points.AddDefaulted_GetRef().Position = FVector(1600,0,0);
	const FVector2D Edge(1600,0);
	using E = EPWGHeightOperation;
	for (bool Regional : {false,true})
	{
		P.NoiseGenerationParameters.bUseRegionalTerrain = Regional;
		FTerrainSurfaceData Base,Current;
		TestTrue(TEXT("Original"),Manager->TryEvaluateOriginalSurfaceData(Edge,Base));
		Profile.Operation = E::Raise;
		TestTrue(TEXT("Register"),Registry->RegisterModifier(Request,Decision));
		TestTrue(TEXT("No loaded chunk"),Manager->TerrainMap.IsEmpty());
		auto Query = [&](FVector2D XY)
		{
			TestTrue(TEXT("Procedural query"),Manager->TryEvaluateProceduralSurfaceData(XY,Current));
			return Current.Height;
		};
		TestEqual(TEXT("Raise"),Query(Edge),Base.Height+75.f,.001f);
		TestEqual(TEXT("Raw noise preserved"),Current.NoiseValue,Base.NoiseValue);
		Profile.Operation = E::Lower;
		TestTrue(TEXT("Lower update"),Registry->UpdateModifier(Request,Decision));
		TestEqual(TEXT("Lower"),Query(Edge),Base.Height-75.f,.001f);
		Profile.Operation = E::Flatten;
		Profile.Target = EPWGHeightTarget::Explicit;
		Request.ExplicitHeight = 2500;
		TestTrue(TEXT("Explicit"),Registry->UpdateModifier(Request,Decision));
		TestEqual(TEXT("Flat centre"),Query(Edge),2500.f,.001f);
		TestEqual(TEXT("Flat slope"),Current.SlopeDegrees,0.f,.001f);
		Profile.Target = EPWGHeightTarget::BalancedCutFill;
		for (auto Op : {E::Flatten,E::Smooth})
		{
			Profile.Operation = Op;
			TestTrue(TEXT("Update"),Registry->UpdateModifier(Request,Decision));
			const float Z = Query(Edge);
			for (int32 I=0; I<2; ++I)
			{
				const FIntPoint Coord(I,0);
				auto Params = Manager->GetChunkGenerationParameters(Coord);
				auto Map = FNoiseMap::GenerateNoiseMap(33,33,Params.NoiseGenerationParameters);
				auto Apply = FPWGHeightEdits::Capture(Manager,Params,Manager->GetChunkWorldLocation(Coord),FIntPoint::ZeroValue,33);
				if (!TestTrue(TEXT("Captured"),bool(Apply))) continue;
				Apply(Map);
				TestTrue(TEXT("Detailed collision"),Map.UsesDetailedCollision());
				const int32 X = I ? 0 : 32;
				const float Height = FPWGTerrainHeightEvaluator::EvaluateSampleHeight(Map,X,16,P.GetScaledHeightMultiplier(),P.HeightCurve);
				TestEqual(TEXT("Both chunk edges match query"),Height,Z,.001f);
				const auto Normal = FPWGTerrainHeightEvaluator::EvaluateSampleNormal(Map,X,16,100,P.GetScaledHeightMultiplier(),P.HeightCurve);
				TestTrue(TEXT("Normal halo"),Normal.Equals(Current.Normal,.0001));
			}
		}
		Profile.Shape = EPWGModifierShape::OpenCorridor;
		Profile.Target = EPWGHeightTarget::PathElevation;
		Profile.Operation = E::Grade;
		Request.Points[0].Position = FVector(600,0,500);
		Request.Points.AddDefaulted_GetRef().Position = FVector(2600,0,700);
		TestTrue(TEXT("Grade"),Registry->UpdateModifier(Request,Decision));
		TestEqual(TEXT("Interpolated grade"),Query(Edge),600.f,.001f);
		Profile.Corridor.CrownHeight = 8.f;
		Profile.Corridor.FlatCoreFraction = .5f;
		Profile.Corridor.bOverrideHeightBlend = true;
		Profile.Corridor.HeightBlendDistance = 400;
		TestTrue(TEXT("Profiled grade"),Registry->UpdateModifier(Request,Decision));
		TestEqual(TEXT("Level core"),Query({1600,200}),600.f,.001f);
		TestEqual(TEXT("Crown drop"),Query({1600,400}),592.f,.001f);
		FTerrainSurfaceData Shoulder;
		Manager->TryEvaluateOriginalSurfaceData({1600,600},Shoulder);
		TestEqual(TEXT("Independent shoulder"),Query({1600,600}),.5f*(Shoulder.Height+592.f),.001f);
		Profile.Limits.bCheckEarthwork = true;
		Profile.Limits.MaxCut = Profile.Limits.MaxFill = Profile.Limits.MaxHeightRange = 0.f;
		TestFalse(TEXT("Reject excessive earthwork"),Registry->UpdateModifier(Request,Decision,true));
		TestTrue(TEXT("Bounded earthwork"),Decision.Corridor.Stations==11 &&
			(Decision.Corridor.MaxCut>0 || Decision.Corridor.MaxFill>0));
		Profile.Limits.bCheckEarthwork = false;
		Profile.Corridor = {};
		Profile.Operation = E::Carve;
		TestTrue(TEXT("Carve"),Registry->UpdateModifier(Request,Decision));
		TestEqual(TEXT("Cut only"),Query(Edge),FMath::Min(Base.Height,525.f),.001f);
		TestTrue(TEXT("Remove"),Registry->RemoveModifier(Request.ModifierId));
		TestEqual(TEXT("Restored"),Query(Edge),Base.Height,.001f);
		Request.Points.SetNum(1);
		Request.Points[0].Position = FVector(1600,0,0);
		Profile.Shape = EPWGModifierShape::Circle;
		Profile.Target = EPWGHeightTarget::BalancedCutFill;
	}
	World->DestroyWorld(false);
	return true;
}
#endif
