// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Misc/DataValidation.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Surface/PWGSurfaceLibrary.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGSurfaceLibraryTest, "PWG.Generation.Surfaces.Library",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGSurfaceLibraryTest::RunTest(const FString& Parameters)
{
	auto* World = UWorld::CreateWorld(EWorldType::Game, false);
	auto* Manager = World->SpawnActor<APWGTerrainManager>();
	auto* A = NewObject<UPWGSurfaceLibrary>();
	auto* B = NewObject<UPWGSurfaceLibrary>();
	auto* Turf = NewObject<UPWGSurfaceDefinition>();
	auto* Sand = NewObject<UPWGSurfaceDefinition>();
	const FName Desert(TEXT("Desert"));
	TestNull(TEXT("Legacy manager"), Manager->ResolveBiomeSurface(Desert));
	Manager->SurfaceLibrary = A;
	TestNull(TEXT("Missing mapping without fallback"), Manager->ResolveBiomeSurface(Desert));
	A->Fallback = Turf;
	TestTrue(TEXT("Fallback for active biome"), Manager->ResolveBiomeSurface(Desert) == Turf);
	A->Surfaces.Add(Desert, Sand);
	TestTrue(TEXT("Default key"), Manager->ResolveBiomeSurface(Desert) == Sand);
	TestNull(TEXT("Unknown biome"), Manager->ResolveBiomeSurface(TEXT("Missing")));
	Manager->BiomePalette = NewObject<UPWGBiomePalette>();
	auto& Rules = Manager->BiomePalette->Biomes;
	Rules.Reset();
	auto& Rule = Rules.AddDefaulted_GetRef();
	Rule.Id = TEXT("Dunes");
	Rule.SurfaceId = Desert;
	TestTrue(TEXT("Custom alias"), Manager->ResolveBiomeSurface(TEXT("Dunes")) == Sand);
	B->Surfaces.Add(Desert, Turf);
	Manager->SurfaceLibrary = B;
	TestTrue(TEXT("Swapping styles"), Manager->ResolveBiomeSurface(TEXT("Dunes")) == Turf);
	Rule.Weight = 0;
	TestNull(TEXT("Inactive rule"), Manager->ResolveBiomeSurface(TEXT("Dunes")));
	TestTrue(TEXT("Empty active palette uses defaults"), Manager->ResolveBiomeSurface(Desert) == Turf);
	FDataValidationContext Invalid;
	TestTrue(TEXT("Missing primary"), Turf->IsDataValid(Invalid) == EDataValidationResult::Invalid);
	Turf->Primary.BaseColor = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture")));
	FDataValidationContext Valid;
	TestTrue(TEXT("Optional maps"), Turf->IsDataValid(Valid) == EDataValidationResult::Valid);
	Turf->RockStartDegrees = Turf->RockFullDegrees;
	TestTrue(TEXT("Invalid slope"), Turf->IsDataValid(Invalid) == EDataValidationResult::Invalid);
	A->Surfaces.Add(Desert, nullptr);
	TestTrue(TEXT("Broken entry"), A->IsDataValid(Invalid) == EDataValidationResult::Invalid);
	TestTrue(TEXT("Safe lookup"), A->ResolveSurface(Desert) == Turf);
	World->DestroyWorld(false);
	return !HasAnyErrors();
}
#endif
