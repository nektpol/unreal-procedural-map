// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Terrain/Modifiers/PWGModifierLibrary.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGModifierTest, "PWG.Generation.Modifiers.Records",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGModifierTest::RunTest(const FString& Parameters)
{
	auto* Library = NewObject<UPWGModifierLibrary>();
	auto* Def = NewObject<UPWGModifierDefinition>();
	FPWGModifierRequest Input;
	FPWGModifierRecord Out;
	FString Error;
	Input.DefinitionId = TEXT("Test");
	Input.OwnerId = FGuid::NewGuid();
	auto Prepare = [&] { return Library->PrepareModifier(Input, Out, Error); };
	TestFalse(TEXT("Unknown key"), Prepare());
	Library->Definitions.Add(Input.DefinitionId, Def);
	for (FVector V : {FVector(0,0,0), FVector(300,0,0), FVector(100,100,0), FVector(0,300,0)})
		Input.Points.AddDefaulted_GetRef().Position = V;
	Def->Profile.Operation = EPWGHeightOperation::Flatten;
	Def->Profile.bSuppressFoliage = true;
	Def->Revision = 3;
	Def->EdgeFalloff = NewObject<UCurveFloat>();
	Def->EdgeFalloff->FloatCurve.AddKey(0,1);
	TestFalse(TEXT("Incomplete curve"), Prepare());
	Def->EdgeFalloff->FloatCurve.AddKey(1,0);
	TestTrue(TEXT("Concave foundation"), Prepare());
	Input.ModifierId = Out.Request.ModifierId;
	TestTrue(TEXT("Identity"), Input.ModifierId.IsValid() && Out.Request.OwnerId == Input.OwnerId);
	Def->EdgeFalloff->FloatCurve.Reset();
	Def->Profile.bSuppressFoliage = false;
	Input.Points[0].Position.X = 42.;
	TestTrue(TEXT("Snapshot isolated"), Out.Request.Points[0].Position.X == 0. && Out.Profile.bSuppressFoliage &&
		Out.DefinitionRevision == 3 && Out.EdgeFalloff.GetNumKeys() == 2);
	Def->EdgeFalloff = nullptr;
	Input.Points.Last() = Input.Points[0];
	TestFalse(TEXT("Repeated closure"), Prepare());
	TestTrue(TEXT("Failure clears previous record"), !Out.Request.ModifierId.IsValid() && !Error.IsEmpty());
	Input.Points.SetNum(2);
	Def->Profile.Operation = EPWGHeightOperation::Grade;
	TestFalse(TEXT("Grade requires corridor"), Prepare());
	Def->Profile.Shape = EPWGModifierShape::OpenCorridor;
	Def->Profile.Target = EPWGHeightTarget::PathElevation;
	Input.Points[1].WidthScale = 2.f;
	TestTrue(TEXT("Variable width road"), Prepare());
	TestTrue(TEXT("Stable ID"), Out.Request.ModifierId == Input.ModifierId && Error.IsEmpty());
	Def->Profile.Operation = EPWGHeightOperation::Carve;
	TestFalse(TEXT("Carving needs depth"), Prepare());
	Def->Profile.Depth = 75.f;
	TestTrue(TEXT("River"), Prepare());
	Input.Points[1].WidthScale = 0;
	TestFalse(TEXT("Zero local width"), Prepare());
	Input.Points.SetNum(1);
	Def->Profile.Target = EPWGHeightTarget::Explicit;
	Def->Profile.Shape = EPWGModifierShape::Circle;
	TestTrue(TEXT("Circle"), Prepare());
	Def->Profile.Shape = EPWGModifierShape::Box;
	TestTrue(TEXT("Box"), Prepare());
	Def->Profile.Wetness = 1.5f;
	TestFalse(TEXT("Invalid environment response"), Prepare());
	Def->Profile.Wetness = 0.f;
	Def->Profile.Limits.MaxSlopeDegrees = 91.f;
	TestFalse(TEXT("Invalid slope"), Prepare());
	Def->Profile.Limits.MaxSlopeDegrees = 8.f;
	Input.ExplicitHeight = std::numeric_limits<double>::quiet_NaN();
	TestFalse(TEXT("Non-finite height"), Prepare());
	Input.ExplicitHeight = 0;
	Library->Settings.MaxSegmentLength = 0;
	TestFalse(TEXT("Invalid sampling settings"), Prepare());
	return true;
}
#endif
