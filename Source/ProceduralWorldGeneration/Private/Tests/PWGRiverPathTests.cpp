// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Hydrology/PWGRiverPaths.h"
#include "Hydrology/PWGHydrologyLibrary.h"
#include "Terrain/Modifiers/PWGModifierLibrary.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGRiverPathTest,"PWG.Generation.Hydrology.Paths",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGRiverPathTest::RunTest(const FString& Parameters)
{
	auto* L=NewObject<UPWGHydrologyLibrary>();
	L->Drainage=NewObject<UPWGHydrologyDrainage>();
	auto* R=NewObject<UPWGRiverDefinition>();
	R->WaterId=TEXT("Reach");
	R->ChannelModifierId=TEXT("Bed");
	R->WidthByFlow=NewObject<UCurveFloat>();
	R->WidthByFlow->FloatCurve.AddKey(0,1);
	R->WidthByFlow->FloatCurve.AddKey(1,2);
	R->DepthByFlow=NewObject<UCurveFloat>();
	R->DepthByFlow->FloatCurve.AddKey(0,1);
	R->DepthByFlow->FloatCurve.AddKey(1,20);
	L->Rivers.Add(R);
	auto* M=NewObject<UPWGModifierLibrary>();
	auto* Bed=NewObject<UPWGModifierDefinition>();
	Bed->Profile.Operation=EPWGHeightOperation::Carve;
	Bed->Profile.Depth = 100.f;
	Bed->Profile.Shape=EPWGModifierShape::OpenCorridor;
	Bed->Profile.Corridor.FlatCoreFraction=.5f;
	M->Definitions.Add(R->ChannelModifierId,Bed);
	FPWGRiverNetwork Net;
	Net.Segments.SetNum(2);
	auto& A=Net.Segments[0];
	auto& B=Net.Segments[1];
	A.RiverId=B.RiverId=R->WaterId;
	A.ToCell=B.FromCell={1,0};
	B.ToCell={1,1};
	A.DownstreamIndex=1;
	B.UpstreamCount=1;
	B.NormalizedFlow=1;
	const FPWGHydrologyLayout Layout{3,3200,32};
	FPWGRiverPaths Paths;
	FString Error;
	TAtomic<bool> Stop{false};
	if (!Paths.Capture(*L,M,47,Error)) {AddError(Error);return false;}
	R->WidthMeters=20;
	if (!TestTrue(TEXT("Build"),Paths.Build(Net,Layout,{-1,0},Stop))) return false;
	FPWGRiverSection Head,End,Join,Mid;
	TestTrue(TEXT("Sample"),Paths.Sample(0,0,Head) && Paths.Sample(0,1,End) &&
		Paths.Sample(1,0,Join) && Paths.Sample(0,.5,Mid));
	TestTrue(TEXT("Anchor and snapshot"),Head.CenterCm==FVector2D(-9600,0) && Head.WidthMeters==4);
	TestTrue(TEXT("Bend continuity"),End.CenterCm==Join.CenterCm && End.Tangent.Equals(Join.Tangent,.00001));
	TestTrue(TEXT("Flow curves and carve cap"),End.WidthMeters==8 && End.DepthMeters==8 && Mid.WidthMeters==6);
	TestTrue(TEXT("Orthogonal"),FMath::Abs(Mid.Right|Mid.Tangent)<1.e-6);
	double Weight,Depth;
	FVector2D XY;
	TestTrue(TEXT("Flat core"),Paths.Offset(0,0,1,XY,Depth,Weight) && Depth==1 && Weight==1);
	TestTrue(TEXT("Bank"),Paths.Offset(0,0,-3,XY,Depth,Weight) && Depth==0 && Weight==.5);
	TestTrue(TEXT("Outer bank"),Paths.Offset(0,0,4,XY,Depth,Weight) && Weight==0 && XY.Equals(Head.RightBankCm,.001));
	TestFalse(TEXT("Invalid T"),Paths.Sample(0,-1,Mid));
	TestFalse(TEXT("Invalid index"),Paths.Sample(2,0,Mid));
	Stop.Store(true);
	TestFalse(TEXT("Cancelled"),Paths.Build(Net,Layout,{-1,0},Stop));
	L->Drainage->SectionSpacingMeters=0;
	TestFalse(TEXT("Invalid spacing"),Paths.Capture(*L,M,47,Error));
	return true;
}
#endif
