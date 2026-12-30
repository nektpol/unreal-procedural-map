// Developed by Neko Creative Technologies
#include "Hydrology/PWGTravelScheduler.h"
#include "Hydrology/PWGHydrologyLibrary.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Serialization/MemoryWriter.h"
#include "Algo/BinarySearch.h"
#include "Containers/Ticker.h"

namespace
{
	bool AddRivers(const UPWGHydrologyGrid& Grid,const UPWGHydrologyLibrary& Library,
		const TArray<FGuid>& Excluded,int32 Begin,int32 End,FPWGWaterQueryIndex& Index)
	{
		for (int32 I=Begin; I<End; ++I)
		{
			if (Algo::BinarySearch(Excluded,Grid.GetRiverLinkId(I))!=INDEX_NONE) continue;
			FPWGRiverSegment Segment;
			int32 Count; double Length;
			if (!Grid.ReadRiverSegment(I,Segment) || !Grid.GetRiverPathInfo(I,Length,Count) || Count<1 ||
				Count>Library.Drainage->MaxWaterQueryPatches-Index.Patches.Num()) return false;
			const auto* River=Library.SelectRiver(Segment.NormalizedFlow);
			FPWGRiverSection Prev;
			if (!River || !Grid.SampleRiverSection(I,0,Prev)) return false;
			for (int32 K=1; K<=Count; ++K)
			{
				FPWGRiverSection S;
				if (!Grid.SampleRiverSection(I,double(K)/Count,S)) return false;
				Index.Add(*River,EPWGWaterBodyKind::River,FVector(Prev.LeftEdgeCm,Prev.WaterLevelCm),
					FVector(Prev.RightEdgeCm,Prev.WaterLevelCm),FVector(S.LeftEdgeCm,S.WaterLevelCm),FVector(S.RightEdgeCm,S.WaterLevelCm));
				Prev=S;
			}
		}
		return true;
	}

	const UPWGTravelBudgetProfile& Limits(const APWGTerrainManager& M)
	{
		return M.TravelBudgetProfile ? *M.TravelBudgetProfile : *GetDefault<UPWGTravelBudgetProfile>();
	}

	bool Valid(const UPWGTravelBudgetProfile& B)
	{
		return B.MaxPendingRequests>0 && B.MaxActiveRegions>0 && B.IndexCacheMiB>=0 &&
			B.MaxStepsPerTick>0 && B.RiverLinksPerStep>0 && B.ShoreRowsPerStep>0 && FMath::IsFinite(B.TickBudgetMs) && B.TickBudgetMs>0;
	}
}

TArray<uint8> APWGTerrainManager::CurrentTravelInputs() const
{
	// A fixed reference center makes this generation key independent of the active publication.
	auto Key=HydrologyWindowKey(FIntPoint::ZeroValue);
	if (Key.IsEmpty()) return Key;
	FMemoryWriter Ar(Key);
	Ar.Seek(Key.Num());
	auto State=MakeHydrologyState();
	Ar << State.WorldRevision << State.HydrologyRevision << State.HydrologyLibraryPath << State.ModifierLibraryPath;
	int32 PatchLimit=HydrologyLibrary->Drainage->MaxWaterQueryPatches;
	Ar << PatchLimit;
	auto Body=[&](const UPWGWaterDefinition* D)
	{
		FString Id=D ? D->WaterId.ToString() : FString();
		Ar << Id;
	};
	Body(HydrologyLibrary->Ocean);
	for (auto D : HydrologyLibrary->Rivers) Body(D);
	for (auto D : HydrologyLibrary->Lakes) Body(D);
	return Key;
}

void FPWGTravelScheduler::Invalidate()
{
	for (auto H : Handles) if (auto* Q=H.Get()) Q->MarkStale();
	for (auto& Pair : Jobs) Pair.Value.Grid->CancelGrid();
	Handles.Reset(); Pending.Reset(); Jobs.Reset(); Cache.Reset(); Inputs.Reset(); Excluded.Reset();
	Stats.CachedIndexBytes=0; Stats.ActiveRegions=0; Stats.PendingRequests=0;
}

