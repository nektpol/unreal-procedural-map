// Developed by Neko Creative Technologies
#include "Hydrology/PWGDrainage.h"
#include "Hydrology/PWGBasins.h"
#include "Hydrology/PWGHydrologyLibrary.h"

bool FPWGDrainage::Capture(const UPWGHydrologyDrainage* D)
{
	Enabled = D && D->bComputeDrainage;
	if (!Enabled) return true;
	Diagonals = D->bAllowDiagonalFlow;
	RouteFlats = D->bRouteFlats;
	Influence = D->RainfallInfluence;
	Yield = double(D->RunoffCoefficient)*(1.-D->Evaporation);
	Density = D->RiverDensity;
	MinArea = D->MinimumCatchmentKm2;
	return Influence >= 0 && Influence <= 1 && D->Evaporation >= 0 && D->Evaporation <= 1 &&
		D->RunoffCoefficient >= 0 && D->RunoffCoefficient <= 1 &&
		FMath::IsFinite(Density) && Density > 0 && FMath::IsFinite(MinArea) && MinArea > 0;
}

int64 FPWGDrainage::ExtraBytes(int32 N) const
{
	if (!Enabled) return 0;
	const int64 Count = int64(N)*N;
	return Count*(sizeof(FPWGDrainageCell)+sizeof(int32)+sizeof(uint8)) +
		(int64(N)+2)*(int64(N)+2)*sizeof(FPWGHydrologySample);
}

bool FPWGDrainage::Build(const FPWGHydrologyLayout& Layout, const FPWGBiomePreview& Source, FIntPoint Region,
	const TArray<FPWGHydrologySample>& Nodes, TArray<FPWGDrainageCell>& Cells,
	const FPWGBasinSolver& Solver, FPWGBasinResult& Basins,
	FPWGDrainageSummary& Summary, const TAtomic<bool>& Cancel) const
{
	if (!Enabled) return true;
	const int32 N = Layout.Cells;
	// Shared north/east sample edges already provide two sides of the halo.
	TArray<FPWGHydrologySample> Padded;
	Padded.Reserve((N+2)*(N+2));
	for (int32 Y=-1; Y<=N; ++Y)
	{
		if (Cancel.Load()) return false;
		for (int32 X=-1; X<=N; ++X)
		{
			if (X>=0 && Y>=0) Padded.Add(Nodes[Y*(N+1)+X]);
			else if (!Layout.Sample(Source,Layout.Position(Region,X,Y),Padded.AddDefaulted_GetRef())) return false;
		}
	}
	return Solve(N,Layout.SpacingCm*.01,Padded,Cells,Summary,Cancel) &&
		Solver.Solve(*this,N,Layout.SpacingCm*.01,Padded,Basins,Cancel);
}

