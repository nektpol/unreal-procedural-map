// Developed by Neko Creative Technologies

#include "Profiling/Memory/PWGTerrainMemoryTypes.h"

uint64 FTerrainMeshMemoryData::GetTriangleCount() const
{
	return IndexCount / 3;
}

uint64 FTerrainMeshMemoryData::GetAllocatedBytes() const
{
	return VertexBufferBytes + IndexBufferBytes;
}

void FTerrainMeshMemoryData::Accumulate(const FTerrainMeshMemoryData& Other)
{
	VertexCount += Other.VertexCount;
	IndexCount += Other.IndexCount;

	VertexBufferBytes += Other.VertexBufferBytes;
	IndexBufferBytes += Other.IndexBufferBytes;

	SectionCount += Other.SectionCount;
}

uint64 FTerrainChunkMemoryData::GetNoiseAllocatedBytes() const
{
	return NoiseValuesBytes + NoiseColorsBytes;
}

uint64 FTerrainChunkMemoryData::GetMeasuredAllocatedBytes() const
{
	return GetNoiseAllocatedBytes()
		+ CachedMeshDataBytes
		+ VisualMesh.GetAllocatedBytes()
		+ CollisionMesh.GetAllocatedBytes();
}

void FTerrainChunkMemoryData::Accumulate(const FTerrainChunkMemoryData& Other)
{
	NoiseValuesBytes += Other.NoiseValuesBytes;
	NoiseColorsBytes += Other.NoiseColorsBytes;

	CachedMeshDataBytes += Other.CachedMeshDataBytes;

	EstimatedTextureBytes += Other.EstimatedTextureBytes;
	TextureCount += Other.TextureCount;

	VisualMesh.Accumulate(Other.VisualMesh);
	CollisionMesh.Accumulate(Other.CollisionMesh);
}

uint64 FTerrainMemorySnapshot::GetAssignedChunkBytes() const
{
	return AssignedChunks.GetMeasuredAllocatedBytes();
}

uint64 FTerrainMemorySnapshot::GetPooledChunkBytes() const
{
	return PooledChunks.GetMeasuredAllocatedBytes();
}

uint64 FTerrainMemorySnapshot::GetTotalNoiseBytes() const
{
	return AssignedChunks.GetNoiseAllocatedBytes()
		+ PooledChunks.GetNoiseAllocatedBytes();
}

uint64 FTerrainMemorySnapshot::GetTotalVisualMeshBytes() const
{
	return AssignedChunks.VisualMesh.GetAllocatedBytes()
		+ PooledChunks.VisualMesh.GetAllocatedBytes();
}

uint64 FTerrainMemorySnapshot::GetTotalCollisionMeshBytes() const
{
	return AssignedChunks.CollisionMesh.GetAllocatedBytes()
		+ PooledChunks.CollisionMesh.GetAllocatedBytes();
}

uint64 FTerrainMemorySnapshot::GetTotalEstimatedTextureBytes() const
{
	return AssignedChunks.EstimatedTextureBytes
		+ PooledChunks.EstimatedTextureBytes;
}

uint64 FTerrainMemorySnapshot::GetTotalMeasuredBytes() const
{
	return GetTotalResidentMeasuredBytes()
		+ GetTotalAsyncBytes();
}

void FTerrainMemorySnapshot::Reset()
{
	*this = FTerrainMemorySnapshot();
}

uint64 FTerrainMemorySnapshot::GetTotalAsyncBytes() const
{
	return AsyncMemory.Total.CurrentBytes;
}

uint64 FTerrainMemorySnapshot::GetPeakAsyncBytes() const
{
	return AsyncMemory.Total.PeakBytes;
}

uint64 FTerrainMemorySnapshot::GetTotalResidentMeasuredBytes() const
{
	return GetAssignedChunkBytes()
		+ GetPooledChunkBytes()
		+ ManagerContainerBytes
		+ SchedulerContainerBytes
		+ ProfilerAllocatedBytes;
}