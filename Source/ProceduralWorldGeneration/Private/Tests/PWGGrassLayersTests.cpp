// Developed by Neko Creative Technologies

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2DArray.h"
#include "Materials/Material.h"
#include "Terrain/Surface/PWGSurfaceLibrary.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"
#include "Terrain/Actors/PWGTerrainChunk.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Foliage/PWGFoliageComponent.h"
#include "Terrain/Foliage/PWGGrassBuild.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGBiomeFoliageTest, "PWG.Generation.Biomes.Foliage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGBiomeFoliageTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	auto* Manager = World->SpawnActor<APWGTerrainManager>();
	auto* Chunk = World->SpawnActor<APWGTerrainChunk>();
	Chunk->SetOwner(Manager);
	Manager->BiomeTintStrength = .5f;
	Manager->BiomePalette = NewObject<UPWGBiomePalette>(Manager);
	auto& Rules = Manager->BiomePalette->Biomes;
	Rules.Reset();
	auto& First = Rules.AddDefaulted_GetRef();
	First.Id = TEXT("Dry");
	First.GroundTint = FLinearColor(2, 1, 0);
	auto& Second = Rules.AddDefaulted_GetRef();
	Second.Id = TEXT("Wet");
	Second.Weight = 3.f;

	auto* D = NewObject<UPWGFoliageDefinition>(Chunk);
	D->Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	D->Density = D->FarFraction = D->MinScale = D->MaxScale = 1.f;
	D->PatchSize = 300.f;
	FChunkGenerationParameters Settings;
	Settings.CellSize = 100;
	Settings.GlobalScale = 1;
	Settings.MapChunkSize = 21;
	Settings.GrassDefinition = D;
	FProcMeshSection Section;
	for (const FVector& P : TArray<FVector>{{-1000,-1000,1500}, {1000,-1000,1500}, {1000,1000,1500}, {-1000,1000,1500}})
	{
		Section.ProcVertexBuffer.AddDefaulted_GetRef().Position = P;
	}
	Section.ProcIndexBuffer = {0,1,2,0,2,3};
	auto Batch = [Chunk]() { return NewObject<UPWGFoliageComponent>(Chunk); };
	auto* Far = Batch();
	auto* Mid = Batch();
	auto* NearBatch = Batch();
	auto Build = [&]() {
		Far->BuildGrass(Settings, FIntPoint(-2,1), Section, *Mid, *NearBatch);
		return Far->GetInstanceCount();
	};
	const int32 Original = Build();
	D->BiomeResponses.FindOrAdd(TEXT("Wet")).Coverage = 0.f;
	D->BiomeResponses.FindOrAdd(TEXT("Dry")).Scale = 1.4f;
	D->GroundTintInfluence = 1.f;
	const int32 Mixed = Build();
	TestTrue(TEXT("Weighted thinning across two biomes"), Mixed > 0 && Mixed < Original);
	FTransform A, B;
	if (Far->GetInstanceTransform(0, A))
	{
		TestTrue(TEXT("Weighted size"), A.GetScale3D().Equals(FVector(1.1), .0001));
		const auto& Data = Far->PerInstanceSMCustomData;
		if (TestEqual(TEXT("One tint per instance"), Data.Num(), Mixed * 3))
		{
			TestEqual(TEXT("Warm red"), Data[0], .125f, .0001f);
			TestEqual(TEXT("Reduced blue"), Data[2], -.125f, .0001f);
		}
	}
	// A tiny upload budget exercises offsets, custom-data slices and the empty distance bands.
	auto* Sliced = Batch();
	FPWGGrassBuild Job(Settings, FIntPoint(-2,1), *D, 0, Manager, FVector2D::ZeroVector);
	Job.Generate(FPWGGrassSurface(Section));
	UPWGFoliageComponent* Targets[] = {Sliced, Mid, NearBatch};
	for (int32 Pass = 0; Job.BandIndex < 3 && Pass < Mixed + 3; ++Pass)
	{
		int32 Remaining = 7;
		const int32 Before = Sliced->GetInstanceCount();
		Job.Submit(*Targets[Job.BandIndex], D->Mesh.Get(), Remaining);
		TestTrue(TEXT("Respect instance cap"), Sliced->GetInstanceCount() - Before <= 7 && Remaining >= 0);
	}
	TestEqual(TEXT("All bands submitted"), Job.BandIndex, 3);
	TestEqual(TEXT("Sliced count"), Sliced->GetInstanceCount(), Mixed);
	TestTrue(TEXT("Sliced tints"), Sliced->PerInstanceSMCustomData == Far->PerInstanceSMCustomData);
	for (int32 I = 0; I < Mixed; ++I)
	{
		FTransform Expected, Actual;
		TestTrue(TEXT("Stable sliced transform"), Far->GetInstanceTransform(I, Expected)
			&& Sliced->GetInstanceTransform(I, Actual) && Expected.Equals(Actual));
	}
	const float PreviousWeight = Rules[1].Weight;
	Rules[1].Weight = 3.f * Rules[0].Weight;
	Rules[1].bTundraSurface = true;
	TestEqual(TEXT("Tundra core excludes neighbouring meadow layers"), Build(), 0);
	Rules[1].bTundraSurface = false;
	Rules[1].Weight = PreviousWeight;
	Rules[1].bSnowSurface = true;
	TestEqual(TEXT("Snow excludes meadow growth"), Build(), 0);
	Manager->SurfaceLibrary = NewObject<UPWGSurfaceLibrary>(Manager);
	Manager->SurfaceLibrary->BaseColorArray = NewObject<UTexture2DArray>();
	Manager->SurfaceLibrary->NormalArray = NewObject<UTexture2DArray>();
	Manager->SurfaceLibrary->PackedARHArray = NewObject<UTexture2DArray>();
	Manager->SurfaceMaterial = UMaterial::GetDefaultMaterial(MD_Surface);
	Rules[1].bTundraSurface = true;
	Rules[1].bDesertSurface = true;
	TestEqual(TEXT("Universal foliage ignores legacy terrain masks"), Build(), Mixed);
	Rules[1].bDesertSurface = false;
	Rules[1].bTundraSurface = false;
	Manager->SurfaceMaterial = nullptr;
	Manager->SurfaceLibrary = nullptr;
	Rules[1].bSnowSurface = false;
	TestEqual(TEXT("Repeat count"), Build(), Mixed);
	TestTrue(TEXT("Repeat transform"), Far->GetInstanceTransform(0, B) && A.Equals(B));
	D->BiomeResponses.FindOrAdd(TEXT("Dry")).Coverage = 0.f;
	TestEqual(TEXT("Excluded biomes"), Build(), 0);
	D->BiomeResponses.Reset();
	D->GroundTintInfluence = 0.f;
	TestEqual(TEXT("Restore legacy layer"), Build(), Original);
	TestTrue(TEXT("No stale tint"), Far->PerInstanceSMCustomData.IsEmpty());
	World->DestroyWorld(false);
	return !HasAnyErrors();
}
#endif
