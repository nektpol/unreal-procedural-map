// Developed by Neko Creative Technologies
#include "Terrain/Modifiers/PWGModifierRegistry.h"
#include "Hydrology/PWGPublicationProfile.h"
#include "Terrain/Modifiers/PWGModifierGeometry.h"
#include "Hydrology/PWGHydrologyLibrary.h"
#include "Terrain/Modifiers/PWGModifierBounds.h"
#include "Terrain/Modifiers/PWGHeightEdits.h"
#include "Terrain/Foliage/PWGFoliageMask.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Surface/PWGSurfaceLibrary.h"

namespace PWGRegistry
{
	FBox2D HeightBounds(const FPWGModifierRecord& Record, const FBox2D& Core)
	{
		const auto& P = Record.Profile;
		return P.Operation != EPWGHeightOperation::None && P.Strength > 0 ?
			Core.ExpandBy(P.HeightReach()) : FBox2D(ForceInit);
	}

	FBox2D MaskBounds(const FPWGModifierRecord& Record, const FBox2D& Core)
	{
		return Record.Profile.HasSurfaceMask() ? Core.ExpandBy(Record.Profile.MaskReach()) : FBox2D(ForceInit);
	}

	double Margin(const FPWGModifierProfile& P)
	{
		return FMath::Max3(P.MaskReach(),double(P.HeightReach()),double(P.bSuppressFoliage ? P.Clearance : 0.f));
	}

	FBox2D Footprint(const FPWGModifierRecord& R)
	{
		const auto& P = R.Profile;
		const auto& Path = R.Request.Points;
		FBox2D Box(ForceInit);
		if (P.Shape == EPWGModifierShape::Box)
		{
			const FVector2D Center(Path[0].Position);
			const FVector2D X = FVector2D(.5*P.Length,0).GetRotated(R.Request.YawDegrees);
			const FVector2D Y = FVector2D(0,.5*P.Width).GetRotated(R.Request.YawDegrees);
			Box += Center+X+Y;
			Box += Center+X-Y;
			Box += Center-X+Y;
			Box += Center-X-Y;
		}
		else
		{
			for (const auto& Point : Path)
			{
				const FVector2D XY(Point.Position);
				double Radius = 0.;
				if (P.Shape == EPWGModifierShape::Circle) Radius = .5*P.Width;
				if (P.Shape == EPWGModifierShape::OpenCorridor) Radius = .5*P.Width*Point.WidthScale;
				Box += XY-FVector2D(Radius,Radius);
				Box += XY+FVector2D(Radius,Radius);
			}
		}
		return Box.ExpandBy(FMath::Max(0.,double(P.BoundaryOffset)));
	}

	enum class EContact { Separate, Touching, Possible };

	EContact Contact(const FPWGModifierRecord& A, const FPWGModifierRecord& B,
		const FBox2D& Common, const FPWGRegistrySettings& Config)
	{
		// Each signed field changes by at most the distance moved. Reject a whole box
		// if either field stays positive even at its most distant corner.
		TArray<FBox2D,TInlineAllocator<32>> Pending;
		Pending.Add(Common);
		bool Uncertain = false;
		int32 Budget = Config.MaxContactSamples;
		while (!Pending.IsEmpty())
		{
			if (--Budget < 0) return EContact::Possible;
			const FBox2D Box = Pending.Pop(EAllowShrinking::No);
			const FVector2D Mid = Box.GetCenter();
			const FVector2D Extent = Box.GetExtent();
			const double Radius = Extent.Size();
			FPWGModifierSample S;
			if (!UPWGModifierGeometry::SampleModifier(A,Mid,S)) return EContact::Possible;
			if (S.SignedDistance > Radius) continue;
			const bool InsideA = S.bInside;
			if (!UPWGModifierGeometry::SampleModifier(B,Mid,S)) return EContact::Possible;
			if (S.SignedDistance > Radius) continue;
			if (InsideA && S.bInside) return EContact::Touching;
			const int32 Axis = Extent.X >= Extent.Y ? 0 : 1;
			if (Radius <= Config.ContactTolerance || Mid[Axis] <= Box.Min[Axis] || Mid[Axis] >= Box.Max[Axis])
			{
				Uncertain = true;
				continue;
			}
			FBox2D Left = Box, Right = Box;
			Left.Max[Axis] = Right.Min[Axis] = Mid[Axis];
			Pending.Add(Left);
			Pending.Add(Right);
		}
		return Uncertain ? EContact::Possible : EContact::Separate;
	}

