// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Hydrology/PWGHydrologyGrid.h"
#include "Hydrology/PWGHydrologyLibrary.h"
#include "Biomes/PWGBiomeSampler.h"
#include "Engine/World.h"
#include "Terrain/Actors/PWGTerrainManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGGridTest,"PWG.Generation.Hydrology.RegionalGrid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGGridTest::RunTest(const FString& Parameters)
{
	FPWGHydrologyLayout G{7,325.25,1};
	FIntPoint R;
	TestTrue(TEXT("Negative partition"),G.Locate(FVector2D(-.1,0),R) && R==FIntPoint(-1,0));
	TestTrue(TEXT("Exact edge"),G.Locate(G.Position({-2,1},7,7),R) && R==FIntPoint(-1,2));
	FPWGHydrologyLayout Oversize{MAX_int32,1,1};
	TestTrue(TEXT("Overflow"),Oversize.Bytes()==0);
	Oversize.Cells = 512;
	TestTrue(TEXT("Budget"),Oversize.Bytes()==0);

	auto* World = UWorld::CreateWorld(EWorldType::Game,false);
	auto* M = World->SpawnActor<APWGTerrainManager>();
	auto& P = M->ChunkGenerationParameters;
	P.MapChunkSize = 33;
	P.CellSize = 175;
	P.GlobalScale = 1.f;
	P.WaterLevel = 1000.f;
	P.NoiseGenerationParameters = FNoiseMapGenerationParameters(117,80.f,4,.5f,2.f,FVector2D(13,-61));
	M->HeightCurve = NewObject<UCurveFloat>(M);
	M->HeightCurve->FloatCurve.AddKey(0,.1f);
	M->HeightCurve->FloatCurve.AddKey(1,.9f);
	FString Error;
	TestTrue(TEXT("Missing library"),!M->RequestHydrologyGrid({0,0},Error) && !Error.IsEmpty());
	for (bool Regional : {false,true})
	{
		P.NoiseGenerationParameters.bUseRegionalTerrain = Regional;
		P.NoiseGenerationParameters.RegionalTerrain.bUseBasins = true;
		const auto Preview = M->MakeBiomePreview();
		TArray<FPWGHydrologySample> A,B,C;
		if (!TestTrue(TEXT("Adjacent regions"),G.Build(Preview,{-1,-1},A) && G.Build(Preview,{0,-1},B) &&
			G.Build(Preview,{-1,0},C) && A.Num()==64)) continue;
		auto Same = [](const FPWGHydrologySample& L,const FPWGHydrologySample& H)
		{
			return L.AltitudeMeters==H.AltitudeMeters && L.Temperature==H.Temperature &&
				L.Precipitation==H.Precipitation && L.Moisture==H.Moisture;
		};
		for (int32 I=0; I<8; ++I)
		{
			TestTrue(TEXT("East border"),Same(A[I*8+7],B[I*8]));
			TestTrue(TEXT("North border"),Same(A[56+I],C[I]));
			FPWGEnvironmentData Ref;
			const auto XY = G.Position({-1,-1},I,I);
			const auto& S = A[I*9];
			TestTrue(TEXT("Natural sample matches terrain"),M->TryGetEnvironmentData(XY,Ref,EPWGEnvironmentQueryMode::ProceduralOnly)
				&& FMath::IsNearlyEqual(S.AltitudeMeters,Ref.AltitudeMetres,.001f)
				&& FMath::IsNearlyEqual(S.Temperature,Ref.Temperature,.0001f)
				&& FMath::IsNearlyEqual(S.Precipitation,Ref.Precipitation,.0001f)
				&& FMath::IsNearlyEqual(S.Moisture,Ref.Moisture,.0001f));
		}
		TAtomic<bool> Stop{true};
		TestTrue(TEXT("Cancelled without partial data"),!G.Build(Preview,{0,0},A,&Stop) && A.IsEmpty());
	}
	auto* L=NewObject<UPWGHydrologyLibrary>(M);
	M->HydrologyLibrary=L;
	L->Generation=NewObject<UPWGHydrologyGeneration>(M);
	L->Generation->CellsPerRegion=7;
	auto Request=[&](){return M->RequestConnectedHydrologyGrid({0,0},Error);};
	FIntPoint First,Region,Local;
	auto* A=Request();
	auto* B=Request();
	if (TestTrue(TEXT("Independent handles"),A && B && A!=B && !A->bCacheHit && B->bCacheHit))
	{
		A->CancelGrid();
		TestTrue(TEXT("Reader survives"),B->GetGridState()!=EPWGGridState::Cancelled);
		TestTrue(TEXT("Origin"),B->RegionToGridCell({0,0},{0,0},First) && First==FIntPoint(7,7));
		TestTrue(TEXT("Negative exit"),B->GridToRegionCell({-1,7},Region,Local) && Region==FIntPoint(-2,0) && Local==FIntPoint(6,0));
		TestFalse(TEXT("Reject outside region"),B->RegionToGridCell({2,0},{0,0},First));
		++M->ChunkGenerationParameters.NoiseGenerationParameters.Seed;
		auto* C=Request();
		TestTrue(TEXT("Seed invalidation"),C && !C->bCacheHit);
		if (C) C->CancelGrid();
		M->ClearHydrologyCache();
		TestTrue(TEXT("Clearing preserves reader"),B->GetGridState()!=EPWGGridState::Cancelled);
		B->CancelGrid();
	}
	World->DestroyWorld(false);
	return true;
}
#endif
