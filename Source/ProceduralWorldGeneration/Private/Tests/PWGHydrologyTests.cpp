// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Hydrology/PWGHydrologyLibrary.h"
#include "Terrain/Modifiers/PWGModifierLibrary.h"
#include "Terrain/Actors/PWGTerrainManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGHydrologyTest,"PWG.Generation.Hydrology.Library",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGHydrologyTest::RunTest(const FString& Parameters)
{
	TestFalse(TEXT("Existing worlds opt in"),GetDefault<APWGTerrainManager>()->bEnableHydrology);
	auto* H = NewObject<UPWGHydrologyLibrary>();
	TArray<FString> Errors;
	TestFalse(TEXT("Missing assets"),H->ValidateHydrology(nullptr,Errors));
	H->Generation = NewObject<UPWGHydrologyGeneration>();
	H->Drainage = NewObject<UPWGHydrologyDrainage>();
	auto* A = NewObject<UPWGWaterAppearance>();
	auto* E = NewObject<UPWGWaterEnvironment>();
	auto Set = [&](UPWGWaterDefinition* D, FName Id)
	{
		D->WaterId = Id;
		D->WaterType = TEXT("Water");
		D->Appearance = A;
		D->Environment = E;
	};
	H->Ocean = NewObject<UPWGWaterDefinition>();
	Set(H->Ocean,TEXT("Sea"));
	auto* M = NewObject<UPWGModifierLibrary>();
	auto* Channel = NewObject<UPWGModifierDefinition>();
	Channel->Profile.Shape = EPWGModifierShape::OpenCorridor;
	Channel->Profile.Operation = EPWGHeightOperation::Carve;
	Channel->Profile.Depth = 100.f;
	M->Definitions.Add(TEXT("TestChannel"),Channel);
	for (int32 I=1; I>=0; --I)
	{
		auto* R = NewObject<UPWGRiverDefinition>();
		Set(R,I ? TEXT("Main") : TEXT("Stream"));
		R->MinimumFlow = I * .5f;
		R->ChannelModifierId = TEXT("TestChannel");
		H->Rivers.Add(R);
		auto* L = NewObject<UPWGLakeDefinition>();
		Set(L,I ? TEXT("High") : TEXT("Low"));
		L->MinimumElevationMeters = I * 100.f;
		H->Lakes.Add(L);
	}
	TestTrue(TEXT("Valid custom keys"),H->ValidateHydrology(M,Errors) && Errors.IsEmpty());
	TestTrue(TEXT("Inclusive threshold"),H->SelectRiver(.5f) == H->FindWaterDefinition(TEXT("Main")));
	TestTrue(TEXT("Low flow"),H->SelectRiver(.49f) == H->Rivers[1].Get());
	TestTrue(TEXT("Depression"),H->SelectLake(-10.f) == H->Lakes[1].Get());
	TestTrue(TEXT("Upland"),H->SelectLake(100.f) == H->Lakes[0].Get());
	Swap(H->Rivers[0],H->Rivers[1]);
	TestTrue(TEXT("Independent of list order"),H->SelectRiver(.5f) == H->FindWaterDefinition(TEXT("Main")));
	H->Generation->CellsPerRegion = 0;
	H->Rivers[1]->MinimumFlow = 0.f;
	H->Lakes[0]->WaterId = TEXT("Main");
	H->Rivers[0]->DepthMeters = 100.f;
	Channel->Profile.Operation = EPWGHeightOperation::Grade;
	TestFalse(TEXT("Reject invalid profile"),H->ValidateHydrology(M,Errors));
	TestTrue(TEXT("Report all issues"),Errors.Num() >= 6);
	return true;
}
#endif