	bool Matches(const FPWGModifierInteraction& Rule, FName A, FName B)
	{
		return (Rule.First == A && Rule.Second == B) || (Rule.First == B && Rule.Second == A);
	}

	EPWGModifierOverlap Policy(const FPWGModifierRecord& A, const FPWGModifierRecord& B, const FPWGRegistrySettings& Config)
	{
		using E = EPWGModifierOverlap;
		const auto& X = A.Profile;
		const auto& Y = B.Profile;
		if (X.Tags.HasAny(Y.BlockedTags) || Y.Tags.HasAny(X.BlockedTags)) return E::Reject;
		for (const auto& Rule : Config.Interactions)
			if (Matches(Rule,A.Request.DefinitionId,B.Request.DefinitionId)) return Rule.Policy;
		if (X.Overlap == E::Reject || Y.Overlap == E::Reject) return E::Reject;
		if (X.Overlap == E::RequireReview || Y.Overlap == E::RequireReview) return E::RequireReview;
		return E::Allow;
	}
}

bool UPWGModifierLibrary::ValidateRegistry(FString& Error) const
{
	Error.Reset();
	if (WorldRevision < 1)
	{
		Error = TEXT("World Revision must be positive.");
		return false;
	}
	if (!FMath::IsFinite(Registry.CellSize) || Registry.CellSize < 1.f ||
		!FMath::IsFinite(Registry.ContactTolerance) || Registry.ContactTolerance < .01f ||
		Registry.MaxCells < 1 || Registry.MaxCells > 65536 ||
		Registry.MaxContactSamples < 1 || Registry.MaxContactSamples > 65536)
	{
		Error = TEXT("Check registry grid, contact tolerance and work limits.");
		return false;
	}
	for (int32 I=0; I<Registry.Interactions.Num(); ++I)
	{
		const auto& Rule = Registry.Interactions[I];
		if (!ResolveModifier(Rule.First) || !ResolveModifier(Rule.Second))
		{
			Error = FString::Printf(TEXT("Unknown definition in interaction %d."),I);
			return false;
		}
		for (int32 J=0; J<I; ++J)
			if (PWGRegistry::Matches(Registry.Interactions[J],Rule.First,Rule.Second))
			{
				Error = FString::Printf(TEXT("Duplicate interaction pair at %d and %d."),J,I);
				return false;
			}
	}
	return true;
}

const UPWGModifierLibrary* UPWGModifierRegistry::Library() const
{
	const auto* Manager = Cast<APWGTerrainManager>(GetOwner());
	return Manager ? Manager->ModifierLibrary.Get() : nullptr;
}

bool UPWGModifierRegistry::CellsFor(const FBox2D& Box, FIntPoint& Lo, FIntPoint& Hi) const
{
	for (int32 I=0; I<2; ++I)
	{
		const double A = Box.Min[I]/CellSize, B = Box.Max[I]/CellSize;
		if (A <= MIN_int32 || B >= MAX_int32 || B-A > MaxCells) return false;
		Lo[I] = FMath::FloorToInt(A);
		Hi[I] = FMath::FloorToInt(B);
	}
	return int64(Hi.X-Lo.X+1)*(Hi.Y-Lo.Y+1) <= MaxCells;
}

void UPWGModifierRegistry::Index(const FEntry& Entry, bool bAdd)
{
	const FGuid Id = Entry.Record.Request.ModifierId;
	FIntPoint Lo,Hi;
	if (!CellsFor(Entry.Bounds,Lo,Hi))
	{
		if (bAdd) Overflow.Add(Id);
		else Overflow.Remove(Id);
		return;
	}
	for (int32 X=Lo.X; X<=Hi.X; ++X)
		for (int32 Y=Lo.Y; Y<=Hi.Y; ++Y)
		{
			const FIntPoint Key(X,Y);
			if (bAdd) Cells.FindOrAdd(Key).Add(Id);
			else if (auto* Bucket = Cells.Find(Key))
			{
				Bucket->Remove(Id);
				if (Bucket->IsEmpty()) Cells.Remove(Key);
			}
		}
}

