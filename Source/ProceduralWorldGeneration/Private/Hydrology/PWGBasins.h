// Developed by Neko Creative Technologies
#pragma once
#include "Hydrology/PWGDrainage.h"

class UPWGHydrologyLibrary;

struct FPWGBasinResult
{
	TArray<FPWGBasinCell> Cells;
	TArray<FPWGBasin> Basins;
	FPWGDrainageSummary Summary;
	int32 Lakes = 0;
};

struct FPWGBasinSolver
{
	struct FProfile
	{
		float Elevation;
		float MaxDepth;
		FName Id;
		bool Outlets;
	};
	TArray<FProfile> Profiles;
	bool Enabled = false;
	bool AllowClosed = false;
	double MinArea = 0;
	float MinDepth = 0;

	bool Capture(const UPWGHydrologyLibrary& Library);
	int64 ExtraBytes(int32 N) const;
	bool Solve(const FPWGDrainage& Routing, int32 N, double SpacingMeters,
		const TArray<FPWGHydrologySample>& Padded, FPWGBasinResult& Out, const TAtomic<bool>& Cancel) const;
};
