// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Hydrology/PWGHydrologyGrid.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGConnectedGridTest,"PWG.Generation.Hydrology.Connected",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGConnectedGridTest::RunTest(const FString& Parameters)
{
	FPWGHydrologyLayout G{7,325.25,8}, W=G;
	FIntPoint First,Region;
	TestTrue(TEXT("Overflow"),!W.Expand({0,0},MAX_int32,First) && !W.Expand({MIN_int32,0},1,First));
	TestTrue(TEXT("Negative center"),W.Expand({-1,2},1,First) && First==FIntPoint(-2,1) && W.Cells==21);
	TestTrue(TEXT("Internal seam"),W.Position(First,7,14)==G.Position({-1,3},0,0));
	TestTrue(TEXT("Locate original region"),W.Locate(W.Position(First,7,14),Region) && Region==FIntPoint(-1,3));
	return true;
}
#endif
