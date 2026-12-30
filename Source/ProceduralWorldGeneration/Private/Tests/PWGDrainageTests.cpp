// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Hydrology/PWGDrainage.h"
#include "Hydrology/PWGHydrologyLibrary.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGDrainageTest,"PWG.Generation.Hydrology.Drainage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGDrainageTest::RunTest(const FString& Parameters)
{
	auto* D = NewObject<UPWGHydrologyDrainage>();
	D->RainfallInfluence=1;
	D->RunoffCoefficient=.5f;
	D->Evaporation=.5f;
	D->MinimumCatchmentKm2=.25f;
	FPWGDrainage Routing;
	TestTrue(TEXT("Capture"),Routing.Capture(D));
	TArray<FPWGHydrologySample> P;
	P.SetNum(25);
	for (auto& V : P) { V.AltitudeMeters=10; V.Precipitation=.5f; }
	TArray<FPWGDrainageCell> C;
	FPWGDrainageSummary S;
	TAtomic<bool> Stop{false};
	auto Solve = [&]() { return Routing.Solve(3,1000,P,C,S,Stop) && C.Num()==9; };
	if (!TestTrue(TEXT("Closed flat"),Solve())) return false;
	TestTrue(TEXT("One flat watershed"),S.SinkCount==1 && S.ExitCount==0 && C[0].ContributingCells==9);
	TestEqual(TEXT("Rain and losses"),S.SinkRunoffKm2,1.125);
	P[12].AltitudeMeters=0;
	if (!TestTrue(TEXT("Pit"),Solve())) return false;
	TestTrue(TEXT("Nine cells converge"),C[4].CatchmentKm2==9 && C[4].RunoffKm2==1.125 &&
		S.PotentialChannelCells==1 && C[0].WatershedOutlet==FIntPoint(1,1));
	P[12].AltitudeMeters=10;
	Routing.Diagonals=false;
	P[14].AltitudeMeters=0;
	if (!TestTrue(TEXT("Flat with outlet"),Solve())) return false;
	TestTrue(TEXT("Flat reaches exit"),S.SinkCount==0 && S.ExitCount==1 &&
		C[5].ContributingCells==9 && C[0].WatershedOutlet==FIntPoint(2,1));
	TestEqual(TEXT("Conservation"),S.ExitRunoffKm2,S.GeneratedRunoffKm2);
	Routing.RouteFlats=false;
	TestTrue(TEXT("Flat policy off"),Solve() && S.SinkCount==8);
	P[13].AltitudeMeters=7;
	P[18].AltitudeMeters=6;
	Routing.Diagonals=true;
	TestTrue(TEXT("Diagonal distance penalty"),Solve() && C[4].DownstreamStep==FIntPoint(1,0));
	P[18].AltitudeMeters=5;
	TestTrue(TEXT("D8 diagonal"),Solve() && C[4].DownstreamStep==FIntPoint(1,1));
	Routing.Diagonals=false;
	TestTrue(TEXT("D4 cardinal"),Solve() && C[4].DownstreamStep==FIntPoint(1,0));
	Routing.Yield=0;
	TestTrue(TEXT("Dry watershed"),Solve() && S.GeneratedRunoffKm2==0 && S.PotentialChannelCells==0);
	Stop.Store(true);
	TestFalse(TEXT("Cancelled"),Solve());
	D->RunoffCoefficient=2;
	TestFalse(TEXT("Invalid runoff"),Routing.Capture(D));
	return true;
}
#endif
