// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGRegistryTest,"PWG.Generation.Modifiers.Registry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGRegistryTest::RunTest(const FString& Parameters)
{
	auto* World = UWorld::CreateWorld(EWorldType::Game,false);
	auto* Manager = World->SpawnActor<APWGTerrainManager>();
	auto* Registry = Manager->ModifierRegistry.Get();
	auto* Lib = NewObject<UPWGModifierLibrary>();
	auto* Def = NewObject<UPWGModifierDefinition>();
	Def->Profile.Shape = EPWGModifierShape::Circle;
	Def->Profile.Width = 100;
	Def->Profile.BlendDistance = 0;
	Def->Profile.bSuppressFoliage = true;
	Def->Profile.Clearance = 50;
	Def->Profile.Overlap = EPWGModifierOverlap::Allow;
	Lib->Definitions.Add(TEXT("Site"),Def);
	Lib->Registry.CellSize = 100;
	Lib->Registry.MaxCells = 16;
	FPWGModifierRequest A;
	A.OwnerId = FGuid::NewGuid();
	A.ModifierId = FGuid::NewGuid();
	A.DefinitionId = TEXT("Site");
	A.Points.AddDefaulted_GetRef().Position = FVector(-100,-100,0);
	FPWGModifierDecision Decision;
	TestFalse(TEXT("Missing library"),Registry->RegisterModifier(A,Decision));
	Manager->ModifierLibrary = Lib;
	TestTrue(TEXT("Registered"),Registry->RegisterModifier(A,Decision));
	TestFalse(TEXT("Duplicate ID"),Registry->RegisterModifier(A,Decision));
	TestEqual(TEXT("Point excludes margin"),Registry->GetModifiersAtPoint({-20,-100}).Num(),0);
	TestEqual(TEXT("Include clearance"),Registry->GetModifiersAtPoint({-20,-100},true).Num(),1);
	TestEqual(TEXT("Deduplicate grid"),Registry->GetModifiersInArea({-199,-199},{0,0}).Num(),1);
	FPWGModifierRequest B = A;
	B.ModifierId = FGuid::NewGuid();
	Def->Profile.Priority = -5;
	Def->Profile.bRemoveWithOwner = false;
	TestTrue(TEXT("Allow second"),Registry->RegisterModifier(B,Decision));
	auto Hits = Registry->GetModifiersAtPoint({-100,-100});
	TestTrue(TEXT("Snapshot and order"),Hits.Num()==2 && Hits[0]==B.ModifierId);
	Def->Profile.Overlap = EPWGModifierOverlap::Reject;
	TestFalse(TEXT("Rejected replacement"),Registry->UpdateModifier(B,Decision,true));
	TestTrue(TEXT("Retains index and revision"),Registry->GetModifierRevision()==2 &&
		Registry->GetModifiersAtPoint({-100,-100}).Num()==2);
	Lib->Registry.MaxCells = 1;
	B.Points[0].Position.X = 600;
	TestTrue(TEXT("Move and rebuild"),Registry->UpdateModifier(B,Decision));
	TestEqual(TEXT("Old cells removed"),Registry->GetModifiersAtPoint({-100,-100}).Num(),1);
	TestEqual(TEXT("Overflow lookup"),Registry->GetModifiersAtPoint({600,-100}).Num(),1);
	TestEqual(TEXT("Large query"),Registry->GetModifiersInArea({-1e9,-1e9},{1e9,1e9}).Num(),2);
	TestEqual(TEXT("Invalid owner"),Registry->RemoveModifiersForOwner(FGuid()),0);
	TestEqual(TEXT("Selective removal"),Registry->RemoveModifiersForOwner(A.OwnerId),1);
	TestTrue(TEXT("Remove remaining"),Registry->RemoveModifier(B.ModifierId));
	TestFalse(TEXT("Missing ID"),Registry->UpdateModifier(B,Decision));
	TestEqual(TEXT("No stale membership"),Registry->GetModifiersAtPoint({600,-100}).Num(),0);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGInteractionTest,"PWG.Generation.Modifiers.Interactions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGInteractionTest::RunTest(const FString& Parameters)
{
	auto* World = UWorld::CreateWorld(EWorldType::Game,false);
	auto* Manager = World->SpawnActor<APWGTerrainManager>();
	auto* Registry = Manager->ModifierRegistry.Get();
	auto* Lib = NewObject<UPWGModifierLibrary>();
	Manager->ModifierLibrary = Lib;
	auto* Site = NewObject<UPWGModifierDefinition>();
	auto* Road = NewObject<UPWGModifierDefinition>();
	Site->Profile.Overlap = EPWGModifierOverlap::Reject;
	Road->Profile.Shape = EPWGModifierShape::OpenCorridor;
	Road->Profile.Width = 20;
	Lib->Definitions.Add(TEXT("Area"),Site);
	Lib->Definitions.Add(TEXT("Path"),Road);
	FPWGModifierRequest A,B;
	A.DefinitionId = TEXT("Area");
	B.DefinitionId = TEXT("Path");
	for (FVector V : {FVector(0,0,0),FVector(400,0,0),FVector(400,100,0),FVector(100,100,0),FVector(100,400,0),FVector(0,400,0)})
		A.Points.AddDefaulted_GetRef().Position = V;
	B.Points.AddDefaulted_GetRef().Position = FVector(200,200,0);
	B.Points.AddDefaulted_GetRef().Position = FVector(500,200,0);
	FPWGModifierDecision D;
	TestTrue(TEXT("Foundation"),Registry->RegisterModifier(A,D));
	TestTrue(TEXT("Disjoint despite overlapping bounds"),Registry->PreviewModifier(B).Policy==EPWGModifierOverlap::Allow);
	B.Points[0].Position.X = -500;
	TestFalse(TEXT("Crossing without interior endpoints"),Registry->RegisterModifier(B,D,true));
	TestEqual(TEXT("Blocking ID"),D.BlockedBy.Num(),1);
	auto& Rule = Lib->Registry.Interactions.AddDefaulted_GetRef();
	Rule.First = A.DefinitionId;
	Rule.Second = B.DefinitionId;
	TestFalse(TEXT("Review pending"),Registry->RegisterModifier(B,D));
	TestTrue(TEXT("No preview mutations"),D.ReviewWith.Num()==1 && Registry->GetModifierRevision()==1);
	TestTrue(TEXT("Explicit approval"),Registry->RegisterModifier(B,D,true));
	TestTrue(TEXT("Reverse order"),Registry->PreviewModifier(A).ReviewWith.Num()==1);
	FPWGModifierInteraction Reverse = Rule;
	Swap(Reverse.First,Reverse.Second);
	Lib->Registry.Interactions.Add(Reverse);
	FString Error;
	TestFalse(TEXT("Symmetric duplicate rejected"),Lib->ValidateRegistry(Error));
	World->DestroyWorld(false);
	return true;
}
#endif
