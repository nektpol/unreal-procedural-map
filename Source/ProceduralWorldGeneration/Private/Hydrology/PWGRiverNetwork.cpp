// Developed by Neko Creative Technologies
#include "Hydrology/PWGRiverNetwork.h"
#include "Hydrology/PWGHydrologyLibrary.h"

bool FPWGRiverSolver::Capture(const UPWGHydrologyLibrary& Library)
{
	Profiles.Reset();
	const auto* D=Library.Drainage.Get();
	Enabled=D && D->bComputeDrainage && D->bComputeBasins && D->bComputeRiverNetwork && !Library.Rivers.IsEmpty();
	if (!Enabled) return true;
	MinimumLength=D->MinimumRiverLengthMeters;
	FullFlow=D->FullFlowRunoffKm2;
	if (!FMath::IsFinite(MinimumLength) || MinimumLength<0 || !FMath::IsFinite(FullFlow) || FullFlow<=0) return false;
	for (const auto& R : Library.Rivers)
	{
		if (!R || R->WaterId.IsNone() || !(R->MinimumFlow>=0 && R->MinimumFlow<=1)) return false;
		for (const auto& P : Profiles)
			if (P.Id==R->WaterId || P.Minimum==R->MinimumFlow) return false;
		Profiles.Add(FProfile{R->MinimumFlow,R->WaterId});
	}
	Profiles.Sort([](const FProfile& A,const FProfile& B){return A.Minimum<B.Minimum;});
	return Profiles[0].Minimum==0;
}

int64 FPWGRiverSolver::ExtraBytes(int32 N) const
{
	return Enabled ? int64(N)*N*(sizeof(FPWGRiverSegment)+2*sizeof(int32)+sizeof(double)+sizeof(uint8)) : 0;
}

bool FPWGRiverSolver::Solve(int32 N, double SpacingMeters, const FPWGBasinResult& Basins,
	FPWGRiverNetwork& Out, const TAtomic<bool>& Cancel) const
{
	Out={};
	if (!Enabled) return true;
	const auto& Cells=Basins.Cells;
	if (N<1 || int64(N)*N!=Cells.Num() || Cancel.Load()) return false;
	auto Coord=[N](int32 I){return FIntPoint(I%N,I/N);};
	auto Lake=[&](int32 I)
	{
		const int32 B=Cells[I].BasinIndex;
		return B!=INDEX_NONE && !Basins.Basins[B].LakeId.IsNone() ? B : INDEX_NONE;
	};
	auto Next=[&](int32 I) -> int32
	{
		const auto& F=Cells[I].Flow;
		if (F.Path!=EPWGFlowPath::Internal) return INDEX_NONE;
		return I+F.DownstreamStep.X+N*F.DownstreamStep.Y;
	};
	auto StepLength=[&](int32 I)
	{
		const FIntPoint Step=Cells[I].Flow.DownstreamStep;
		return SpacingMeters*(Step.X && Step.Y ? FMath::Sqrt(2.) : 1.);
	};
	TArray<int32> Order,Indices;
	Order.Reserve(Cells.Num());
	Indices.Init(INDEX_NONE,Cells.Num());
	for (int32 I=0; I<Cells.Num(); ++I)
	{
		if (Cancel.Load()) return false;
		const auto& C=Cells[I];
		if (!C.Flow.bPotentialChannel || C.bSeaConnected || C.Flow.Path==EPWGFlowPath::Sink) continue;
		const int32 B=Lake(I);
		if (B!=INDEX_NONE && (Basins.Basins[B].bClosed || Basins.Basins[B].SpillFrom!=Coord(I))) continue;
		Order.Add(I);
	}

	// Contributing cell counts strictly increase downstream. Accumulate remaining
	// length once per cell, stopping at shorelines even if the spill is adjacent.
	Order.Sort([&](int32 A,int32 B)
	{
		const int32 X=Cells[A].Flow.ContributingCells, Y=Cells[B].Flow.ContributingCells;
		return X==Y ? A<B : X>Y;
	});
	TArray<double> Distance;
	TArray<uint8> Keep;
	Distance.SetNumZeroed(Cells.Num());
	Keep.SetNumZeroed(Cells.Num());
	for (int32 I : Order)
	{
		if (Cancel.Load()) return false;
		const int32 J=Next(I);
		Distance[I]=StepLength(I);
		if (J!=INDEX_NONE && !Cells[J].bSeaConnected && Lake(J)==INDEX_NONE)
		{
			if (Distance[J]<=0) return false;
			Distance[I]+=Distance[J];
		}
	}
	// A qualifying upstream path retains its entire tail, including short reaches
	// after a confluence. Short tributaries cannot create isolated downstream stubs.
	for (int32 K=Order.Num()-1; K>=0; --K)
	{
		const int32 I=Order[K];
		if (!Keep[I] && Distance[I]<MinimumLength) continue;
		Keep[I]=1;
		const int32 J=Next(I);
		if (J!=INDEX_NONE && !Cells[J].bSeaConnected && Lake(J)==INDEX_NONE) Keep[J]=1;
	}
	auto& S=Out.Summary;
	for (int32 I=0; I<Cells.Num(); ++I)
		if (Keep[I]) Indices[I]=S.SegmentCount++;
	Out.Segments.SetNum(S.SegmentCount);
	for (int32 I : Order)
	{
		if (Cancel.Load()) return false;
		if (!Keep[I]) continue;
		auto& E=Out.Segments[Indices[I]];
		const auto& Flow=Cells[I].Flow;
		E.FromCell=Coord(I);
		E.ToCell=E.FromCell+Flow.DownstreamStep;
		E.OutletBasinIndex=Lake(I);
		if (E.OutletBasinIndex!=INDEX_NONE) ++S.LakeOutletCount;
		E.DistanceToMouthMeters=Distance[I];
		E.RunoffKm2=Flow.RunoffKm2;
		E.NormalizedFlow=float(FMath::Min(1.,Flow.RunoffKm2/FullFlow));
		for (const auto& P : Profiles)
			if (E.NormalizedFlow>=P.Minimum) E.RiverId=P.Id;
		S.TotalLengthMeters+=StepLength(I);
		const int32 J=Next(I);
		if (J==INDEX_NONE)
		{
			E.EndType=EPWGRiverEnd::RegionExit;
			++S.RegionExitCount;
		}
		else if (Cells[J].bSeaConnected)
		{
			E.EndType=EPWGRiverEnd::Sea;
			++S.SeaMouthCount;
		}
		else if (Lake(J)!=INDEX_NONE)
		{
			E.EndType=EPWGRiverEnd::Lake;
			E.MouthBasinIndex=Lake(J);
			++S.LakeMouthCount;
		}
		else
		{
			E.DownstreamIndex=Indices[J];
			if (E.DownstreamIndex==INDEX_NONE) return false;
			++Out.Segments[E.DownstreamIndex].UpstreamCount;
		}
	}
	for (const auto& E : Out.Segments)
	{
		if (!E.UpstreamCount) ++S.SourceCount;
		if (E.UpstreamCount>1) ++S.ConfluenceCount;
	}
	Out.Available=true;
	return !Cancel.Load();
}
