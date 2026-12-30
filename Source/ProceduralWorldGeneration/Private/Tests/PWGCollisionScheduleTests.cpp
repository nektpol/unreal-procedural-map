// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Generation/PWGCollisionSchedule.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGCollisionScheduleTest, "PWG.Generation.Collision.Scheduling",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGCollisionScheduleTest::RunTest(const FString& Parameters)
{
	using P = ETerrainStreamingPriority;
	using R = FPWGCollisionRank;
	const R Near{{P::Normal, 1.}, 9, {1,0}};
	const R Far{{P::Normal, 100.}, 8, {0,0}};
	const R Critical{{P::Critical, 500.}, 10, {2,0}};
	TestTrue(TEXT("Source wins over distance"), Critical.Before(Near,10,8));
	TestTrue(TEXT("Near wins within source tier"), Near.Before(Far,10,8));
	TestTrue(TEXT("Wait promotion"), Far.Before(Critical,16,8));
	TestTrue(TEXT("Oldest promoted first"), Far.Before(Near,20,8));
	TestTrue(TEXT("Promotion off"), Critical.Before(Far,20,0));
	R Tie = Near;
	Tie.Coord.X = -1;
	TestTrue(TEXT("Deterministic tie"), Tie.Before(Near,10,8) && !Near.Before(Tie,10,8));
	TestTrue(TEXT("Progress after soft overrun"), R::CanRun(0,1,50.,1.f));
	TestFalse(TEXT("Count enforced"), R::CanRun(1,1,0.,0.f));
	TestFalse(TEXT("Time enforced"), R::CanRun(1,4,2.,2.f));
	TestTrue(TEXT("Unlimited time"), R::CanRun(1,2,200.,0.f));
	return true;
}
#endif
