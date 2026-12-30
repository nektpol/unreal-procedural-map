// Developed by Neko Creative Technologies
#pragma once

#include "Terrain/Modifiers/PWGModifierLibrary.h"

class APWGTerrainManager;
class UPWGFoliageDefinition;
class UPWGFoliageComponent;

/** Value snapshot for a single suppression footprint. Geometry uses the same world units as height edits. */
struct FPWGFoliageMask
{
	FPWGFoliageMask(const FPWGModifierRecord& InRecord, const FBox2D& Core)
		: Bounds(Core.ExpandBy(InRecord.BankWetCoreCm >= 0. ? FMath::Max(InRecord.Profile.Clearance,InRecord.Profile.WetnessReach) : InRecord.Profile.Clearance)), Record(InRecord) {}

	bool Contains(FVector2D XY) const;
	float BankWetness(FVector2D XY) const;
	static void Capture(const APWGTerrainManager& Manager, const FBox2D& Area,
		const UPWGFoliageDefinition& Layer, TArray<FPWGFoliageMask>& Out);
	static void Refresh(APWGTerrainManager& Manager, const FPWGFoliageMask* Previous, const FPWGFoliageMask* Current);
	static void RefreshBatch(APWGTerrainManager& Manager, TConstArrayView<FPWGFoliageMask> Previous, TConstArrayView<FPWGFoliageMask> Current);

private:
	bool bClearLayer = true;
	FBox2D Bounds;
	FPWGModifierRecord Record;
	static void RemoveCovered(UPWGFoliageComponent* Batch, TConstArrayView<const FPWGFoliageMask*> Masks);
};