void UPWGModifierRegistry::RefreshIndex(const FPWGRegistrySettings& Settings)
{
	if (CellSize == Settings.CellSize && MaxCells == Settings.MaxCells) return;
	Cells.Reset();
	Overflow.Reset();
	CellSize = Settings.CellSize;
	MaxCells = Settings.MaxCells;
	for (const auto& Pair : Entries) Index(Pair.Value,true);
}

TArray<FGuid> UPWGModifierRegistry::GetModifiersInArea(FVector2D MinXY, FVector2D MaxXY) const
{
	check(IsInGameThread());
	if (MinXY.ContainsNaN() || MaxXY.ContainsNaN() || MinXY.X > MaxXY.X || MinXY.Y > MaxXY.Y) return {};
	const FBox2D Box(MinXY,MaxXY);
	TSet<FGuid> Found;
	auto Consider = [&](FGuid Id)
	{
		if (Entries.FindChecked(Id).Bounds.Intersect(Box)) Found.Add(Id);
	};
	FIntPoint Lo,Hi;
	if (!CellsFor(Box,Lo,Hi))
	{
		for (const auto& Pair : Entries) Consider(Pair.Key);
	}
	else
	{
		for (FGuid Id : Overflow) Consider(Id);
		for (int32 X=Lo.X; X<=Hi.X; ++X)
			for (int32 Y=Lo.Y; Y<=Hi.Y; ++Y)
				if (const auto* Bucket = Cells.Find(FIntPoint(X,Y)))
					for (FGuid Id : *Bucket) Consider(Id);
	}
	auto Result = Found.Array();
	Result.Sort([this](const FGuid& A,const FGuid& B)
	{
		const auto& X = Entries.FindChecked(A).Record.Profile;
		const auto& Y = Entries.FindChecked(B).Record.Profile;
		if (X.Layer != Y.Layer) return X.Layer < Y.Layer;
		if (X.Priority != Y.Priority) return X.Priority < Y.Priority;
		return A < B;
	});
	return Result;
}

TArray<FGuid> UPWGModifierRegistry::GetModifiersAtPoint(FVector2D WorldXY, bool bIncludeMargins) const
{
	auto Result = GetModifiersInArea(WorldXY,WorldXY);
	Result.RemoveAll([&](FGuid Id)
	{
		const auto& R = Entries.FindChecked(Id).Record;
		FPWGModifierSample S;
		return !UPWGModifierGeometry::SampleModifier(R,WorldXY,S) ||
			S.SignedDistance > (bIncludeMargins ? PWGRegistry::Margin(R.Profile) : 0.);
	});
	return Result;
}

bool UPWGModifierRegistry::PrepareEntry(const FPWGModifierRequest& Request, FEntry& Candidate, FString& Error) const
{
	if (!Library()->PrepareModifier(Request,Candidate.Record,Error)) return false;
	const auto& Profile = Candidate.Record.Profile;
	if (!Profile.SurfaceId.IsNone() && Profile.SurfaceCoverage > 0)
	{
		const auto* Surfaces = CastChecked<APWGTerrainManager>(GetOwner())->SurfaceLibrary.Get();
		const auto* Slices = Surfaces ? Surfaces->BuiltSlices.Find(Profile.SurfaceId) : nullptr;
		if (!Slices || Slices->Primary < 0 || Slices->Secondary < 0 || !IsValid(Surfaces->Surfaces.FindRef(Profile.SurfaceId).Get()))
		{
			Error = FString::Printf(TEXT("Surface '%s' is missing or unbuilt. Check the manager's surface library."),*Profile.SurfaceId.ToString());
			return false;
		}
	}
	Candidate.Core = PWGRegistry::Footprint(Candidate.Record);
	Candidate.Bounds = Candidate.Core.ExpandBy(PWGRegistry::Margin(Profile));
	return true;
}

