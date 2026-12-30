// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Surface/PWGEnvironmentLayers.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGLayersTest, "PWG.Generation.Surfaces.EnvironmentLayers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGLayersTest::RunTest(const FString& Parameters)
{
	auto* E = NewObject<UPWGEnvironmentLayers>();
	E->SnowlineMetres = 20;
	E->SnowFadeMetres = 10;
	E->MeltTemperature = .7f;
	E->MeltRange = .2f;
	const FPWGSnowProfile Snow(*E);
	TestEqual(TEXT("Below line"), Snow.Potential(19,.2f,1),0.f);
	TestEqual(TEXT("Snow transition"), Snow.Potential(25,.2f,1),.5f);
	TestEqual(TEXT("Warm terrain"), Snow.Potential(50,.8f,1),0.f);
	TestEqual(TEXT("Retention"), Snow.Potential(50,.2f,.25f),.25f);
	E->SnowAmount = 0;
	TestEqual(TEXT("Snow off"), FPWGSnowProfile(*E).Potential(50,.2f,1),0.f);
	auto* World = UWorld::CreateWorld(EWorldType::Game,false);
	auto* M = World->SpawnActor<APWGTerrainManager>();
	auto* Mask = UTexture2D::CreateTransient(8,8);
	const FVector2D O(-1200,3300), S(6400,6400);
	Mask->SRGB = true;
	TestFalse(TEXT("Reject sRGB mask"), M->SetWetnessField(Mask,O,S));
	Mask->SRGB = false;
	TestTrue(TEXT("Accept linear field"), M->SetWetnessField(Mask,O,S));
	TestFalse(TEXT("Reject zero extent"), M->SetWetnessField(Mask,O,FVector2D::ZeroVector));
	TestTrue(TEXT("Keep valid bounds"), M->WetnessExtent == S && M->WetnessOrigin == O);
	TestTrue(TEXT("Clear field"), M->SetWetnessField(nullptr,O,S) && !M->WetnessMask);
	auto* Field = NewObject<UTextureRenderTarget2D>();
	Field->SRGB = true;
	Field->RenderTargetFormat = RTF_RGBA16f;
	TestTrue(TEXT("Linear target uses format"), M->SetWetnessField(Field,O,S));
	Field->RenderTargetFormat = RTF_RGBA8_SRGB;
	TestFalse(TEXT("Reject encoded target"), M->SetWetnessField(Field,O,S));
	World->DestroyWorld(false);
	return !HasAnyErrors();
}
#endif
