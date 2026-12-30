// Developed by Neko Creative Technologies
#include "Hydrology/PWGBasins.h"
#include "Hydrology/PWGHydrologyLibrary.h"

namespace
{
	struct FFloodEntry
	{
		float Level;
		int32 Index;

		bool operator<(const FFloodEntry& Other) const
		{
			return Level==Other.Level ? Index<Other.Index : Level<Other.Level;
		}
	};
}

bool FPWGBasinSolver::Capture(const UPWGHydrologyLibrary& Library)
{
	Profiles.Reset();
	const auto* D = Library.Drainage.Get();
	Enabled = D && D->bComputeDrainage && D->bComputeBasins;
	if (!Enabled) return true;
	MinArea = D->MinimumLakeAreaM2;
	MinDepth = D->MinimumLakeDepthMeters;
	AllowClosed = D->bAllowClosedBasins;
	if (!FMath::IsFinite(MinArea) || MinArea<=0 || !FMath::IsFinite(MinDepth) || MinDepth<0) return false;
	for (const auto& L : Library.Lakes)
	{
		if (!L || L->WaterId.IsNone() || !FMath::IsFinite(L->MinimumElevationMeters) ||
			!FMath::IsFinite(L->MaximumDepthMeters) || L->MaximumDepthMeters<=0) return false;
		for (const auto& P : Profiles)
			if (P.Id==L->WaterId || P.Elevation==L->MinimumElevationMeters) return false;
		Profiles.Add(FProfile{L->MinimumElevationMeters,L->MaximumDepthMeters,L->WaterId,L->bAllowOutlets});
	}
	Profiles.Sort([](const FProfile& A,const FProfile& B){return A.Elevation<B.Elevation;});
	return true;
}

int64 FPWGBasinSolver::ExtraBytes(int32 N) const
{
	if (!Enabled) return 0;
	return int64(N)*N*(sizeof(FPWGBasinCell)+sizeof(FPWGBasin)+sizeof(FPWGDrainageCell)+
		3*sizeof(int32)+sizeof(uint8)) + (int64(N)+2)*(int64(N)+2)*sizeof(FFloodEntry);
}