FPWGModifierDecision UPWGModifierRegistry::Evaluate(const FPWGModifierRequest& Request, bool bUpdate, FEntry& Candidate) const
{
	check(IsInGameThread());
	using namespace PWGRegistry;
	FPWGModifierDecision D;
	const auto* Lib = Library();
	if (!IsValid(Lib))
	{
		D.Error = TEXT("Assign a modifier library on the terrain manager.");
		return D;
	}
	if (!Lib->ValidateRegistry(D.Error) || !PrepareEntry(Request,Candidate,D.Error)) return D;
	D.ModifierId = Candidate.Record.Request.ModifierId;
	if (Entries.Contains(D.ModifierId) != bUpdate)
	{
		D.Error = bUpdate ? TEXT("Update requires an existing modifier ID.") : TEXT("Modifier ID already registered.");
		return D;
	}
	if (bUpdate && !Entries.FindChecked(D.ModifierId).Record.ProviderId.IsNone())
	{
		D.Error=TEXT("Generated corridors must be replaced by their provider.");
		return D;
	}
	const auto& Profile = Candidate.Record.Profile;
	const auto& Box = Candidate.Core;
	for (FGuid Id : GetModifiersInArea(Box.Min,Box.Max))
	{
		if (Id == D.ModifierId) continue;
		const auto& Other = Entries.FindChecked(Id);
		if (!Other.Core.Intersect(Box)) continue;
		const auto Rule = Policy(Candidate.Record,Other.Record,Lib->Registry);
		if (Rule == EPWGModifierOverlap::Allow) continue;
		const auto Hit = Contact(Candidate.Record,Other.Record,Box.Overlap(Other.Core),Lib->Registry);
		if (Hit == EContact::Separate) continue;
		if (Hit == EContact::Possible) D.PossibleContacts.Add(Id);
		if (Rule == EPWGModifierOverlap::Reject) D.BlockedBy.Add(Id);
		else D.ReviewWith.Add(Id);
	}
	D.Policy = !D.BlockedBy.IsEmpty() ? EPWGModifierOverlap::Reject :
		(!D.ReviewWith.IsEmpty() ? EPWGModifierOverlap::RequireReview : EPWGModifierOverlap::Allow);
	if (Profile.IsProfiledCorridor())
	{
		FPWGHeightEdits::PreviewCorridor(*CastChecked<APWGTerrainManager>(GetOwner()),Candidate.Record,D.Corridor);
		if (!D.Corridor.Issues.IsEmpty())
		{
			D.Policy = EPWGModifierOverlap::Reject;
			D.Error = TEXT("Corridor failed terrain validation. See Corridor.Issues.");
		}
	}
	else if (Profile.Operation == EPWGHeightOperation::Flatten)
	{
		FPWGHeightEdits::PreviewFoundation(*CastChecked<APWGTerrainManager>(GetOwner()),Candidate.Core,Candidate.Record,D.Foundation);
		if (!D.Foundation.Issues.IsEmpty())
		{
			D.Policy = EPWGModifierOverlap::Reject;
			D.Error = TEXT("Footprint failed terrain validation. See Foundation.Issues.");
		}
	}
	return D;
}

FPWGModifierDecision UPWGModifierRegistry::PreviewModifier(const FPWGModifierRequest& Request, bool bUpdate) const
{
	FEntry Candidate;
	return Evaluate(Request,bUpdate,Candidate);
}

bool UPWGModifierRegistry::Commit(const FPWGModifierRequest& Request, bool bUpdate, bool bApprove, FPWGModifierDecision& Decision)
{
	FEntry Candidate;
	Decision = Evaluate(Request,bUpdate,Candidate);
	if (Decision.Policy == EPWGModifierOverlap::Reject ||
		(Decision.Policy == EPWGModifierOverlap::RequireReview && !bApprove)) return false;
	auto* Manager = CastChecked<APWGTerrainManager>(GetOwner());
	RefreshIndex(Library()->Registry);
	FBox2D Previous(ForceInit), PreviousMask(ForceInit);
	TArray<FBox2D> TravelBounds;
	TOptional<FPWGFoliageMask> OldMask, NewMask;
	if (bUpdate)
	{
		const auto& Old = Entries.FindChecked(Decision.ModifierId);
		TravelBounds.Add(Old.Bounds);
		Previous = PWGRegistry::HeightBounds(Old.Record,Old.Core);
		PreviousMask = PWGRegistry::MaskBounds(Old.Record,Old.Core);
		if (Old.Record.Profile.bSuppressFoliage) OldMask.Emplace(Old.Record,Old.Core);
		Index(Old,false);
	}
	auto& Stored = Entries.Add(Decision.ModifierId,MoveTemp(Candidate));
	Index(Stored,true);
	TravelBounds.Add(Stored.Bounds);
	Manager->InvalidateTravelAreas(TravelBounds);
	++Revision;
	Manager->RefreshModifiedHeights(Previous,PWGRegistry::HeightBounds(Stored.Record,Stored.Core),
		PreviousMask,PWGRegistry::MaskBounds(Stored.Record,Stored.Core));
	if (Stored.Record.Profile.bSuppressFoliage) NewMask.Emplace(Stored.Record,Stored.Core);
	FPWGFoliageMask::Refresh(*Manager,OldMask.GetPtrOrNull(),NewMask.GetPtrOrNull());
	return true;
}

