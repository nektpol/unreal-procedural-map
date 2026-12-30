// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Hydrology/PWGRiverNetwork.h"
#include "Hydrology/PWGHydrologyLibrary.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGRiverNetworkTest,"PWG.Generation.Hydrology.RiverNetwork",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGRiverNetworkTest::RunTest(const FString& Parameters)
{
	auto* L=NewObject<UPWGHydrologyLibrary>();
	auto* D=NewObject<UPWGHydrologyDrainage>();
	L->Drainage=D;
	auto* Low=NewObject<UPWGRiverDefinition>();
	auto* High=NewObject<UPWGRiverDefinition>();
	Low->WaterId=TEXT("Stream");
	High->WaterId=TEXT("Main");
	High->MinimumFlow=.5f;
	L->Rivers.Add(High);
	L->Rivers.Add(Low);
	D->MinimumRiverLengthMeters=24;
	D->FullFlowRunoffKm2=4;
	FPWGBasinResult B;
	B.Cells.SetNum(9);
	auto Edge=[&](int32 I,FIntPoint Step,int32 Count)
	{
		auto& F=B.Cells[I].Flow;
		F.bPotentialChannel=true;
		F.DownstreamStep=Step;
		F.ContributingCells=Count;
		F.RunoffKm2=Count;
		F.Path=EPWGFlowPath::Internal;
	};
	Edge(0,{1,1},1);
	Edge(6,{1,-1},1);
	Edge(4,{1,0},3);
	B.Cells[5].bSeaConnected=true;
	FPWGRiverSolver Solver;
	FPWGRiverNetwork R;
	TAtomic<bool> Stop{false};
	auto Solve=[&](){return Solver.Capture(*L) && Solver.Solve(3,10,B,R,Stop);};
	if (!TestTrue(TEXT("Two tributaries"),Solve() && R.Segments.Num()==3)) return false;
	TestTrue(TEXT("Shared tail"),R.Summary.SourceCount==2 && R.Summary.ConfluenceCount==1 &&
		R.Summary.SeaMouthCount==1 && R.Segments[0].DownstreamIndex==1 && R.Segments[2].DownstreamIndex==1 &&
		R.Segments[1].UpstreamCount==2 && FMath::IsNearlyEqual(R.Summary.TotalLengthMeters,10.+20.*FMath::Sqrt(2.)));
	TestTrue(TEXT("Profiles"),R.Segments[0].RiverId==Low->WaterId && R.Segments[1].RiverId==High->WaterId);
	L->Rivers.Swap(0,1);
	TestTrue(TEXT("Reordered"),Solve() && R.Segments[1].RiverId==High->WaterId);
	D->MinimumRiverLengthMeters=25;
	TestTrue(TEXT("Short paths removed"),Solve() && R.Available && R.Segments.IsEmpty());
	D->MinimumRiverLengthMeters=0;
	auto& Lake=B.Basins.AddDefaulted_GetRef();
	Lake.LakeId=TEXT("Lake");
	Lake.SpillFrom={1,1};
	B.Cells[4].BasinIndex=0;
	TestTrue(TEXT("Lake splits paths"),Solve() && R.Summary.LakeMouthCount==2 && R.Summary.LakeOutletCount==1 &&
		R.Segments[0].MouthBasinIndex==0 && R.Segments[1].UpstreamCount==0);
	Lake.bClosed=true;
	B.Cells[4].Flow.Path=EPWGFlowPath::Sink;
	TestTrue(TEXT("Closed lake"),Solve() && R.Summary.LakeMouthCount==2 && R.Summary.LakeOutletCount==0);
	B.Cells[0].Flow.Path=EPWGFlowPath::RegionExit;
	B.Cells[0].Flow.DownstreamStep={-1,0};
	TestTrue(TEXT("Boundary"),Solve() && R.Summary.RegionExitCount==1 && R.Segments[0].ToCell==FIntPoint(-1,0));
	Stop.Store(true);
	TestFalse(TEXT("Cancelled"),Solve());
	D->FullFlowRunoffKm2=0;
	TestFalse(TEXT("Invalid normalization"),Solver.Capture(*L));
	D->bComputeRiverNetwork=false;
	TestTrue(TEXT("Disabled"),Solve() && !R.Available && Solver.ExtraBytes(3)==0);
	return true;
}
#endif