bool FPWGBasinSolver::Solve(const FPWGDrainage& Routing, int32 N, double SpacingMeters,
	const TArray<FPWGHydrologySample>& Padded, FPWGBasinResult& Out, const TAtomic<bool>& Cancel) const
{
	Out = {};
	if (!Enabled) return true;
	if (N<1 || (int64(N)+2)*(int64(N)+2)!=Padded.Num() || Cancel.Load()) return false;
	const int32 Side=N+2, Count=N*N;
	const double Area=SpacingMeters*SpacingMeters;
	const FIntPoint Steps[]={{1,0},{0,1},{-1,0},{0,-1},{1,1},{-1,1},{-1,-1},{1,-1}};
	const int32 Directions=Routing.Diagonals ? 8 : 4;
	auto Inside=[N](FIntPoint P){return P.X>=0 && P.Y>=0 && P.X<N && P.Y<N;};
	auto Index=[N](FIntPoint P){return P.Y*N+P.X;};
	auto Coord=[N](int32 I){return FIntPoint(I%N,I/N);};
	auto Pad=[Side](FIntPoint P){return (P.Y+1)*Side+P.X+1;};
	auto Unpad=[Side](int32 I){return FIntPoint(I%Side-1,I/Side-1);};
	auto& Cells=Out.Cells;
	Cells.SetNum(Count);
	TArray<int32> Parent,Order,Queue;
	Parent.Init(INDEX_NONE,Count);
	Order.Reserve(Count);
	Queue.Reserve(Count);
	TArray<FFloodEntry> Heap;
	Heap.Reserve(Padded.Num());

	// Priority flood from the external ring. First discovery minimizes the highest
	// elevation on a path out. The parent precedes its child even on exact flats.
	for (int32 I=0; I<Padded.Num(); ++I)
	{
		if (!FMath::IsFinite(Padded[I].AltitudeMeters)) return false;
		if (!Inside(Unpad(I))) Heap.HeapPush(FFloodEntry{Padded[I].AltitudeMeters,I});
	}
	while (!Heap.IsEmpty())
	{
		if (Cancel.Load()) return false;
		FFloodEntry Entry;
		Heap.HeapPop(Entry,EAllowShrinking::No);
		const FIntPoint P=Unpad(Entry.Index);
		for (int32 D=0; D<Directions; ++D)
		{
			const FIntPoint Q=P+Steps[D];
			if (!Inside(Q)) continue;
			const int32 J=Index(Q);
			if (Parent[J]!=INDEX_NONE) continue;
			Parent[J]=Entry.Index;
			Order.Add(J);
			const float Ground=Padded[Pad(Q)].AltitudeMeters;
			const float Level=FMath::Max(Ground,Entry.Level);
			auto& C=Cells[J];
			C.bSeaConnected=Level<=0;
			C.SurfaceElevationMeters=FMath::Max(0.f,Level);
			C.DepthMeters=C.SurfaceElevationMeters-Ground;
			Heap.HeapPush(FFloodEntry{Level,Pad(Q)});
		}
	}

	// Join inundated cells at a common spill height. Route the component to
	// its first discovered escape so a lake has one stable downstream link.
	for (int32 Seed : Order)
	{
		if (Cancel.Load()) return false;
		auto& First=Cells[Seed];
		if (First.bSeaConnected || First.DepthMeters<=0 || First.BasinIndex!=INDEX_NONE) continue;
		First.BasinIndex=Out.Basins.Num();
		auto& B=Out.Basins.AddDefaulted_GetRef();
		B.SpillFrom=Coord(Seed);
		B.SpillTo=Unpad(Parent[Seed]);
		B.SpillElevationMeters=First.SurfaceElevationMeters;
		Queue.Reset();
		Queue.Add(Seed);
		for (int32 Head=0; Head<Queue.Num(); ++Head)
		{
			if (Cancel.Load()) return false;
			const int32 I=Queue[Head];
			const FIntPoint P=Coord(I);
			if (Cells[I].DepthMeters>B.MaxDepthMeters)
			{
				B.MaxDepthMeters=Cells[I].DepthMeters;
				B.DeepestCell=P;
			}
			B.CapacityM3+=Area*Cells[I].DepthMeters;
			B.bTouchesBoundary |= P.X==0 || P.Y==0 || P.X==N-1 || P.Y==N-1;
			for (int32 D=0; D<Directions; ++D)
			{
				const FIntPoint Q=P+Steps[D];
				if (!Inside(Q)) continue;
				const int32 J=Index(Q);
				auto& C=Cells[J];
				if (C.BasinIndex!=INDEX_NONE || C.DepthMeters<=0 || C.SurfaceElevationMeters!=B.SpillElevationMeters) continue;
				C.BasinIndex=First.BasinIndex;
				Parent[J]=Pad(P);
				Queue.Add(J);
			}
		}
		B.AreaM2=Queue.Num()*Area;
		if (Profiles.IsEmpty() || B.AreaM2<MinArea || B.MaxDepthMeters<MinDepth) continue;
		const FProfile* Profile=&Profiles[0];
		for (const auto& P : Profiles)
			if (P.Elevation<=B.SpillElevationMeters) Profile=&P;
		if (B.MaxDepthMeters>Profile->MaxDepth) continue;
		B.LakeId=Profile->Id;
		B.bClosed=AllowClosed && !Profile->Outlets;
		++Out.Lakes;
	}

	TArray<FPWGDrainageCell> Flow;
	Flow.SetNum(Count);
	const double Km2=Area*1.e-6;
	for (int32 I=0; I<Count; ++I)
	{
		if (Cancel.Load()) return false;
		const FIntPoint P=Coord(I);
		auto& C=Cells[I];
		auto& F=Flow[I];
		F.ContributingCells=1;
		F.RunoffKm2=Km2*Routing.Yield*FMath::Lerp(1.,double(Padded[Pad(P)].Precipitation),Routing.Influence);
		Out.Summary.GeneratedRunoffKm2+=F.RunoffKm2;
		if (C.bSeaConnected) continue;
		FIntPoint Target=Unpad(Parent[I]);
		if (C.BasinIndex!=INDEX_NONE)
		{
			const auto& B=Out.Basins[C.BasinIndex];
			if (B.bClosed && P==B.SpillFrom) continue;
		}
		else
		{
			// Prefer a real descent. Use the flood tree only to cross level ground.
			double Best=0;
			for (int32 D=0; D<Directions; ++D)
			{
				const FIntPoint Q=P+Steps[D];
				const float Height=Inside(Q) ? Cells[Index(Q)].SurfaceElevationMeters :
					FMath::Max(0.f,Padded[Pad(Q)].AltitudeMeters);
				const double Grade=(C.SurfaceElevationMeters-Height)/(SpacingMeters*(D<4 ? 1. : FMath::Sqrt(2.)));
				if (Grade>Best) { Best=Grade; Target=Q; }
			}
			F.DownhillGrade=float(Best);
		}
		F.DownstreamStep=Target-P;
		F.Path=Inside(Target) ? EPWGFlowPath::Internal : EPWGFlowPath::RegionExit;
	}
	TArray<uint8> Degree;
	Degree.SetNumUninitialized(Count);
	if (!Routing.Accumulate(N,Km2,Flow,Out.Summary,Queue,Degree,Cancel)) return false;
	for (int32 I=0; I<Count; ++I) Cells[I].Flow=Flow[I];
	return !Cancel.Load();
}
