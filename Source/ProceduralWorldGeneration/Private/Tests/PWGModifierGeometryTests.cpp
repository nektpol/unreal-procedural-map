// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Components/SplineComponent.h"
#include "Terrain/Modifiers/PWGModifierGeometry.h"
#include "Algo/Reverse.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGGeometryTest,"PWG.Generation.Modifiers.Geometry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGGeometryTest::RunTest(const FString& Parameters)
{
	auto* Lib = NewObject<UPWGModifierLibrary>();
	auto* Def = NewObject<UPWGModifierDefinition>();
	FPWGModifierRequest Input;
	Input.DefinitionId = TEXT("Shape");
	Lib->Definitions.Add(Input.DefinitionId,Def);
	FPWGModifierRecord Record;
	FPWGModifierSample Result;
	FString Error;
	auto& P = Def->Profile;
	auto Prepare = [&] { return Lib->PrepareModifier(Input,Record,Error); };
	auto At = [&](double X, double Y)
	{
		TestTrue(TEXT("Sample"),UPWGModifierGeometry::SampleModifier(Record,FVector2D(X,Y),Result));
		return Result.SignedDistance;
	};
	for (FVector V : {FVector(0,0,0),FVector(400,0,0),FVector(400,100,0),FVector(100,100,0),FVector(100,400,0),FVector(0,400,0)})
		Input.Points.AddDefaulted_GetRef().Position = V;
	TestTrue(TEXT("L shape"),Prepare());
	TestEqual(TEXT("Interior"),At(50,300),-50.,.001);
	TestEqual(TEXT("Concavity"),At(200,200),100.,.001);
	TestEqual(TEXT("Mid blend"),Result.Falloff,.5f,.001f);
	Algo::Reverse(Input.Points);
	TestTrue(TEXT("Opposite winding"),Prepare());
	TestEqual(TEXT("On boundary"),At(100,200),0.,.001);
	TestTrue(TEXT("Edge included"),Result.bInside);
	Input.Points.Swap(0,3);
	TestFalse(TEXT("Reject self crossing"),Prepare());
	Input.Points.SetNum(1);
	Input.Points[0].Position = FVector::ZeroVector;
	P.Shape = EPWGModifierShape::Box;
	P.Length = 600;
	P.Width = 200;
	Input.YawDegrees = 90;
	TestTrue(TEXT("Rotated box"),Prepare());
	TestEqual(TEXT("Long axis"),At(0,250),-50.,.001);
	TestEqual(TEXT("Corner distance"),At(130,340),50.,.001);
	P.Shape = EPWGModifierShape::Circle;
	P.BoundaryOffset = 10;
	P.Strength = .5f;
	Def->EdgeFalloff = NewObject<UCurveFloat>();
	Def->EdgeFalloff->FloatCurve.AddKey(0,1);
	Def->EdgeFalloff->FloatCurve.AddKey(.5f,.2f);
	Def->EdgeFalloff->FloatCurve.AddKey(1,0);
	TestTrue(TEXT("Offset circle"),Prepare());
	TestEqual(TEXT("Offset"),At(210,0),100.,.001);
	TestEqual(TEXT("Curve and strength"),Result.Influence,.1f,.001f);
	Def->CrossSection = Def->EdgeFalloff;
	Def->EdgeFalloff = nullptr;
	P.Shape = EPWGModifierShape::OpenCorridor;
	P.BoundaryOffset = 0;
	P.BlendDistance = 0;
	P.Depth = 100;
	Input.Points.AddDefaulted_GetRef().Position = FVector(1000,0,200);
	Input.Points[1].WidthScale = 2;
	Input.Points[1].DepthScale = 2;
	TestTrue(TEXT("Variable path"),Prepare());
	TestEqual(TEXT("Swept edge"),At(500,75),75.*FMath::Sqrt(.99)-150.,.001);
	TestEqual(TEXT("Path Z"),Result.PathPosition.Z,100.,.001);
	TestEqual(TEXT("Station"),Result.DistanceAlongPath,500.,.001);
	TestEqual(TEXT("Section depth"),Result.SectionDepth,30.,.001);
	TestEqual(TEXT("Round end"),At(1220,0),20.,.001);
	TestEqual(TEXT("Hard edge"),Result.Falloff,0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGSplineTest,"PWG.Generation.Modifiers.Splines",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGSplineTest::RunTest(const FString& Parameters)
{
	auto* Lib = NewObject<UPWGModifierLibrary>();
	auto* Def = NewObject<UPWGModifierDefinition>();
	auto* Spline = NewObject<USplineComponent>();
	FPWGModifierRequest Input;
	Input.DefinitionId = TEXT("Path");
	Lib->Definitions.Add(Input.DefinitionId,Def);
	FPWGModifierRecord Record;
	FString Error;
	const auto Local = ESplineCoordinateSpace::Local;
	auto Build = [&] { return Lib->PrepareSplineModifier(Spline,Input,Record,Error); };
	Spline->SetSplinePoints({FVector::ZeroVector,FVector(600,0,0)},Local);
	TestFalse(TEXT("Open building rejected"),Build());
	Def->Profile.Shape = EPWGModifierShape::OpenCorridor;
	const FVector Tangent(600,900,0);
	for (int32 I=0; I<2; ++I) Spline->SetTangentsAtSplinePoint(I,Tangent,Tangent,Local);
	Spline->SetScaleAtSplinePoint(1,FVector(1,2,3));
	Lib->Settings.bUseSplinePointScale = true;
	Lib->Settings.MaxSegmentLength = 1000;
	Lib->Settings.SplineTolerance = 1;
	if (!TestTrue(TEXT("S-curve"),Build())) return false;
	const auto& Points = Record.Request.Points;
	TestTrue(TEXT("Both bends retained"),Points.Num()>4 && Points[1].Position.Y>0 && Points.Last(1).Position.Y<0);
	TestEqual(TEXT("End width multiplier"),Points.Last().WidthScale,2.f);
	TestEqual(TEXT("End depth multiplier"),Points.Last().DepthScale,3.f);
	Lib->Settings.MaxPoints = 3;
	TestFalse(TEXT("Never truncate"),Build());
	TestTrue(TEXT("Failed sampling clears output"),Record.Request.Points.IsEmpty());
	Lib->Settings.MaxPoints = 1000;
	Lib->Settings.MaxSegmentLength = 80;
	Spline->SetSplinePoints({FVector::ZeroVector,FVector(300,0,0),FVector(300,200,0),FVector(0,200,0)},Local);
	for (int32 I=0; I<4; ++I) Spline->SetSplinePointType(I,ESplinePointType::Linear);
	Spline->SetClosedLoop(true);
	Spline->SetWorldTransform(FTransform(FRotator(0,90,0),FVector(10000,20000,0)));
	Def->Profile.Shape = EPWGModifierShape::ClosedPolygon;
	if (!TestTrue(TEXT("Transformed footprint"),Build())) return false;
	TestEqual(TEXT("Four subdivided sides without duplicate closure"),Points.Num(),16);
	FPWGModifierSample Result;
	TestTrue(TEXT("Transformed interior"),UPWGModifierGeometry::SampleModifier(Record,FVector2D(9900,20150),Result) && Result.bInside);
	return true;
}
#endif
