// Developed by Neko Creative Technologies

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"
#include "Terrain/Actors/PWGTerrainChunk.h"
#include "Terrain/Foliage/PWGFoliageComponent.h"
#include "Terrain/Foliage/PWGFoliageDefinition.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGGrassLayersTest, "PWG.Generation.GrassLayers", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGGrassLayersTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	APWGTerrainChunk* Chunk = World->SpawnActor<APWGTerrainChunk>();
	auto* Grass = NewObject<UPWGFoliageDefinition>(Chunk, TEXT("TestGrass"));
	auto* Flowers = NewObject<UPWGFoliageDefinition>(Chunk, TEXT("TestFlowers"));
	Grass->Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	Flowers->Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Flowers->GenerationDistance = 1500.f;
	Grass->FarFraction = Flowers->FarFraction = 1.f;
	Grass->Density = Flowers->Density = 1.f;
	Grass->PatchSize = Flowers->PatchSize = 300.f;
	FChunkGenerationParameters Settings;
	Settings.DrawType = ENoiseDrawType::Mesh;
	Settings.CellSize = 100;
	Settings.GlobalScale = 1;
	Settings.MapChunkSize = 21;
	Settings.GrassDefinition = Grass;
	Settings.AdditionalGrassDefinitions = {nullptr, Grass, Flowers, Flowers};

	FProcMeshSection Section;
	for (const FVector& P : TArray<FVector>{{-1000,-1000,1500}, {1000,-1000,1500}, {1000,1000,1500}, {-1000,1000,1500}})
	{
		Section.ProcVertexBuffer.AddDefaulted_GetRef().Position = P;
		Section.SectionLocalBox += P;
	}
	Section.ProcIndexBuffer = {0,1,2,0,2,3};
	Chunk->SetChunkParameters(Settings);
	Chunk->SetChunkVisible(true);
	Chunk->SetGrassDistanceSquared(0);
	TestEqual(TEXT("Ignore empty and duplicate definitions"), Chunk->GrassLayers.Num(), 2);
	Chunk->TerrainMesh->SetProcMeshSection(0, Section);
	Chunk->CurrentLOD = 0;
	Chunk->RefreshGrass();
	if (Chunk->GrassLayers.Num() == 2 && TestNotNull(TEXT("Extra layer registered"), Chunk->GrassLayers[1].FarBatch.Get()))
	{
		auto* Extra = Chunk->GrassLayers[1].FarBatch.Get();
		TestTrue(TEXT("Both layers generated"), Chunk->Grass->GetInstanceCount() > 0 && Extra->GetInstanceCount() > 0);
		TestTrue(TEXT("Distinct meshes"), Chunk->Grass->GetStaticMesh() == Grass->Mesh && Extra->GetStaticMesh() == Flowers->Mesh);
		FTransform Base, Flower, Repeat;
		Chunk->Grass->GetInstanceTransform(0, Base);
		Extra->GetInstanceTransform(0, Flower);
		TestFalse(TEXT("Distinct seed streams"), Base.Equals(Flower));
		Chunk->SetGrassDistanceSquared(1600.0 * 1600.0);
		TestEqual(TEXT("Flower range independent"), Extra->GetInstanceCount(), 0);
		TestTrue(TEXT("Grass remains"), Chunk->Grass->GetInstanceCount() > 0);
		Chunk->SetGrassDistanceSquared(0);
		TestTrue(TEXT("Repeatable on return"), Extra->GetInstanceTransform(0, Repeat) && Flower.Equals(Repeat));
		Chunk->SetChunkVisible(false);
		TestEqual(TEXT("Hidden layers cleared"), Extra->GetInstanceCount() + Chunk->Grass->GetInstanceCount(), 0);
		Settings.AdditionalGrassDefinitions.Reset();
		Chunk->SetChunkParameters(Settings);
		Chunk->SetChunkVisible(true);
		Chunk->CurrentLOD = 0;
		Chunk->SetGrassDistanceSquared(0);
		TestTrue(TEXT("Original base placement preserved"), Chunk->Grass->GetInstanceTransform(0, Repeat) && Base.Equals(Repeat));
		TestNull(TEXT("No stale mesh after reuse"), Extra->GetStaticMesh());
		Settings.GrassDefinition = nullptr;
		Settings.AdditionalGrassDefinitions.Add(Flowers);
		Chunk->SetChunkParameters(Settings);
		Chunk->CurrentLOD = 0;
		Chunk->SetGrassDistanceSquared(0);
		TestTrue(TEXT("Flowers alone keep their pattern"), Chunk->Grass->GetInstanceTransform(0, Repeat) && Flower.Equals(Repeat));
	}
	World->DestroyWorld(false);
	return !HasAnyErrors();
}

#endif
