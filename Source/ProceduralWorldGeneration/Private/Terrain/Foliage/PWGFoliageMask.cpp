// Developed by Neko Creative Technologies
#include "Terrain/Foliage/PWGFoliageMask.h"
#include "Hydrology/PWGPublicationProfile.h"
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
	if (ShoreMasks && ShoreMasks->IsFoliageSuppressed(WorldXY,Definition)) return true;
	for (FGuid Id : GetModifiersInArea(WorldXY,WorldXY))
	{
		const auto& Record = Entries.FindChecked(Id).Record;
		if (PWGFoliage::Matches(Record.Profile,*Definition) && PWGFoliage::Covers(Record,WorldXY)) return true;
	}
	return false;
}

bool FPWGFoliageMask::Contains(FVector2D XY) const
{
	return bClearLayer && Bounds.IsInsideOrOn(XY) && PWGFoliage::Covers(Record,XY);
}

float FPWGFoliageMask::BankWetness(FVector2D XY) const
{
	FPWGModifierSample Sample;
	return Record.BankWetCoreCm >= 0. && Bounds.IsInsideOrOn(XY) &&
		UPWGModifierGeometry::SampleModifier(Record,XY,Sample) ? Record.Profile.Wetness*Sample.WetnessFalloff : 0.f;
}

void FPWGFoliageMask::Capture(const APWGTerrainManager& Manager, const FBox2D& Area,
	const UPWGFoliageDefinition& Layer, TArray<FPWGFoliageMask>& Out)
{
	check(IsInGameThread());
	const auto* Registry = Manager.ModifierRegistry.Get();
	if (!Registry) return;
	auto Gather = [&](const UPWGModifierRegistry* Source)
	{
		for (FGuid Id : Source->GetModifiersInArea(Area.Min,Area.Max))
		{
			const auto& Entry = Source->Entries.FindChecked(Id);
			const auto& Profile = Entry.Record.Profile;
			bool Clear = PWGFoliage::Matches(Profile,Layer) && Entry.Core.ExpandBy(Profile.Clearance).Intersect(Area);
			bool Filter = Layer.MinimumBankWetness>0 && Entry.Record.BankWetCoreCm>=0 &&
				Entry.Core.ExpandBy(Profile.WetnessReach).Intersect(Area);
			if (Clear || Filter) Out.Emplace_GetRef(Entry.Record,Entry.Core).bClearLayer = Clear;
		}
	};
	Gather(Registry);
	if (Registry->ShoreMasks) Gather(Registry->ShoreMasks);
}

void FPWGFoliageMask::RemoveCovered(UPWGFoliageComponent* Batch, TConstArrayView<const FPWGFoliageMask*> Masks)
{
	if (!IsValid(Batch)) return;
	TArray<int32> Remove;
	for (int32 I=Batch->GetInstanceCount()-1; I>=0; --I)
	{
		FTransform Transform;
		if (!Batch->GetInstanceTransform(I,Transform,true)) continue;
		const FVector2D XY(Transform.GetLocation());
		for (const auto* Mask : Masks)
		{
			if (!Mask->Contains(XY)) continue;
			Remove.Add(I);
			break;
		}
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
	CSV_SCOPED_TIMING_STAT(PWGPublication, RefreshFoliage);
	if (Previous.IsEmpty() && Current.IsEmpty()) return;
	TArray<const FPWGFoliageMask*, TInlineAllocator<8>> Old, Added;
	for (const auto& Pair : Manager.TerrainMap)
	{
		auto* Chunk = Pair.Value.Get();
		if (!IsValid(Chunk) || !Chunk->GrassLayers.ContainsByPredicate([](const auto& Layer)
			{ return Layer.bInRange && IsValid(Layer.Definition.Get()); })) continue;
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
			const auto IsBank = [](const FPWGFoliageMask* Mask){ return Mask->Record.BankWetCoreCm>=0.; };
			const bool Refilter = D->MinimumBankWetness>0 && (Old.ContainsByPredicate(IsBank) || Added.ContainsByPredicate(IsBank));
			const bool bRestore = Refilter || Old.ContainsByPredicate([D](const FPWGFoliageMask* Mask)
			{
				return PWGFoliage::Matches(Mask->Record.Profile,*D);
			});
			TArray<const FPWGFoliageMask*, TInlineAllocator<8>> Clearing;
			for (const auto* Mask : Added)
			{
				if (!PWGFoliage::Matches(Mask->Record.Profile,*D)) continue;
				Clearing.Add(Mask);
			}
			if (!Clearing.IsEmpty())
			{
				RemoveCovered(Layer.NearBatch.Get(),Clearing);
				RemoveCovered(Layer.MediumBatch.Get(),Clearing);
				RemoveCovered(Layer.FarBatch.Get(),Clearing);
			}
			else if (!bRestore) continue;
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
