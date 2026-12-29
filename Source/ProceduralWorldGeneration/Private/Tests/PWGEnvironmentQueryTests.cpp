// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS

#include "Biomes/PWGBiomeSampler.h"
#include "Curves/CurveFloat.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Terrain/Actors/PWGTerrainChunk.h"
#include "Terrain/Actors/PWGTerrainManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGEnvironmentQueryTest, "PWG.Generation.Biomes.EnvironmentQueries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGEnvironmentQueryTest::RunTest(const FString& Parameters)
{
	using EMode = EPWGEnvironmentQueryMode;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	auto* Manager = World->SpawnActor<APWGTerrainManager>();
	auto* Chunk = World->SpawnActor<APWGTerrainChunk>();
	auto& P = Manager->ChunkGenerationParameters;
	P.MapChunkSize = 33;
	P.CellSize = 175;
	P.GlobalScale = 1.f;
	P.WaterLevel = 1000.f;
	P.NoiseGenerationParameters = FNoiseMapGenerationParameters(117, 80.f, 4, .5f, 2.f, FVector2D(13,-61));
	Manager->HeightCurve = NewObject<UCurveFloat>(Manager);
	Manager->HeightCurve->FloatCurve.AddKey(0, .1f);
	Manager->HeightCurve->FloatCurve.AddKey(1, .9f);
	const double Half = P.GetChunkWorldSize() * .5;

	FPWGEnvironmentData Result;
	for (bool bRegional : {false,true})
	{
		P.NoiseGenerationParameters.bUseRegionalTerrain = bRegional;
		P.NoiseGenerationParameters.RegionalTerrain.bUseBasins = true;
		const auto Preview = Manager->MakeBiomePreview();
		for (FVector2D XY : {FVector2D(-Half,-Half), FVector2D(Half,Half), FVector2D(-Half-.25,121.75), FVector2D(41415.5,-95123.75)})
		{
			FPWGEnvironmentData Procedural;
			TestTrue(TEXT("Fallback before generation"), Manager->TryGetEnvironmentData(XY, Procedural));
			TestTrue(TEXT("No chunk requested"), Manager->TerrainMap.IsEmpty() && !Procedural.bFromLoadedChunk);
			const auto Atlas = Preview.Sample(XY);
			TestEqual(TEXT("Atlas height"), Procedural.AltitudeMetres, Atlas.AltitudeMetres, .0001f);
			TestEqual(TEXT("Atlas temperature"), Procedural.Temperature, Atlas.Temperature, .0001f);
			TestEqual(TEXT("Atlas rainfall"), Procedural.Precipitation, Atlas.Precipitation, .0001f);
			TestEqual(TEXT("Atlas moisture"), Procedural.Moisture, Atlas.Moisture, .0001f);
			TestTrue(TEXT("Default rule classified"), Procedural.bHasBiome);
			for (int32 I = 0; I < Atlas.Weights.Num(); ++I)
			{
				TestEqual(TEXT("Atlas weight by ID"), Procedural.BiomeWeights.FindRef(Preview.Biomes.GetRules()[I].Id), Atlas.Weights[I], .0001f);
			}

			const auto Coord = Procedural.Surface.ChunkCoordinate;
			Chunk->SetActorLocation(Manager->GetChunkWorldLocation(Coord));
			Chunk->SetChunkCoordinate(Coord);
			auto Params = Manager->GetChunkGenerationParameters(Coord);
			Params.HeightCurve = Manager->HeightCurve->FloatCurve;
			Chunk->SetChunkParameters(Params);
			Manager->TerrainMap.Add(Coord, Chunk);
			Result = Procedural;
			TestFalse(TEXT("Not ready for loaded-only"), Manager->TryGetEnvironmentData(XY, Result, EMode::LoadedOnly));
			TestTrue(TEXT("Failed query clears previous output"), Result.DominantBiomeId.IsNone() && Result.BiomeWeights.IsEmpty() && !Result.bHasBiome);
			TestTrue(TEXT("Noise pending falls back"), Manager->TryGetEnvironmentData(XY, Result) && !Result.bFromLoadedChunk);
			Chunk->GenerateNoiseMap();
			TestTrue(TEXT("Loaded without visual mesh"), Manager->TryGetEnvironmentData(XY, Result, EMode::LoadedOnly) && Result.bFromLoadedChunk);
			TestEqual(TEXT("Same elevation"), Result.Surface.Height, Procedural.Surface.Height, .001f);
			TestTrue(TEXT("Same normal"), Result.Surface.Normal.Equals(Procedural.Surface.Normal, .0001));
			TestEqual(TEXT("Dominant ID"), Result.DominantBiomeId, Procedural.DominantBiomeId);
			TestEqual(TEXT("Secondary ID"), Result.SecondaryBiomeId, Procedural.SecondaryBiomeId);
			TestEqual(TEXT("Dominant weight"), Result.DominantWeight, Result.BiomeWeights.FindRef(Result.DominantBiomeId));
			TestEqual(TEXT("Secondary weight"), Result.SecondaryWeight, Result.BiomeWeights.FindRef(Result.SecondaryBiomeId));
			TestTrue(TEXT("Default prefers ready chunk"), Manager->TryGetEnvironmentData(XY, Result) && Result.bFromLoadedChunk);
			TestTrue(TEXT("Forced procedural bypasses loaded noise"), Manager->TryGetEnvironmentData(XY, Result, EMode::ProceduralOnly) && !Result.bFromLoadedChunk);
			Manager->TerrainMap.Reset();
		}
	}
	Manager->BiomePalette = NewObject<UPWGBiomePalette>(Manager);
	auto& Rules = Manager->BiomePalette->Biomes;
	Rules.SetNum(1);
	Rules[0].Id = TEXT("TestMeadow");
	TestTrue(TEXT("Custom palette"), Manager->TryGetEnvironmentData(FVector2D::ZeroVector, Result) && Result.DominantBiomeId == TEXT("TestMeadow") && Result.SecondaryBiomeId.IsNone());
	Rules[0].MinimumAltitude = 1.e6f;
	TestTrue(TEXT("Unclassified still returns climate"), Manager->TryGetEnvironmentData(FVector2D::ZeroVector, Result) && !Result.bHasBiome && Result.BiomeWeights.IsEmpty());
	TestFalse(TEXT("Unsafe coordinate"), Manager->TryGetEnvironmentData(FVector2D(1.e20, 0), Result));
	P.CellSize = 0;
	TestFalse(TEXT("Invalid grid"), Manager->TryGetEnvironmentData(FVector2D::ZeroVector, Result));
	World->DestroyWorld(false);
	return !HasAnyErrors();
}
#endif