bool FPWGDrainage::Solve(int32 N, double SpacingMeters, const TArray<FPWGHydrologySample>& Padded,
	TArray<FPWGDrainageCell>& Cells, FPWGDrainageSummary& Summary, const TAtomic<bool>& Cancel) const
{
	Cells.Reset();
	Summary = {};
	if (N<1 || (int64(N)+2)*(int64(N)+2)!=Padded.Num() || !FMath::IsFinite(SpacingMeters) ||
		SpacingMeters<=0 || Cancel.Load()) return false;
	// Stable tie order, cardinal directions first. Positive Y points north.
	const FIntPoint Steps[] = {{1,0},{0,1},{-1,0},{0,-1},{1,1},{-1,1},{-1,-1},{1,-1}};
	const int32 Directions = Diagonals ? 8 : 4;
	const int32 Count = N*N;
	const double Area = FMath::Square(SpacingMeters*.001);
	auto At = [&](int32 X,int32 Y) -> const FPWGHydrologySample& { return Padded[(Y+1)*(N+2)+X+1]; };
	auto Inside = [N](int32 X,int32 Y) { return X>=0 && X<N && Y>=0 && Y<N; };
	Cells.SetNum(Count);
	TArray<int32> Queue;
	Queue.Reserve(Count);
	TArray<uint8> Degree;
	Degree.SetNumZeroed(Count);
	for (int32 I=0; I<Count; ++I)
	{
		const int32 X=I%N, Y=I/N;
		if (X==0 && Cancel.Load()) return false;
		const auto& S = At(X,Y);
		if (!FMath::IsFinite(S.AltitudeMeters) || !(S.Precipitation>=0 && S.Precipitation<=1)) return false;
		auto& C = Cells[I];
		C.ContributingCells = 1;
		C.RunoffKm2 = Area*Yield*FMath::Lerp(1.,double(S.Precipitation),Influence);
		Summary.GeneratedRunoffKm2 += C.RunoffKm2;
		double Best = 0;
		for (int32 D=0; D<Directions; ++D)
		{
			const int32 U=X+Steps[D].X, V=Y+Steps[D].Y;
			const double Drop = double(S.AltitudeMeters)-At(U,V).AltitudeMeters;
			const double Grade = Drop/(SpacingMeters*(D<4 ? 1. : FMath::Sqrt(2.)));
			if (Grade<=Best) continue;
			Best = Grade;
			C.DownhillGrade = float(Grade);
			C.DownstreamStep = Steps[D];
			C.Path = Inside(U,V) ? EPWGFlowPath::Internal : EPWGFlowPath::RegionExit;
		}
		if (Best>0) { Degree[I]=1; Queue.Add(I); }
	}

	if (RouteFlats)
	{
		// Breadth first from real drops. Each level step points to a previously visited cell.
		// Unreachable flats drain to one deterministic local sink until spill analysis.
		int32 Head = 0;
		for (int32 Seed=-1; Seed<Count; ++Seed)
		{
			if (Seed>=0)
			{
				if (Degree[Seed]) continue;
				Degree[Seed]=1;
				Queue.Add(Seed);
			}
			while (Head<Queue.Num())
			{
				if (Cancel.Load()) return false;
				const int32 I=Queue[Head++], X=I%N, Y=I/N;
				for (int32 D=0; D<Directions; ++D)
				{
					const int32 U=X+Steps[D].X, V=Y+Steps[D].Y;
					if (!Inside(U,V)) continue;
					const int32 J=V*N+U;
					if (Degree[J] || At(U,V).AltitudeMeters!=At(X,Y).AltitudeMeters) continue;
					Degree[J]=1;
					Cells[J].Path=EPWGFlowPath::Internal;
					Cells[J].DownstreamStep=FIntPoint(X-U,Y-V);
					Queue.Add(J);
				}
			}
		}
	}

	return Accumulate(N,Area,Cells,Summary,Queue,Degree,Cancel);
}

bool FPWGDrainage::Accumulate(int32 N, double Area, TArray<FPWGDrainageCell>& Cells, FPWGDrainageSummary& Summary,
	TArray<int32>& Queue, TArray<uint8>& Degree, const TAtomic<bool>& Cancel) const
{
	const int32 Count = N*N;
	// Reuse the flat traversal buffers for topological accumulation and reverse outlet labelling.
	Queue.Reset();
	FMemory::Memzero(Degree.GetData(),Count);
	auto Next = [&](int32 I) { return I+Cells[I].DownstreamStep.X+N*Cells[I].DownstreamStep.Y; };
	for (int32 I=0; I<Count; ++I)
		if (Cells[I].Path==EPWGFlowPath::Internal) ++Degree[Next(I)];
	for (int32 I=0; I<Count; ++I)
		if (!Degree[I]) Queue.Add(I);
	for (int32 Head=0; Head<Queue.Num(); ++Head)
	{
		if (Cancel.Load()) return false;
		const int32 I=Queue[Head];
		auto& C=Cells[I];
		C.CatchmentKm2=C.ContributingCells*Area;
		C.bPotentialChannel=C.RunoffKm2*Density>=MinArea;
		if (C.bPotentialChannel) ++Summary.PotentialChannelCells;
		if (C.Path==EPWGFlowPath::Internal)
		{
			const int32 J=Next(I);
			Cells[J].ContributingCells+=C.ContributingCells;
			Cells[J].RunoffKm2+=C.RunoffKm2;
			if (--Degree[J]==0) Queue.Add(J);
		}
		else if (C.Path==EPWGFlowPath::RegionExit)
		{
			++Summary.ExitCount;
			Summary.ExitRunoffKm2+=C.RunoffKm2;
		}
		else
		{
			++Summary.SinkCount;
			Summary.SinkRunoffKm2+=C.RunoffKm2;
		}
	}
	if (Queue.Num()!=Count) return false;
	for (int32 K=Count-1; K>=0; --K)
	{
		const int32 I=Queue[K];
		Cells[I].WatershedOutlet = Cells[I].Path==EPWGFlowPath::Internal ?
			Cells[Next(I)].WatershedOutlet : FIntPoint(I%N,I/N);
	}
	return !Cancel.Load();
}
