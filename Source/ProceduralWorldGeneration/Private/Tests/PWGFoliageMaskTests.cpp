// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Hydrology/PWGHydrologyLibrary.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"
#include "Terrain/Actors/PWGTerrainChunk.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Foliage/PWGFoliageComponent.h"
#include "Terrain/Foliage/PWGGrassBuild.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGFoliageMaskTest,"PWG.Generation.Modifiers.FoliageSuppression",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGFoliageMaskTest::RunTest(const FString& Parameters)
{
	auto* World = UWorld::CreateWorld(EWorldType::Game,false);
	auto* Manager = World->SpawnActor<APWGTerrainManager>();
	auto* Chunk = World->SpawnActor<APWGTerrainChunk>();
	Chunk->SetOwner(Manager);
	const FVector Center(4000,-2000,0);
	Chunk->SetActorLocation(Center);
	const FIntPoint Coord(2,-1);
	Chunk->SetChunkCoordinate(Coord);
	Manager->TerrainMap.Add(Coord,Chunk);
	auto* Grass = NewObject<UPWGFoliageDefinition>(Chunk);
	auto* Flower = NewObject<UPWGFoliageDefinition>(Chunk);
	Grass->FoliageTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("PWG.Foliage.Grass")));
	Flower->FoliageTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("PWG.Foliage.Flowers.Starblooms")));
	for (auto* D : {Grass,Flower})
	{
		D->Mesh = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
		D->Density = 1.f;
		D->Spacing = 50;
		D->PatchSize = 300;
	}
	FChunkGenerationParameters P;
	P.DrawType = ENoiseDrawType::Mesh;
	P.MapChunkSize = 21;
	P.CellSize = 100;
	P.GlobalScale = 1;
	P.GrassDefinition = Grass;
	P.AdditionalGrassDefinitions.Add(Flower);
	FProcMeshSection Section;
	for (FVector V : TArray<FVector>{{-1000,-1000,1500},{1000,-1000,1500},{1000,1000,1500},{-1000,1000,1500}})
	{
		Section.ProcVertexBuffer.AddDefaulted_GetRef().Position = V;
		Section.SectionLocalBox += V;
	}
	Section.ProcIndexBuffer = {0,1,2,0,2,3};
	Chunk->SetChunkParameters(P);
	Chunk->SetChunkVisible(true);
	Chunk->SetGrassDistanceSquared(0);
	Chunk->TerrainMesh->SetProcMeshSection(0,Section);
	Chunk->CurrentLOD = 0;
	Chunk->RefreshGrass();
	auto Locations = [Chunk](int32 Index)
	{
		auto& Layer = Chunk->GrassLayers[Index];
		TArray<FVector> Result;
		for (auto* Batch : {Layer.NearBatch.Get(),Layer.MediumBatch.Get(),Layer.FarBatch.Get()})
			for (int32 I=0; I<Batch->GetInstanceCount(); ++I)
			{
				FTransform T;
				Batch->GetInstanceTransform(I,T,true);
				Result.Add(T.GetLocation());
			}
		return Result;
	};
	const auto Base = Locations(0), Extra = Locations(1);
	TestTrue(TEXT("Initial layers"),Base.Num()>0 && Extra.Num()>0);
	Manager->ModifierLibrary = NewObject<UPWGModifierLibrary>();
	auto* Registry = Manager->ModifierRegistry.Get();
	auto* Def = NewObject<UPWGModifierDefinition>();
	auto& Profile = Def->Profile;
	Profile.Shape = EPWGModifierShape::Circle;
	Profile.Width = 800;
	Profile.BlendDistance = 400;
	Profile.Clearance = 100;
	Profile.bSuppressFoliage = true;
	Profile.Overlap = EPWGModifierOverlap::Allow;
	Profile.FoliageTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("PWG.Foliage.Flowers")));
	FPWGModifierRequest R;
	R.DefinitionId = TEXT("Mask");
	R.ModifierId = FGuid::NewGuid();
	R.Points.AddDefaulted_GetRef().Position = Center;
	Manager->ModifierLibrary->Definitions.Add(R.DefinitionId,Def);
	FPWGModifierDecision Decision;
	TestTrue(TEXT("Preview"),Registry->PreviewModifier(R).Policy==EPWGModifierOverlap::Allow && Locations(1)==Extra);
	TestTrue(TEXT("Register"),Registry->RegisterModifier(R,Decision));
	TestFalse(TEXT("No height refresh"),Chunk->IsHeightRefreshPending());
	TestTrue(TEXT("Parent tag preserves grass"),Locations(0)==Base);
	auto Expected = Extra;
	Expected.RemoveAll([&](FVector V){return FVector::Dist2D(Center,V)<=500.;});
	TestTrue(TEXT("Subset across bands"),Expected.Num()>0 && Expected.Num()<Extra.Num() && Locations(1).Num()==Expected.Num());
	TestTrue(TEXT("Inclusive clearance"),Registry->IsFoliageSuppressed({4500,-2000},Flower));
	TestFalse(TEXT("Height blend excluded"),Registry->IsFoliageSuppressed({4501,-2000},Flower));
	Chunk->RefreshGrass();
	TestTrue(TEXT("Rebuild preserves pattern"),Locations(1)==Expected);
	Profile.FoliageTags.Reset();
	FPWGModifierRequest Second = R;
	Second.ModifierId = FGuid::NewGuid();
	TestTrue(TEXT("Overlap"),Registry->RegisterModifier(Second,Decision));
	TestTrue(TEXT("Empty filter covers all"),Locations(0).Num()<Base.Num());
	TestTrue(TEXT("Remove second"),Registry->RemoveModifier(Second.ModifierId));
	TestTrue(TEXT("First still active"),Locations(0)==Base && Locations(1)==Expected);
	R.Points[0].Position.X += 2000;
	TestTrue(TEXT("Move"),Registry->UpdateModifier(R,Decision));
	TestTrue(TEXT("Restored both"),Locations(0)==Base && Locations(1)==Extra);
	TestTrue(TEXT("Unloaded point"),Registry->IsFoliageSuppressed({6000,-2000},Grass));
	Profile.Shape = EPWGModifierShape::OpenCorridor;
	R.Points[0].Position = Center-FVector(1000,0,0);
	R.Points.AddDefaulted_GetRef().Position = Center+FVector(1000,0,0);
	R.Points[1].WidthScale = 2;
	TestTrue(TEXT("Tapered path"),Registry->UpdateModifier(R,Decision));
	TestFalse(TEXT("Narrow end"),Registry->IsFoliageSuppressed({3000,-1300},Grass));
	TestTrue(TEXT("Wide end"),Registry->IsFoliageSuppressed({5000,-1300},Grass));
	Profile.bSuppressFoliage = false;
	TestTrue(TEXT("Disable"),Registry->UpdateModifier(R,Decision));
	TestTrue(TEXT("Restored after disable"),Locations(0)==Base && Locations(1)==Extra);
	// Exact bank wetness, matching foliage tags and positive riparian placement all
	// use the same footprint, including when a previously dry chunk gains a bank.
	auto* Bank = NewObject<UPWGWaterEnvironment>();
	Bank->MoistureStrength = .8f;
	Bank->WetBandMeters = 1.f;
	Bank->MoistureReachMeters = 4.f;
	Bank->FoliageTags = Grass->FoliageTags;
	FPWGModifierRecord Lake;
	Lake.Profile.Shape = EPWGModifierShape::Box;
	Lake.Profile.Length = Lake.Profile.Width = 600;
	Lake.Request.ModifierId = FGuid(1,2,3,4);
	Lake.Request.Points.AddDefaulted_GetRef().Position = Center;
	Bank->ApplyBankSettings(Lake);
	Flower->MinimumBankWetness = .4f;
	Chunk->RefreshGrass();
	TestTrue(TEXT("Bank-only species absent on dry ground"),Locations(1).IsEmpty());
	Registry->ReplaceShoreMasks({Lake});
	// This fixture has a hand-built section and no streaming scheduler. In PIE,
	// publishing the pending surface mask calls RefreshGrass on the new mesh.
	Chunk->RefreshGrass();
	const FVector2D XY(Center);
	TestEqual(TEXT("Full strength throughout wet band"),Registry->SampleEnvironmentMask(XY+FVector2D(400,0)).Wetness,.8f);
	TestEqual(TEXT("Fade at half moisture reach"),Registry->SampleEnvironmentMask(XY+FVector2D(600,0)).Wetness,.4f);
	TestEqual(TEXT("Dry beyond reach"),Registry->SampleEnvironmentMask(XY+FVector2D(801,0)).Wetness,0.f);
	TestTrue(TEXT("Shore clears tagged grass"),Registry->IsFoliageSuppressed(XY,Grass));
	TestFalse(TEXT("Shore permits wetland flower"),Registry->IsFoliageSuppressed(XY,Flower));
	auto WetFlowers = Extra.FilterByPredicate([&](FVector Point){
		return Registry->SampleEnvironmentMask(FVector2D(Point)).Wetness>=Flower->MinimumBankWetness;
	});
	TestTrue(TEXT("Wetland species uses stable subset of base candidates"),
		WetFlowers.Num()>0 && WetFlowers.Num()<Extra.Num() && Locations(1)==WetFlowers);
	TestTrue(TEXT("Shore does not register road contacts"),!Registry->GetModifiersInArea(XY,XY).Contains(Lake.Request.ModifierId));
	Registry->ReplaceShoreMasks({});
	Chunk->RefreshGrass();
	TestTrue(TEXT("Removal restores dry vegetation"),Locations(0)==Base && Locations(1).IsEmpty());
	World->DestroyWorld(false);
	return true;
}
#endif
