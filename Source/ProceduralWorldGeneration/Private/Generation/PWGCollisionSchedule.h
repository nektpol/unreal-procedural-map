// Developed by Neko Creative Technologies
#pragma once
#include "Generation/PWGTerrainGenerationPriority.h"

struct FPWGCollisionRank
{
	FTerrainGenerationPriority Source;
	uint64 Queued = 0;
	FIntPoint Coord = FIntPoint::ZeroValue;

	bool Before(const FPWGCollisionRank& Other, uint64 Frame, int32 Promotion) const
	{
		if (Promotion > 0)
		{
			const bool Aged = Frame - Queued >= static_cast<uint64>(Promotion);
			const bool OtherAged = Frame - Other.Queued >= static_cast<uint64>(Promotion);
			if (Aged != OtherAged) return Aged;
			if (Aged && Queued != Other.Queued) return Queued < Other.Queued;
		}
		if (Source.IsHigherPriorityThan(Other.Source)) return true;
		if (Other.Source.IsHigherPriorityThan(Source)) return false;
		if (Queued != Other.Queued) return Queued < Other.Queued;
		return Coord.X != Other.Coord.X ? Coord.X < Other.Coord.X : Coord.Y < Other.Coord.Y;
	}

	static bool CanRun(int32 Done, int32 Limit, double Spent, float Budget)
	{
		return Done == 0 || (Done < FMath::Max(1, Limit) && (Budget <= 0 || Spent < Budget));
	}
};