bool UPWGModifierRegistry::RegisterModifier(const FPWGModifierRequest& Request, FPWGModifierDecision& Decision, bool bApproveReview)
{
	return Commit(Request,false,bApproveReview,Decision);
}

bool UPWGModifierRegistry::UpdateModifier(const FPWGModifierRequest& Request, FPWGModifierDecision& Decision, bool bApproveReview)
{
	return Commit(Request,true,bApproveReview,Decision);
}

bool UPWGModifierRegistry::GetModifier(FGuid ModifierId, FPWGModifierRecord& Record) const
{
	check(IsInGameThread());
	const auto* Entry = Entries.Find(ModifierId);
	Record = Entry ? Entry->Record : FPWGModifierRecord();
	return Entry != nullptr;
}

bool UPWGModifierRegistry::RemoveModifier(FGuid ModifierId)
{
	check(IsInGameThread());
	const auto* Existing=Entries.Find(ModifierId);
	if (!Existing || !Existing->Record.ProviderId.IsNone()) return false;
	ApplyBatch({ModifierId},{});
	return true;
}

int32 UPWGModifierRegistry::RemoveModifiersForOwner(FGuid OwnerId)
{
	check(IsInGameThread());
	if (!OwnerId.IsValid()) return 0;
	TArray<FGuid> Ids;
	for (const auto& Pair : Entries)
		if (Pair.Value.Record.Request.OwnerId == OwnerId && Pair.Value.Record.Profile.bRemoveWithOwner)
			Ids.Add(Pair.Key);
	ApplyBatch(Ids,{});
	return Ids.Num();
}

