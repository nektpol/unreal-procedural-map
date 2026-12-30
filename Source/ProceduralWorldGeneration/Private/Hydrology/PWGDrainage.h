// Developed by Neko Creative Technologies
#pragma once
#include "Hydrology/PWGHydrologyGrid.h"
struct FPWGBasinSolver;
struct FPWGBasinResult;

class UPWGHydrologyDrainage;

struct FPWGDrainage
{
	bool Enabled = false;
	bool Diagonals = true;
	bool RouteFlats = true;
	double Influence = 0;
	double Yield = 0;
	double Density = 0;
	double MinArea = 0;

	bool Accumulate(int32 N, double Area, TArray<FPWGDrainageCell>& Cells, FPWGDrainageSummary& Summary,
		TArray<int32>& Queue, TArray<uint8>& Degree, const TAtomic<bool>& Cancel) const;
	bool Capture(const UPWGHydrologyDrainage* Settings);
	int64 ExtraBytes(int32 N) const;
	bool Build(const FPWGHydrologyLayout& Layout, const FPWGBiomePreview& Source, FIntPoint Region,
		const TArray<FPWGHydrologySample>& Nodes, TArray<FPWGDrainageCell>& Cells,
		const FPWGBasinSolver& Solver, FPWGBasinResult& Basins,
		FPWGDrainageSummary& Summary, const TAtomic<bool>& Cancel) const;
	bool Solve(int32 N, double SpacingMeters, const TArray<FPWGHydrologySample>& Padded,
		TArray<FPWGDrainageCell>& Cells, FPWGDrainageSummary& Summary, const TAtomic<bool>& Cancel) const;
};
