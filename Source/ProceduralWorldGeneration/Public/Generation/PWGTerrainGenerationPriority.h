// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Terrain/Streaming/PWGTerrainStreamingPriority.h"

struct PROCEDURALWORLDGENERATION_API FTerrainGenerationPriority
{
	ETerrainStreamingPriority Priority = ETerrainStreamingPriority::Low;

	double DistanceSquared = TNumericLimits<double>::Max();

	FTerrainGenerationPriority() = default;

	FTerrainGenerationPriority(ETerrainStreamingPriority InPriority, double InDistanceSquared)
		: Priority(InPriority),
		  DistanceSquared(InDistanceSquared)
	{
	}

	bool IsHigherPriorityThan(const FTerrainGenerationPriority& Other) const
	{
		if (Priority != Other.Priority)
		{
			return static_cast<uint8>(Priority) > static_cast<uint8>(Other.Priority);
		}

		return DistanceSquared < Other.DistanceSquared;
	}
};