bool UPWGModifierRegistry::ReplaceProceduralCarves(FName Provider, TConstArrayView<FPWGModifierRequest> Requests,
	double CutLimitCm, bool ApproveReviews, FString& Error, const TMap<FGuid,const UPWGWaterEnvironment*>* RiverBanks)
{
	CSV_SCOPED_TIMING_STAT(PWGPublication, Channels);
	check(IsInGameThread());
	using namespace PWGRegistry;
	Error.Reset();
	if (Provider.IsNone()) { Error=TEXT("Missing procedural provider ID."); return false; }
	TArray<FGuid> Previous;
	for (const auto& Pair : Entries)
		if (Pair.Value.Record.ProviderId==Provider) Previous.Add(Pair.Key);
	Previous.Sort();
	if (Requests.IsEmpty()) { ApplyBatch(Previous,{}); return true; }
	const auto* Lib=Library();
	if (!IsValid(Lib) || !FMath::IsFinite(CutLimitCm) || CutLimitCm<=0)
	{
		Error=TEXT("Check the modifier library and maximum cut.");
		return false;
	}
	if (!Lib->ValidateRegistry(Error)) return false;
	TMap<FGuid,FEntry> Staged;
	Staged.Reserve(Requests.Num());
	for (const auto& Request : Requests)
	{
		const auto Id=Request.ModifierId;
		const auto* Old=Entries.Find(Id);
		if (!Id.IsValid() || Staged.Contains(Id) || (Old && Old->Record.ProviderId!=Provider))
		{
			Error=TEXT("Duplicate or conflicting generated corridor ID.");
			return false;
		}
		auto& Candidate=Staged.Add(Id);
		if (!PrepareEntry(Request,Candidate,Error)) return false;
		auto& Record=Candidate.Record;
		auto& P=Record.Profile;
		if (P.Shape!=EPWGModifierShape::OpenCorridor || P.Operation!=EPWGHeightOperation::Carve ||
			(P.Target!=EPWGHeightTarget::ExistingGround && P.Target!=EPWGHeightTarget::PathElevation))
		{
			Error=TEXT("Generated channels require a Path Elevation or Existing Ground carve corridor.");
			return false;
		}
		if (RiverBanks)
		{
			if (const auto* Env = RiverBanks->FindRef(Id))
			{
				Env->ApplyBankSettings(Record);
				Candidate.Bounds=Candidate.Core.ExpandBy(Margin(P));
			}
		}
		Record.ProviderId=Provider;
		Record.ProviderCutLimit=CutLimitCm;
		P.bPersistent=false;
		P.bRemoveWithOwner=false;
		FPWGCorridorPreview Preview;
		FPWGHeightEdits::PreviewCorridor(*CastChecked<APWGTerrainManager>(GetOwner()),Record,Preview);
		if (!Preview.Issues.IsEmpty())
		{
			Error=FString::Printf(TEXT("Channel %s failed corridor validation (%s)."),*Id.ToString(),
				*UEnum::GetValueAsString(Preview.Issues[0]));
			return false;
		}
		// Adjacent segments compose one provider. Check every other owner using
		// the same interaction rules and narrow phase as authored edits.
		const auto& Box=Candidate.Core;
		for (FGuid OtherId : GetModifiersInArea(Box.Min,Box.Max))
		{
			const auto& Other=Entries.FindChecked(OtherId);
			if (Other.Record.ProviderId==Provider || !Other.Core.Intersect(Box)) continue;
			const auto Rule=Policy(Record,Other.Record,Lib->Registry);
			if (Rule==EPWGModifierOverlap::Allow || (Rule==EPWGModifierOverlap::RequireReview && ApproveReviews)) continue;
			if (Contact(Record,Other.Record,Box.Overlap(Other.Core),Lib->Registry)==EContact::Separate) continue;
			Error=FString::Printf(TEXT("Channel %s %s %s (%s)."),*Id.ToString(),
				Rule==EPWGModifierOverlap::Reject ? TEXT("blocked by") : TEXT("requires review with"),
				*Other.Record.Request.DefinitionId.ToString(),*OtherId.ToString());
			return false;
		}
	}
	ApplyBatch(Previous,MoveTemp(Staged),Lib->Registry.bReuseUnchangedProceduralRecords);
	return true;
}

void UPWGModifierRegistry::ReplaceShoreMasks(TArray<FPWGModifierRecord>&& Records)
{
	CSV_SCOPED_TIMING_STAT(PWGPublication, Shores);
	if (!ShoreMasks && Records.IsEmpty()) return;
	if (!ShoreMasks) ShoreMasks = NewObject<UPWGModifierRegistry>(GetOwner(),NAME_None,RF_Transient);
	TArray<FGuid> Previous;
	ShoreMasks->Entries.GetKeys(Previous);
	Previous.Sort();
	TMap<FGuid,FEntry> Next;
	for (auto& Record : Records)
	{
		auto& Entry = Next.Add(Record.Request.ModifierId);
		Entry.Core = PWGRegistry::Footprint(Record);
		Entry.Bounds = Entry.Core.ExpandBy(PWGRegistry::Margin(Record.Profile));
		Entry.Record = MoveTemp(Record);
	}
	ShoreMasks->ApplyBatch(Previous,MoveTemp(Next),Library() && Library()->Registry.bReuseUnchangedProceduralRecords);
}

