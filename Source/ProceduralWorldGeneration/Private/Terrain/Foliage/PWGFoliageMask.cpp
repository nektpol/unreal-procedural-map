// Developed by Neko Creative Technologies
#include "Terrain/Foliage/PWGFoliageMask.h"
#include "Terrain/Actors/PWGTerrainChunk.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Foliage/PWGFoliageComponent.h"
#include "Terrain/Foliage/PWGFoliageDefinition.h"
#include "Terrain/Modifiers/PWGModifierGeometry.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"

namespace PWGFoliage
{
	bool Matches(const FPWGModifierProfile& Profile, const UPWGFoliageDefinition& Layer)
	{
		return Profile.bSuppressFoliage && (Profile.FoliageTags.IsEmpty() || Layer.FoliageTags.HasAny(Profile.FoliageTags));
	}

	bool Covers(const FPWGModifierRecord& Record, FVector2D XY)
	{
		FPWGModifierSample Sample;
		return UPWGModifierGeometry::SampleModifier(Record,XY,Sample) && Sample.SignedDistance <= Record.Profile.Clearance;
	}
}

bool UPWGModifierRegistry::IsFoliageSuppressed(FVector2D WorldXY, const UPWGFoliageDefinition* Definition) const
{
	if (!IsValid(Definition)) return false;
	for (FGuid Id : GetModifiersInArea(WorldXY,WorldXY))
	{
		const auto& Record = Entries.FindChecked(Id).Record;
		if (PWGFoliage::Matches(Record.Profile,*Definition) && PWGFoliage::Covers(Record,WorldXY)) return true;
	}
	return false;
}

bool FPWGFoliageMask::Contains(FVector2D XY) const
{
	return Bounds.IsInsideOrOn(XY) && PWGFoliage::Covers(Record,XY);
}

void FPWGFoliageMask::Capture(const APWGTerrainManager& Manager, const FBox2D& Area,
	const UPWGFoliageDefinition& Layer, TArray<FPWGFoliageMask>& Out)
{
	check(IsInGameThread());
	const auto* Registry = Manager.ModifierRegistry.Get();
	if (!Registry || !Registry->GetModifierCount()) return;
	for (FGuid Id : Registry->GetModifiersInArea(Area.Min,Area.Max))
	{
		const auto& Entry = Registry->Entries.FindChecked(Id);
		const auto& Profile = Entry.Record.Profile;
		if (PWGFoliage::Matches(Profile,Layer) && Entry.Core.ExpandBy(Profile.Clearance).Intersect(Area))
			Out.Emplace(Entry.Record,Entry.Core);
	}
}

void FPWGFoliageMask::RemoveCovered(UPWGFoliageComponent* Batch) const
{
	if (!IsValid(Batch)) return;
	TArray<int32> Remove;
	for (int32 I=Batch->GetInstanceCount()-1; I>=0; --I)
	{
		FTransform Transform;
		if (Batch->GetInstanceTransform(I,Transform,true) && Contains(FVector2D(Transform.GetLocation())))
			Remove.Add(I);
	}
	if (!Remove.IsEmpty()) Batch->RemoveInstances(Remove,true);
}

void FPWGFoliageMask::Refresh(APWGTerrainManager& Manager, const FPWGFoliageMask* Previous, const FPWGFoliageMask* Current)
{
	check(IsInGameThread());
	RefreshBatch(Manager,MakeArrayView(Previous,Previous ? 1 : 0),MakeArrayView(Current,Current ? 1 : 0));
}

void FPWGFoliageMask::RefreshBatch(APWGTerrainManager& Manager, TConstArrayView<FPWGFoliageMask> Previous,
	TConstArrayView<FPWGFoliageMask> Current)
{
	if (Previous.IsEmpty() && Current.IsEmpty()) return;
	TArray<const FPWGFoliageMask*, TInlineAllocator<8>> Old, Added;
	for (const auto& Pair : Manager.TerrainMap)
	{
		auto* Chunk = Pair.Value.Get();
		if (!IsValid(Chunk)) continue;
		const FBox2D Area = Chunk->GetChunkBounds();
		Old.Reset();
		Added.Reset();
		for (const auto& Mask : Previous)
			if (Mask.Bounds.Intersect(Area)) Old.Add(&Mask);
		for (const auto& Mask : Current)
			if (Mask.Bounds.Intersect(Area)) Added.Add(&Mask);
		if (Old.IsEmpty() && Added.IsEmpty()) continue;
		for (auto& Layer : Chunk->GrassLayers)
		{
			const auto* D = Layer.Definition.Get();
			if (!Layer.bInRange || !IsValid(D)) continue;
			const bool bRestore = Old.ContainsByPredicate([D](const FPWGFoliageMask* Mask)
			{
				return PWGFoliage::Matches(Mask->Record.Profile,*D);
			});
			bool bClear = false;
			for (const auto* Mask : Added)
			{
				if (!PWGFoliage::Matches(Mask->Record.Profile,*D)) continue;
				bClear = true;
				Mask->RemoveCovered(Layer.NearBatch.Get());
				Mask->RemoveCovered(Layer.MediumBatch.Get());
				Mask->RemoveCovered(Layer.FarBatch.Get());
			}
			if (!bRestore && !bClear) continue;
			// Never let a partial upload or a late worker reintroduce a covered clump.
			// A pending mesh publication already schedules every visible layer.
			if (Chunk->IsHeightRefreshPending())
			{
				Layer.Build.Reset();
				Layer.bNeedsBuild = false;
			}
			else if (bRestore || Layer.Build || Layer.bNeedsBuild)
				Chunk->RefreshGrassLayer(Layer);
		}
	}
}
