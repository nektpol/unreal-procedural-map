// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Actors/PWGTerrainChunk.h"
#include "Terrain/Modifiers/PWGHeightEdits.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGHeightRefreshTest,"PWG.Generation.Modifiers.LocalRefresh",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGHeightRefreshTest::RunTest(const FString& Parameters)
{
	auto* World = UWorld::CreateWorld(EWorldType::Game,false);
	auto* Manager = World->SpawnActor<APWGTerrainManager>();
	auto& P = Manager->ChunkGenerationParameters;
	P.MapChunkSize = 33;
	P.CellSize = 100;
	P.GlobalScale = 1.f;
	P.NoiseGenerationParameters = FNoiseMapGenerationParameters(117,80.f,4,.5f,2.f,FVector2D(13,-61));
	P.HeightCurve.AddKey(0,.1f);
	P.HeightCurve.AddKey(1,.9f);
	Manager->ModifierLibrary = NewObject<UPWGModifierLibrary>();
	auto* Def = NewObject<UPWGModifierDefinition>();
	Def->Profile.Shape = EPWGModifierShape::Circle;
	Def->Profile.Width = 800;
	Def->Profile.Depth = 100;
	Def->Profile.Operation = EPWGHeightOperation::Raise;
	Def->Profile.MaxVisualLOD = 1;
	FPWGModifierRequest Request;
	Request.DefinitionId = TEXT("Test");
	Request.Points.AddDefaulted_GetRef().Position = FVector(1600,0,0);
	Manager->ModifierLibrary->Definitions.Add(Request.DefinitionId,Def);
	TArray<APWGTerrainChunk*> Chunks;
	for (int32 I=0; I<3; ++I)
	{
		auto* C = World->SpawnActor<APWGTerrainChunk>();
		const FIntPoint Coord(I,0);
		C->SetOwner(Manager);
		C->SetChunkCoordinate(Coord);
		C->SetActorLocation(Manager->GetChunkWorldLocation(Coord));
		C->SetChunkParameters(Manager->GetChunkGenerationParameters(Coord));
		C->SetChunkVisible(false);
		C->SetLOD(INDEX_NONE);
		C->GenerateNoiseMap();
		Manager->TerrainMap.Add(Coord,C);
		Chunks.Add(C);
	}
	const uint64 Unrelated = Chunks[2]->GenerationID;
	FPWGModifierDecision Decision;
	TestTrue(TEXT("Registered"),Manager->ModifierRegistry->RegisterModifier(Request,Decision));
	TestEqual(TEXT("Only seam pair"),Manager->PendingHeightChunks.Num(),2);
	TestEqual(TEXT("Unrelated chunk untouched"),Chunks[2]->GenerationID,Unrelated);
	for (int32 I=0; I<2; ++I)
	{
		auto* C = Chunks[I];
		FNoiseMap Map = C->NoiseMap.CopySource();
		auto Apply = FPWGHeightEdits::Capture(Manager,C->GenerationParameters,C->GetActorLocation(),FIntPoint::ZeroValue,33);
		if (!TestTrue(TEXT("Cached source"),Map.IsValid() && !!Apply)) continue;
		Apply(Map);
		TestEqual(TEXT("Clamp distant LOD"),Map.ResolveVisualLOD(5),1);
		TestEqual(TEXT("Keep near LOD"),Map.ResolveVisualLOD(0),0);
		TestEqual(TEXT("Keep hidden"),Map.ResolveVisualLOD(INDEX_NONE),INDEX_NONE);
		TestEqual(TEXT("Removal releases LOD"),Map.CopySource().ResolveVisualLOD(5),5);
		C->PendingHeights = MakeShared<TPWGTerrainTrackedPayload<FNoiseMap>,ESPMode::ThreadSafe>(
			FTerrainAsyncMemoryTrackerPtr(),ETerrainAsyncMemoryCategory::NoiseResult,MoveTemp(Map));
		Manager->PublishHeightGroups();
		TestEqual(TEXT("Only publish together"),Chunks[0]->NoiseMap.HasModifiedHeights(),I==1);
	}
	TestTrue(TEXT("Pair finished"),Manager->PendingHeightChunks.IsEmpty() && Chunks[1]->NoiseMap.HasModifiedHeights());
	TArray<FVector> Seam;
	for (int32 I=0; I<2; ++I)
	{
		const FTerrainMeshData Mesh(Chunks[I]->NoiseMap,100,P.GetScaledHeightMultiplier(),P.HeightCurve,I);
		for (auto V : Mesh.GetVertices())
		{
			V.X += 3200*I;
			if (V.X != 1600) continue;
			if (!I) Seam.Add(V);
			else TestTrue(TEXT("Mixed LOD boundary"),Seam.RemoveSingle(V)==1);
		}
		if (!I) TestEqual(TEXT("Full resolution border"),Seam.Num(),33);
	}
	TestTrue(TEXT("All matched"),Seam.IsEmpty());
	World->DestroyWorld(false);
	return true;
}
#endif