void UPWGModifierRegistry::ApplyBatch(const TArray<FGuid>& RemoveIds, TMap<FGuid,FEntry>&& Additions, bool bReuseUnchanged)
{
	CSV_SCOPED_TIMING_STAT(PWGPublication, RegistryCommit);
	check(IsInGameThread());
	if (RemoveIds.IsEmpty() && Additions.IsEmpty()) return;
	TArray<FBox2D> Heights, Masks, TravelBounds;
	auto& Manager = *CastChecked<APWGTerrainManager>(GetOwner());
	TArray<FPWGFoliageMask> Previous, Current;
	auto Collect = [&](const FEntry& Entry, TArray<FPWGFoliageMask>& Foliage)
	{
		if (this==Manager.ModifierRegistry.Get() && Entry.Record.ProviderId.IsNone()) TravelBounds.Add(Entry.Bounds);
		const auto Height = PWGRegistry::HeightBounds(Entry.Record,Entry.Core);
		const auto Mask = PWGRegistry::MaskBounds(Entry.Record,Entry.Core);
		if (Height.bIsValid) Heights.Add(Height);
		if (Mask.bIsValid) Masks.Add(Mask);
		if (Entry.Record.Profile.bSuppressFoliage || Entry.Record.BankWetCoreCm>=0.) Foliage.Emplace(Entry.Record,Entry.Core);
	};
	if (!Additions.IsEmpty()) RefreshIndex(Library()->Registry);
	for (FGuid Id : RemoveIds)
	{
		const auto& Entry = Entries.FindChecked(Id);
		if (bReuseUnchanged)
		{
			const auto* Next = Additions.Find(Id);
			if (Next && Entry.Record.BankWetCoreCm == Next->Record.BankWetCoreCm &&
				FPWGModifierRecord::StaticStruct()->CompareScriptStruct(&Entry.Record,&Next->Record,0))
			{
				Additions.Remove(Id);
				continue;
			}
		}
		Collect(Entry,Previous);
		Index(Entry,false);
		Entries.Remove(Id);
	}
	for (auto& Pair : Additions)
	{
		Collect(Pair.Value,Current);
		Index(Pair.Value,true);
		Entries.Add(Pair.Key,MoveTemp(Pair.Value));
	}
	++Revision;
	Manager.InvalidateTravelAreas(TravelBounds);
	Manager.RefreshModifierAreas(Heights,Masks);
	FPWGFoliageMask::RefreshBatch(Manager,Previous,Current);
}

int32 UPWGModifierRegistry::ClearModifiers(EPWGModifierScope Scope)
{
	check(IsInGameThread());
	TArray<FGuid> Ids;
	for (const auto& Pair : Entries)
	{
		const bool bSaved = Pair.Value.Record.Profile.bPersistent;
		if (Scope == EPWGModifierScope::All || (bSaved && Scope == EPWGModifierScope::Persistent) ||
			(!bSaved && Scope == EPWGModifierScope::TransientOnly)) Ids.Add(Pair.Key);
	}
	ApplyBatch(Ids,{});
	if (Scope!=EPWGModifierScope::Persistent)
		if (auto* Manager=Cast<APWGTerrainManager>(GetOwner()); Manager && Manager->ModifierRegistry==this)
			Manager->ClearRiverCarving();
	return Ids.Num();
}

namespace PWGRegistry
{
	constexpr int32 SaveSchema = 1;
}

FPWGModifierState UPWGModifierRegistry::CaptureModifierState() const
{
	check(IsInGameThread());
	FPWGModifierState State;
	const auto* Lib = Library();
	if (!IsValid(Lib) || Lib->WorldRevision < 1) return State;
	State.SchemaVersion = PWGRegistry::SaveSchema;
	State.WorldSeed = FPWGHeightEdits::GetWorldSeed(*CastChecked<APWGTerrainManager>(GetOwner()));
	State.WorldRevision = Lib->WorldRevision;
	for (const auto& Pair : Entries)
	{
		const auto& R = Pair.Value.Record;
		if (!R.Profile.bPersistent) continue;
		auto& Saved = State.Modifiers.AddDefaulted_GetRef();
		Saved.Request = R.Request;
		Saved.DefinitionRevision = R.DefinitionRevision;
		Saved.FoundationHeight = R.FoundationHeight;
	}
	State.Modifiers.Sort([](const FPWGSavedModifier& A, const FPWGSavedModifier& B)
	{
		return A.Request.ModifierId < B.Request.ModifierId;
	});
	return State;
}

