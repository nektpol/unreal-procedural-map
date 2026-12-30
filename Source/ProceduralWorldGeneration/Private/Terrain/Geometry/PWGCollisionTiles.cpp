// Developed by Neko Creative Technologies
#include "Terrain/Geometry/PWGTerrainMeshData.h"

bool FPWGCollisionTile::Matches(const FProcMeshSection& Section) const
{
	if (!Section.bEnableCollision || Section.ProcVertexBuffer.Num() != Vertices.Num() ||
		Section.ProcIndexBuffer.Num() != Indices.Num()) return false;
	for (int32 I = 0; I < Vertices.Num(); ++I)
		if (Section.ProcVertexBuffer[I].Position != Vertices[I]) return false;
	for (int32 I = 0; I < Indices.Num(); ++I)
		if (Section.ProcIndexBuffer[I] != static_cast<uint32>(Indices[I])) return false;
	return true;
}

void FTerrainMeshData::PartitionCollision(int32 Axis)
{
	CollisionTiles.Reset();
	if (Axis <= 1 || LevelOfDetail != 0 || Triangles.IsEmpty() || UVs.Num() != Vertices.Num()) return;
	Axis = FMath::Min(Axis, 8);
	CollisionTiles.SetNum(Axis * Axis);
	// Assign each original face once, including the stitched outer ring. UV0 is
	// normalized chunk space. Heights cannot change a face's owner.
	auto Bin = [Axis](double Sum) { return FMath::Clamp(FMath::FloorToInt(Sum * Axis / 3.), 0, Axis-1); };
	for (int32 I = 0; I < Triangles.Num(); I += 3)
	{
		const auto Sum = UVs[Triangles[I]] + UVs[Triangles[I+1]] + UVs[Triangles[I+2]];
		CollisionTiles[Bin(Sum.X) + Axis * Bin(Sum.Y)].Indices.Append(Triangles.GetData()+I, 3);
	}
	TArray<int32> Local;
	Local.Init(INDEX_NONE, Vertices.Num());
	TArray<int32> Used;
	for (auto& Tile : CollisionTiles)
	{
		if (Tile.Indices.IsEmpty())
		{
			// A tiny grid cannot support this many tiles. Keep the whole mesh.
			CollisionTiles.Reset();
			return;
		}
		for (int32& Index : Tile.Indices)
		{
			int32& Mapped = Local[Index];
			if (Mapped == INDEX_NONE)
			{
				Used.Add(Index);
				Mapped = Tile.Vertices.Add(Vertices[Index]);
			}
			Index = Mapped;
		}
		for (int32 Index : Used) Local[Index] = INDEX_NONE;
		Used.Reset();
	}
}