void FPWGTravelScheduler::InvalidateAreas(TConstArrayView<FBox2D> Bounds)
{
	if (Bounds.IsEmpty()) return;
	Handles.RemoveAll([&](auto H)
	{
		auto* Q=H.Get();
		if (!Q || (Q->State!=EPWGGridState::Ready && Q->State!=EPWGGridState::Pending)) return true;
		for (int32 I=1; I<Q->Path.Num(); ++I)
		{
			const auto A=Q->Path[I-1], B=Q->Path[I], D=B-A;
			for (const auto& Area : Bounds)
			{
				if (!Area.bIsValid) continue;
				const auto Box=Area.ExpandBy(Q->HalfWidth);
				double Lo=0,Hi=1;
				for (int32 Axis=0; Axis<2; ++Axis)
				{
					if (D[Axis]==0)
					{
						if (A[Axis]<Box.Min[Axis] || A[Axis]>Box.Max[Axis]) { Hi=-1; break; }
						continue;
					}
					const double X=(Box.Min[Axis]-A[Axis])/D[Axis],Y=(Box.Max[Axis]-A[Axis])/D[Axis];
					Lo=FMath::Max(Lo,FMath::Min(X,Y)); Hi=FMath::Min(Hi,FMath::Max(X,Y));
				}
				if (Hi>=Lo) { Q->MarkStale(); return true; }
			}
		}
		return false;
	});
}

void FPWGTravelScheduler::Sync(APWGTerrainManager& M)
{
	auto NewInputs=M.CurrentTravelInputs();
	auto Links=M.CaptureHydrologyState().Settings.ExcludedRiverLinks;
	if (Inputs!=NewInputs || Excluded!=Links)
	{
		Invalidate();
		Inputs=MoveTemp(NewInputs); Excluded=MoveTemp(Links);
	}
	Trim(int64(FMath::Max(0,Limits(M).IndexCacheMiB))*1024*1024);
}

void FPWGTravelScheduler::Trim(int64 Limit)
{
	while (Stats.CachedIndexBytes>Limit && Cache.Num())
	{
		Stats.CachedIndexBytes-=Cache[0].Bytes;
		Cache.RemoveAt(0);
	}
}

void FPWGTravelScheduler::Prune(const UPWGTravelBudgetProfile& Budget)
{
	Pending.RemoveAll([](auto H){return !H.IsValid() || H->State!=EPWGGridState::Pending;});
	Handles.RemoveAll([](auto H){return !H.IsValid() || (H->State!=EPWGGridState::Pending && H->State!=EPWGGridState::Ready);});
	const int64 Limit=int64(FMath::Max(0,Budget.IndexCacheMiB))*1024*1024;
	for (auto It=Jobs.CreateIterator();It;++It)
	{
		const auto Owner=It.Key();
		if (Pending.ContainsByPredicate([&](auto H){return H->NextOwner()==Owner;})) continue;
		auto& Job=It.Value();
		if (Job.Ready)
		{
			const auto& I=*Job.Index;
			const int64 Bytes=sizeof(FCached)+sizeof(I)+I.Nodes.GetAllocatedSize()+I.Order.GetAllocatedSize()+I.Patches.GetAllocatedSize();
			if (Bytes<=Limit)
			{
				Trim(Limit-Bytes);
				Cache.Add({Owner,MoveTemp(Job.Index),Bytes}); Stats.CachedIndexBytes+=Bytes;
			}
		}
		Job.Grid->CancelGrid();
		It.RemoveCurrent();
	}
	Trim(Limit);
	Stats.PendingRequests=Pending.Num(); Stats.ActiveRegions=Jobs.Num();
}

bool FPWGTravelScheduler::Submit(APWGTerrainManager& M,UPWGTravelCorridor& Q,FString& Error)
{
	const auto& B=Limits(M);
	if (!Valid(B)) { Error=TEXT("Invalid travel budget profile."); return false; }
	Sync(M); Prune(B);
	if (Inputs.IsEmpty()) { Error=TEXT("Travel generation inputs unavailable."); return false; }
	if (Pending.Num()>=B.MaxPendingRequests) { Error=TEXT("Travel pending request limit reached."); return false; }
	Handles.Add(&Q); Pending.Add(&Q); Stats.PendingRequests=Pending.Num();
	if (!Ticking)
	{
		Ticking=true;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
			[Weak=TWeakObjectPtr<APWGTerrainManager>(&M),Service=M.TravelScheduler.ToWeakPtr()](float)
			{
				auto S=Service.Pin();
				auto* Mgr=Weak.Get();
				if (!S) return false;
				if (!Mgr || Mgr->IsActorBeingDestroyed()) { S->Invalidate(); return false; }
				return S->Pump(*Mgr);
			}));
	}
	return true;
}

