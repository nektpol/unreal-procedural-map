// Developed by Neko Creative Technologies
#pragma once
#include "Hydrology/PWGBasins.h"

struct FPWGRiverNetwork
{
	TArray<FPWGRiverSegment> Segments;
	FPWGRiverNetworkSummary Summary;
	bool Available = false;
};

struct FPWGRiverSolver
{
	struct FProfile
	{
		float Minimum;
		FName Id;
	};
	TArray<FProfile> Profiles;
	bool Enabled = false;
	double MinimumLength = 0;
	double FullFlow = 0;

	bool Capture(const UPWGHydrologyLibrary& Library);
	int64 ExtraBytes(int32 N) const;
	bool Solve(int32 N, double SpacingMeters, const FPWGBasinResult& Basins,
		FPWGRiverNetwork& Out, const TAtomic<bool>& Cancel) const;
};
