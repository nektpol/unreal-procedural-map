// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Profiling/Memory/PWGTerrainAsyncMemoryTypes.h"

struct PROCEDURALWORLDGENERATION_API FTerrainMeshMemoryData
{
	uint64 VertexCount = 0;

	uint64 IndexCount = 0;

	uint64 VertexBufferBytes = 0;

	uint64 IndexBufferBytes = 0;

	int32 SectionCount = 0;

	uint64 GetTriangleCount() const;

	uint64 GetAllocatedBytes() const;

	void Accumulate(const FTerrainMeshMemoryData& Other);
};

struct PROCEDURALWORLDGENERATION_API FTerrainChunkMemoryData
{
	uint64 NoiseValuesBytes = 0;

	uint64 NoiseColorsBytes = 0;

	uint64 CachedMeshDataBytes = 0;

	uint64 EstimatedTextureBytes = 0;

	int32 TextureCount = 0;

	FTerrainMeshMemoryData VisualMesh;

	FTerrainMeshMemoryData CollisionMesh;

	uint64 GetNoiseAllocatedBytes() const;

	uint64 GetMeasuredAllocatedBytes() const;

	void Accumulate(const FTerrainChunkMemoryData& Other);
};

struct PROCEDURALWORLDGENERATION_API FTerrainMemorySnapshot
{
	double TimestampSeconds = 0.0;

	int32 AssignedChunkCount = 0;

	int32 PooledChunkCount = 0;

	FTerrainChunkMemoryData AssignedChunks;
	FTerrainChunkMemoryData PooledChunks;
	FTerrainAsyncMemorySnapshot AsyncMemory;

	uint64 ManagerContainerBytes = 0;
	uint64 SchedulerContainerBytes = 0;
	uint64 ProfilerAllocatedBytes = 0;

	uint64 GetAssignedChunkBytes() const;
	uint64 GetPooledChunkBytes() const;
	uint64 GetTotalNoiseBytes() const;
	uint64 GetTotalVisualMeshBytes() const;
	uint64 GetTotalCollisionMeshBytes() const;
	uint64 GetTotalEstimatedTextureBytes() const;
	uint64 GetTotalMeasuredBytes() const;
	
	uint64 GetTotalAsyncBytes() const;
	uint64 GetPeakAsyncBytes() const;
	uint64 GetTotalResidentMeasuredBytes() const;

	void Reset();
};