bool FPWGTravelScheduler::Pump(APWGTerrainManager& M)
{
	Sync(M);
	const auto& B=Limits(M);
	if (!Valid(B)) { Invalidate(); Ticking=false; return false; }
	Prune(B);
	const double Deadline=FPlatformTime::Seconds()+B.TickBudgetMs*.001;
	for (int32 I=0; I<B.MaxStepsPerTick && Pending.Num(); ++I)
	{
		Cursor%=Pending.Num();
		auto* Q=Pending[Cursor].Get();
		++Cursor;
		Step(M,*Q,B);
		Prune(B);
		if (FPlatformTime::Seconds()>=Deadline) break;
	}
	Ticking=!Pending.IsEmpty();
	return Ticking;
}

void FPWGTravelScheduler::Step(APWGTerrainManager& M,UPWGTravelCorridor& Q,const UPWGTravelBudgetProfile& Budget)
{
	const auto Owner=Q.NextOwner();
	const int32 Hit=Cache.IndexOfByPredicate([&](const FCached& E){return E.Owner==Owner;});
	if (Hit!=INDEX_NONE)
	{
		auto Entry=MoveTemp(Cache[Hit]); Cache.RemoveAt(Hit); Cache.Add(MoveTemp(Entry));
		++Stats.CachedIndexHits;
		Q.AcceptOwner(M,*Cache.Last().Index);
		return;
	}
	auto* Job=Jobs.Find(Owner);
	if (!Job)
	{
		if (Jobs.Num()>=Budget.MaxActiveRegions) return;
		bool Retry=false; FString Error;
		auto* Grid=M.RequestHydrologyWindow(Owner,M.HydrologyLibrary->Generation->PrefetchRings,Error,&Retry);
		if (!Grid) { if (!Retry) Q.Fail(Error); return; }
		auto& Added=Jobs.Add(Owner);
		Added.Grid.Reset(Grid);
		Added.Index=MakeShared<FPWGWaterQueryIndex>();
		++Stats.RegionalBuilds;
		return;
	}
	if (Job->Ready)
	{
		if (Job->Deliveries++) ++Stats.SharedDeliveries;
		Q.AcceptOwner(M,*Job->Index);
		return;
	}
	auto& Grid=*Job->Grid.Get();
	if (Grid.GetGridState()==EPWGGridState::Pending) return;
	FPWGRiverNetworkSummary Network;
	if (Grid.GetGridState()==EPWGGridState::Ready && Grid.GetRiverNetworkSummary(Network))
	{
		if (Job->NextRiver<Network.SegmentCount)
		{
			const int32 End=Job->NextRiver+FMath::Min(Budget.RiverLinksPerStep,Network.SegmentCount-Job->NextRiver);
			if (AddRivers(Grid,*M.HydrologyLibrary,Excluded,Job->NextRiver,End,*Job->Index))
			{
				Job->NextRiver=End;
				return;
			}
		}
		else if (Job->NextRow<Grid.CellsPerRegion)
		{
			const int32 End=Job->NextRow+FMath::Min(Budget.ShoreRowsPerStep,Grid.CellsPerRegion-Job->NextRow);
			if (Job->Index->AddLakeAndCoast(Grid,*M.HydrologyLibrary,Job->NextRow,End))
			{
				Job->NextRow=End;
				return;
			}
		}
		else
		{
			Job->Index->Build(); Job->Ready=true; return;
		}
	}
	for (auto H : Pending)
		if (H->NextOwner()==Owner) H->Fail(TEXT("Regional water index unavailable or over budget."));
}

FPWGTravelStats APWGTerrainManager::GetTravelStats() const
{
	if (!TravelScheduler) return {};
	TravelScheduler->Prune(Limits(*this));
	return TravelScheduler->Stats;
}
void APWGTerrainManager::ClearTravelIndexCache()
{
	if (TravelScheduler) TravelScheduler->Trim(0);
}

void APWGTerrainManager::InvalidateTravelData()
{
	if (TravelScheduler) TravelScheduler->Invalidate();
}
void APWGTerrainManager::InvalidateTravelAreas(TConstArrayView<FBox2D> Bounds)
{
	if (TravelScheduler) TravelScheduler->InvalidateAreas(Bounds);
}
void APWGTerrainManager::StopTravelRequests()
{
	InvalidateTravelData(); TravelScheduler.Reset();
}
