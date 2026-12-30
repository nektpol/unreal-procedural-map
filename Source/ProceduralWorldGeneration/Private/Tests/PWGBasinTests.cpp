// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Hydrology/PWGBasins.h"
#include "Hydrology/PWGHydrologyLibrary.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGBasinTest,"PWG.Generation.Hydrology.Basins",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGBasinTest::RunTest(const FString& Parameters)
{
	auto* Library=NewObject<UPWGHydrologyLibrary>();
	auto* D=NewObject<UPWGHydrologyDrainage>();
	Library->Drainage=D;
	D->bAllowDiagonalFlow=false;
	D->MinimumLakeAreaM2=200;
	auto* L=NewObject<UPWGLakeDefinition>();
	L->WaterId=TEXT("High");
	L->MinimumElevationMeters=5;
	L->MaximumDepthMeters=3;
	Library->Lakes.Add(L);
	auto* Low=NewObject<UPWGLakeDefinition>();
	Low->WaterId=TEXT("Low");
	Library->Lakes.Add(Low);
	FPWGBasinSolver Solver;
	FPWGDrainage Routing;
	TArray<FPWGHydrologySample> P;
	P.SetNum(25);
	for (auto& V : P) { V.AltitudeMeters=9; V.Precipitation=.5f; }
	P[11].AltitudeMeters=3;
	P[12].AltitudeMeters=2;
	P[13].AltitudeMeters=5;
	P[14].AltitudeMeters=1;
	TAtomic<bool> Stop{false};
	FPWGBasinResult R;
	auto Solve=[&](){return Routing.Capture(D) && Solver.Capture(*Library) && Solver.Solve(Routing,3,10,P,R,Stop);};
	if (!TestTrue(TEXT("Single lake"),Solve() && R.Basins.Num()==1 && R.Lakes==1)) return false;
	const auto B=R.Basins[0];
	TestTrue(TEXT("Lowest saddle"),B.SpillFrom==FIntPoint(1,1) && B.SpillTo==FIntPoint(2,1) &&
		B.SpillElevationMeters==5 && B.LakeId==L->WaterId && !B.bClosed);
	TestTrue(TEXT("Storage"),B.MaxDepthMeters==3 && B.AreaM2==200 && B.CapacityM3==500 && B.bTouchesBoundary);
	TestTrue(TEXT("Overflow"),R.Cells[4].Flow.WatershedOutlet==FIntPoint(2,1) &&
		R.Cells[5].Flow.Path==EPWGFlowPath::RegionExit && FMath::IsNearlyEqual(R.Summary.ExitRunoffKm2,R.Summary.GeneratedRunoffKm2));
	L->bAllowOutlets=false;
	TestTrue(TEXT("Closed"),Solve() && R.Cells[4].Flow.Path==EPWGFlowPath::Sink && R.Basins[0].bClosed);
	D->bAllowClosedBasins=false;
	TestTrue(TEXT("Require overflow"),Solve() && R.Cells[4].Flow.Path==EPWGFlowPath::Internal);
	D->MinimumLakeAreaM2=201;
	TestTrue(TEXT("Area filter retains depression"),Solve() && R.Lakes==0 && R.Basins.Num()==1);
	D->MinimumLakeAreaM2=200;
	D->MinimumLakeDepthMeters=4;
	TestTrue(TEXT("Shallow"),Solve() && R.Lakes==0);
	D->MinimumLakeDepthMeters=0;
	L->MaximumDepthMeters=2;
	TestTrue(TEXT("Profile depth"),Solve() && R.Lakes==0);
	P[12].AltitudeMeters=-2;
	TestTrue(TEXT("Below sea behind a rim"),Solve() && !R.Cells[4].bSeaConnected && R.Cells[4].DepthMeters==7);
	P[13].AltitudeMeters=P[14].AltitudeMeters=-1;
	TestTrue(TEXT("Sea access"),Solve() && R.Cells[4].bSeaConnected && R.Cells[4].DepthMeters==2 && R.Basins.IsEmpty());
	Stop.Store(true);
	TestFalse(TEXT("Cancelled"),Solve());
	D->MinimumLakeDepthMeters=-1;
	TestFalse(TEXT("Reject invalid threshold"),Solver.Capture(*Library));
	D->bComputeBasins=false;
	TestTrue(TEXT("Disabled"),Solve() && R.Cells.IsEmpty() && Solver.ExtraBytes(3)==0);
	return true;
}
#endif
