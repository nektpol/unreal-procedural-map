// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Debug/PWGModifierDebugView.h"
#include "Terrain/Modifiers/PWGModifierGeometry.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGModifierDebugTest,"PWG.Generation.Modifiers.Visualization",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGModifierDebugTest::RunTest(const FString& Parameters)
{
	FPWGModifierRecord R;
	R.Request.ModifierId=FGuid::NewGuid();
	auto& P=R.Profile;
	P.Shape=EPWGModifierShape::OpenCorridor;
	P.Operation=EPWGHeightOperation::Carve;
	P.Width=400;
	P.Corridor.bOverrideHeightBlend=true;
	P.Corridor.HeightBlendDistance=300;
	P.BlendDistance=100;
	P.Wetness=1;
	P.WetnessReach=600;
	P.SurfaceId=TEXT("Example");
	P.bSuppressFoliage=true;
	P.Clearance=50;
	R.Request.Points.AddDefaulted_GetRef().Position=FVector(-600,0,500);
	R.Request.Points.AddDefaulted_GetRef().Position=FVector(600,0,450);
	R.Request.Points.Last().WidthScale=1.5;
	FPWGModifierDebugSettings S;
	TMap<FColor,double> Levels;
	Levels.Add(S.FootprintColor,0);
	Levels.Add(S.HeightColor,300);
	Levels.Add(S.FoliageColor,50);
	Levels.Add(S.SurfaceColor,100);
	Levels.Add(S.WetnessColor,600);
	TSet<FColor> Seen;
	bool bLimited=false;
	int32 Budget=S.WorkBudget;
	double Error=0;
	auto Draw=[&](FBox2D View)
	{
		Seen.Reset();
		FPWGModifierDebugView::Contours(R,View,S,S.FootprintColor,Budget,bLimited,
			[&](FVector2D A,FVector2D B,FColor C)
			{
				Seen.Add(C);
				FPWGModifierSample Sample;
				if (UPWGModifierGeometry::SampleModifier(R,A,Sample))
					Error=FMath::Max(Error,FMath::Abs(Sample.SignedDistance-Levels.FindChecked(C)));
			});
	};
	const FBox2D View({-2000,-2000},{2000,2000});
	Draw(View);
	TestTrue(TEXT("Variable width and five independent limits"),Seen.Num()==5 && !bLimited && Error<2.);
	S.bWetness=false;
	Draw(View);
	TestTrue(TEXT("Wetness hidden"),Seen.Num()==4 && !Seen.Contains(S.WetnessColor));
	Draw(FBox2D({4000,4000},{6000,6000}));
	TestTrue(TEXT("Outside view"),Seen.IsEmpty());
	S.bHeightBlend=S.bSurface=S.bFoliage=false;
	for (auto Shape : {EPWGModifierShape::Circle,EPWGModifierShape::Box,EPWGModifierShape::ClosedPolygon})
	{
		P.Shape=Shape;
		R.Request.YawDegrees=31;
		R.Request.Points.Reset();
		R.Request.Points.AddDefaulted_GetRef().Position=FVector::ZeroVector;
		if (Shape==EPWGModifierShape::ClosedPolygon)
			for (FVector V : {FVector(600,0,0),FVector(600,600,0),FVector(300,300,0),FVector(0,600,0)})
				R.Request.Points.AddDefaulted_GetRef().Position=V;
		Draw(View);
		TestTrue(TEXT("Footprint contour"),Seen.Num()==1 && Seen.Contains(S.FootprintColor));
	}
	Budget=1;
	Draw(View);
	TestTrue(TEXT("Honour work limit"),bLimited && Seen.IsEmpty() && Budget>=0);
	return true;
}
#endif
