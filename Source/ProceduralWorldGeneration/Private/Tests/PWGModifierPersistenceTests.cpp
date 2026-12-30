// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGPersistenceTest,"PWG.Generation.Modifiers.Persistence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGPersistenceTest::RunTest(const FString& Parameters)
{
	auto* World = UWorld::CreateWorld(EWorldType::Game,false);
	auto* Manager = World->SpawnActor<APWGTerrainManager>();
	auto* Registry = Manager->ModifierRegistry.Get();
	auto* Lib = NewObject<UPWGModifierLibrary>();
	Manager->ModifierLibrary = Lib;
	auto* Road = NewObject<UPWGModifierDefinition>();
	Road->Profile.Shape = EPWGModifierShape::OpenCorridor;
	Road->Profile.Operation = EPWGHeightOperation::Grade;
	Road->Profile.Target = EPWGHeightTarget::PathElevation;
	Road->Profile.bRemoveWithOwner = false;
	Road->Profile.bSuppressFoliage = true;
	Road->Profile.Limits.bAllowUnderwater = true;
	auto* Pad = NewObject<UPWGModifierDefinition>();
	Pad->Profile.Shape = EPWGModifierShape::Box;
	Pad->Profile.Operation = EPWGHeightOperation::Flatten;
	Pad->Profile.Target = EPWGHeightTarget::Average;
	Pad->Profile.Limits.bAllowUnderwater = true;
	Pad->Profile.Layer = EPWGModifierLayer::Foundation;
	auto* Water = NewObject<UPWGModifierDefinition>();
	Water->Profile.Shape = EPWGModifierShape::Circle;
	Water->Profile.bPersistent = false;
	Lib->Definitions.Add(TEXT("Path"),Road);
	Lib->Definitions.Add(TEXT("Pad"),Pad);
	Lib->Definitions.Add(TEXT("Water"),Water);
	FPWGModifierRequest R;
	R.OwnerId = FGuid::NewGuid();
	R.ModifierId = FGuid(2,0,0,0);
	R.DefinitionId = TEXT("Path");
	R.Points.AddDefaulted_GetRef().Position = FVector(-900,0,3000);
	auto& Last = R.Points.AddDefaulted_GetRef();
	Last.Position = FVector(900,0,2800);
	Last.WidthScale = 1.5f;
	Last.DepthScale = .25f;
	FPWGModifierDecision Decision;
	TestTrue(TEXT("Road registered"),Registry->RegisterModifier(R,Decision));
	const auto RoadId = R.ModifierId;
	R.ModifierId = FGuid(1,0,0,0);
	R.DefinitionId = TEXT("Pad");
	R.Points.SetNum(1);
	R.Points[0].Position = FVector::ZeroVector;
	R.YawDegrees = 30;
	TestTrue(TEXT("Approved pad over road"),Registry->RegisterModifier(R,Decision,true));
	const double Plane = Decision.Foundation.TargetHeight;
	const auto PadId = R.ModifierId;
	R.ModifierId = FGuid::NewGuid();
	R.DefinitionId = TEXT("Water");
	TestTrue(TEXT("Transient retained"),Registry->RegisterModifier(R,Decision,true));
	auto* Save = NewObject<UPWGModifierSaveGame>();
	Save->State = Registry->CaptureModifierState();
	TArray<uint8> Bytes;
	TestTrue(TEXT("Serialize"),UGameplayStatics::SaveGameToMemory(Save,Bytes));
	auto* Loaded = Cast<UPWGModifierSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!Loaded || Loaded->State.Modifiers.Num()!=2)
	{
		AddError(TEXT("Expected two persisted entries after Unreal serialization."));
		World->DestroyWorld(false);
		return false;
	}
	const auto& State = Loaded->State;
	const auto& Path = State.Modifiers[1].Request;
	TestTrue(TEXT("Stable ID order and owner"),Path.ModifierId==RoadId && Path.OwnerId==R.OwnerId);
	TestTrue(TEXT("Point channels"),Path.Points.Num()==2 && Path.Points[1].WidthScale==1.5f && Path.Points[1].DepthScale==.25f);
	TestEqual(TEXT("Yaw"),State.Modifiers[0].Request.YawDegrees,30.f);
	const int64 Before = Registry->GetModifierRevision();
	TestEqual(TEXT("Clear saved only"),Registry->ClearModifiers(),2);
	TestEqual(TEXT("One batch"),Registry->GetModifierRevision(),Before+1);
	TestFalse(TEXT("Transient review required"),Registry->RestoreModifierState(State).bSuccess);
	TestEqual(TEXT("Untouched on review"),Registry->GetModifierRevision(),Before+1);
	TestTrue(TEXT("Restore approved"),Registry->RestoreModifierState(State,true,true).bSuccess);
	FPWGModifierRecord Record;
	TestTrue(TEXT("Exact committed plane"),Registry->GetModifier(PadId,Record) && Record.FoundationHeight==Plane);
	TestEqual(TEXT("Reindexed"),Registry->GetModifiersAtPoint({0,0}).Num(),3);
	const int64 Stable = Registry->GetModifierRevision();
	auto Reject = [&](FPWGModifierState Bad)
	{
		const auto Result = Registry->RestoreModifierState(Bad,true,true);
		TestTrue(TEXT("Atomic failure"),!Result.bSuccess && !Result.Error.IsEmpty() &&
			Registry->GetModifierRevision()==Stable && Registry->GetModifiersAtPoint({0,0}).Num()==3);
	};
	Reject({});
	auto Bad = State;
	++Bad.WorldSeed;
	Reject(Bad);
	Bad = State;
	++Bad.WorldRevision;
	Reject(Bad);
	Bad = State;
	Bad.Modifiers.Add(State.Modifiers[0]);
	Reject(Bad);
	Bad = State;
	Bad.Modifiers[1].Request.Points.Reset();
	Reject(Bad);
	Bad = State;
	Bad.Modifiers[1].Request.DefinitionId = TEXT("Missing");
	Reject(Bad);
	Bad = State;
	Bad.Modifiers[1].Request.ModifierId = R.ModifierId;
	Reject(Bad);
	++Road->Revision;
	Reject(State);
	--Road->Revision;
	Water->Profile.Overlap = EPWGModifierOverlap::Reject;
	// The retained entry still carries its accepted snapshot. Change a re-resolved definition instead.
	Road->Profile.Overlap = EPWGModifierOverlap::Reject;
	Reject(State);
	Road->Profile.Overlap = EPWGModifierOverlap::RequireReview;
	TestTrue(TEXT("Replace all including transient"),Registry->RestoreModifierState(State,false).bSuccess);
	TestEqual(TEXT("Owner opt out"),Registry->RemoveModifiersForOwner(R.OwnerId),1);
	TestTrue(TEXT("Retained after demolition"),Registry->GetModifier(RoadId,Record));
	TestTrue(TEXT("Removed pad stays gone"),Registry->CaptureModifierState().Modifiers.Num()==1);
	TestEqual(TEXT("Clear all"),Registry->ClearModifiers(EPWGModifierScope::All),1);
	const auto Empty = Registry->CaptureModifierState();
	TestTrue(TEXT("Replay approved saved pair"),Registry->RestoreModifierState(State).bSuccess);
	TestTrue(TEXT("Empty save clears saved edits"),Registry->RestoreModifierState(Empty).bSuccess && Registry->GetModifierCount()==0);
	World->DestroyWorld(false);
	return true;
}
#endif