FPWGModifierRestoreResult UPWGModifierRegistry::RestoreModifierState(const FPWGModifierState& State,
	bool bKeepTransient, bool bApproveTransientReviews)
{
	check(IsInGameThread());
	using namespace PWGRegistry;
	FPWGModifierRestoreResult Result;
	auto Fail = [&](const FString& Error, FGuid Id = {}, FGuid Conflict = {})
	{
		Result.Error = Error;
		Result.FailedId = Id;
		Result.ConflictId = Conflict;
		return Result;
	};
	const auto* Lib = Library();
	if (!IsValid(Lib)) return Fail(TEXT("Assign a modifier library before restoring."));
	if (State.SchemaVersion != SaveSchema) return Fail(TEXT("Unsupported modifier save version."));
	if (State.WorldRevision != Lib->WorldRevision ||
		State.WorldSeed != FPWGHeightEdits::GetWorldSeed(*CastChecked<APWGTerrainManager>(GetOwner())))
		return Fail(TEXT("World seed or revision does not match the saved terrain."));
	if (!Lib->ValidateRegistry(Result.Error)) return Result;

	// Stage all entries first. Committed planes and approved saved pairs must be independent of replay order.
	TMap<FGuid,FEntry> Staged;
	TArray<FGuid> RemoveIds;
	TArray<const FEntry*> Ordered;
	for (const auto& Pair : Entries)
	{
		if (bKeepTransient && !Pair.Value.Record.Profile.bPersistent) Ordered.Add(&Pair.Value);
		else RemoveIds.Add(Pair.Key);
	}
	for (const auto& Saved : State.Modifiers)
	{
		const FGuid Id = Saved.Request.ModifierId;
		const auto* Existing = Entries.Find(Id);
		if (!Id.IsValid() || Staged.Contains(Id) || (bKeepTransient && Existing && !Existing->Record.Profile.bPersistent))
			return Fail(TEXT("Invalid, duplicate or retained modifier ID."),Id);
		auto& Entry = Staged.Add(Id);
		FString Error;
		if (!PrepareEntry(Saved.Request,Entry,Error)) return Fail(Error,Id);
		auto& R = Entry.Record;
		if (!R.Profile.bPersistent || R.DefinitionRevision != Saved.DefinitionRevision)
			return Fail(TEXT("Definition revision or persistence changed. Migrate the save before restoring."),Id);
		if (!FMath::IsFinite(Saved.FoundationHeight) || FMath::Abs(Saved.FoundationHeight + R.Profile.HeightOffset) > MAX_flt)
			return Fail(TEXT("Invalid saved foundation elevation."),Id);
		R.FoundationHeight = Saved.FoundationHeight;
	}

	// Sweep cores after the map has finished growing. Never compare two unchanged transient entries.
	for (const auto& Pair : Staged) Ordered.Add(&Pair.Value);
	Ordered.Sort([](const FEntry& A, const FEntry& B) { return A.Core.Min.X < B.Core.Min.X; });
	for (int32 I=0; I<Ordered.Num(); ++I)
	{
		const auto& A = *Ordered[I];
		for (int32 J=I+1; J<Ordered.Num(); ++J)
		{
			const auto& B = *Ordered[J];
			if (B.Core.Min.X > A.Core.Max.X) break;
			if (!A.Core.Intersect(B.Core) || (!A.Record.Profile.bPersistent && !B.Record.Profile.bPersistent)) continue;
			const auto Rule = Policy(A.Record,B.Record,Lib->Registry);
			const bool bSavedPair = A.Record.Profile.bPersistent && B.Record.Profile.bPersistent;
			if (Rule == EPWGModifierOverlap::Allow ||
				(Rule == EPWGModifierOverlap::RequireReview && (bSavedPair || bApproveTransientReviews))) continue;
			if (Contact(A.Record,B.Record,A.Core.Overlap(B.Core),Lib->Registry) == EContact::Separate) continue;
			const auto& Edit = A.Record.Profile.bPersistent ? A : B;
			const auto& Other = A.Record.Profile.bPersistent ? B : A;
			return Fail(Rule == EPWGModifierOverlap::Reject ? TEXT("Blocked modifier overlap.") :
				TEXT("Review overlap with retained transient terrain before approving."),
				Edit.Record.Request.ModifierId,Other.Record.Request.ModifierId);
		}
	}
	Result.Removed = RemoveIds.Num();
	Result.Restored = Staged.Num();
	ApplyBatch(RemoveIds,MoveTemp(Staged));
	if (!bKeepTransient)
		if (auto* Manager=Cast<APWGTerrainManager>(GetOwner()); Manager && Manager->ModifierRegistry==this)
			Manager->ClearRiverCarving();
	Result.bSuccess = true;
	return Result;
}

void UPWGModifierRegistry::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ShoreMasks = nullptr;
	Cells.Reset();
	Overflow.Reset();
	Entries.Reset();
	Revision = 0;
	Super::EndPlay(EndPlayReason);
}
