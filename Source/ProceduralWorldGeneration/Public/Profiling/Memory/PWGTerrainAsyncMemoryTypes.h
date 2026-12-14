// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"

enum class ETerrainAsyncMemoryCategory : uint8
{
	VisualMeshWorkerInput,
	CollisionWorkerInput,

	NoiseResult,
	VisualMeshResult,
	CollisionResult,
	TextureUploadBuffer,

	Count
};

struct FTerrainAsyncMemoryStatistics
{
	uint64 CurrentBytes = 0;

	uint64 PeakBytes = 0;

	uint64 TotalRegisteredBytes = 0;

	uint64 ActivePayloads = 0;

	uint64 TotalRegisteredPayloads = 0;
};

struct FTerrainAsyncMemorySnapshot
{
	FTerrainAsyncMemoryStatistics Categories[
		static_cast<int32>(ETerrainAsyncMemoryCategory::Count)] = {};

	FTerrainAsyncMemoryStatistics Total;

	const FTerrainAsyncMemoryStatistics& GetStatistics(ETerrainAsyncMemoryCategory Category) const
	{
		const int32 Index = static_cast<int32>(Category);

		check(Index >= 0 && Index < static_cast<int32>(ETerrainAsyncMemoryCategory::Count));

		return Categories[Index];
	}
};