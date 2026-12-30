// Developed by Neko Creative Technologies

#include "Terrain/Geometry/PWGTerrainMeshData.h"
#include "Biomes/PWGBiomeSampler.h"

#include "PWGLogCategories.h"
#include "Curves/CurveFloat.h"
#include "Terrain/Surface/PWGTerrainHeightEvaluator.h"
#include "NoiseMap/PWGNoiseMap.h"

FTerrainMeshData::FTerrainMeshData(const FNoiseMap& NoiseMap, const float CellSize, const float HeightMultiplier, 
	const FRichCurve& InHeightCurve,const int32 InLevelOfDetail)
{
	GenerateMeshData(NoiseMap, CellSize, HeightMultiplier, InHeightCurve, InLevelOfDetail);
}



void FTerrainMeshData::GenerateMeshData(const FNoiseMap& NoiseMap, const float CellSize, const float HeightMultiplier, 
	const FRichCurve& InHeightCurve, const int32 InLevelOfDetail)
{
	CollisionTiles.Reset();
	SurfaceGrid = {};
	Vertices.Reset();
	Triangles.Reset();
	UVs.Reset();
	Normals.Reset();
	Tangents.Reset();
	VertexColors.Reset();
	BiomeUVs.Reset();
	BiomeUVs2.Reset();

	const int32 Width = NoiseMap.GetWidth();
	const int32 Height = NoiseMap.GetHeight();

	if (!NoiseMap.IsValid() || Width < 2 || Height < 2 || CellSize <= 0.f || !FMath::IsFinite(CellSize) || !FMath::IsFinite(HeightMultiplier))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("FTerrainMeshData::GenerateMeshData - Invalid parameters"));
		return;
	}

	HeightCurve = InHeightCurve;
	LevelOfDetail = FMath::Clamp(InLevelOfDetail, 0, 6);

	const int32 Increment = GetMeshSimplificationIncrement();

	const int32 MaxX = Width - 1;
	const int32 MaxY = Height - 1;

	if (MaxX % Increment != 0 || MaxY % Increment != 0 || MaxX <= Increment * 2 || MaxY <= Increment * 2)
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("FTerrainMeshData::GenerateMeshData - Incompatible mesh dimensions"));
		return;
	}

	const int32 InteriorWidth = MaxX / Increment - 1;
	const int32 InteriorHeight = MaxY / Increment - 1;

	const int64 InteriorVertexCount = static_cast<int64>(InteriorWidth) * InteriorHeight;
	const int64 BoundaryVertexCount = 2LL * (static_cast<int64>(MaxX) + MaxY);
	const int64 TotalVertexCount = InteriorVertexCount + BoundaryVertexCount;
	const int64 TotalTriangleCount = 2LL * TotalVertexCount - BoundaryVertexCount - 2;

	if (TotalVertexCount > MAX_int32 || TotalTriangleCount > MAX_int32 / 3)
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("FTerrainMeshData::GenerateMeshData - Mesh exceeds array limits"));
		return;
	}

	Vertices.Reserve(static_cast<int32>(TotalVertexCount));
	UVs.Reserve(static_cast<int32>(TotalVertexCount));
	Triangles.Reserve(static_cast<int32>(TotalTriangleCount * 3));
	Normals.Reserve(static_cast<int32>(TotalVertexCount));
	Tangents.Reserve(static_cast<int32>(TotalVertexCount));

	// Generate interior vertices
	for (int32 Y = Increment; Y < MaxY; Y += Increment)
	{
		for (int32 X = Increment; X < MaxX; X += Increment)
		{
			AddVertex(NoiseMap, X, Y, CellSize, HeightMultiplier);
		}
	}

	// Generate interior triangles
	for (int32 Y = 0; Y < InteriorHeight - 1; Y++)
	{
		for (int32 X = 0; X < InteriorWidth - 1; X++)
		{
			const int32 Index = Y * InteriorWidth + X;

			AddTriangle(Index, Index + 1, Index + InteriorWidth);
			AddTriangle(Index + InteriorWidth, Index + 1, Index + InteriorWidth + 1);
		}
	}

	// Generate the outer boundary clockwise
	TArray<int32> Boundary;
	Boundary.Reserve(static_cast<int32>(BoundaryVertexCount));

	// Top edge
	for (int32 X = 0; X < MaxX; X++)
	{
		Boundary.Add(AddVertex(NoiseMap, X, 0, CellSize, HeightMultiplier));
	}

	// Right edge
	for (int32 Y = 0; Y < MaxY; Y++)
	{
		Boundary.Add(AddVertex(NoiseMap, MaxX, Y, CellSize, HeightMultiplier));
	}

	// Bottom edge
	for (int32 X = MaxX; X > 0; X--)
	{
		Boundary.Add(AddVertex(NoiseMap, X, MaxY, CellSize, HeightMultiplier));
	}

	// Left edge
	for (int32 Y = MaxY; Y > 0; Y--)
	{
		Boundary.Add(AddVertex(NoiseMap, 0, Y, CellSize, HeightMultiplier));
	}

	TArray<int32> OuterEdge;
	TArray<int32> InnerEdge;

	// Connect top edge
	for (int32 X = 0; X <= MaxX; X++)
	{
		OuterEdge.Add(Boundary[X]);
	}

	for (int32 X = 0; X < InteriorWidth; X++)
	{
		InnerEdge.Add(X);
	}

	ConnectEdges(OuterEdge, InnerEdge);

	OuterEdge.Reset();
	InnerEdge.Reset();

	// Connect right edge
	for (int32 Y = 0; Y <= MaxY; Y++)
	{
		OuterEdge.Add(Boundary[MaxX + Y]);
	}

	for (int32 Y = 0; Y < InteriorHeight; Y++)
	{
		InnerEdge.Add(Y * InteriorWidth + InteriorWidth - 1);
	}

	ConnectEdges(OuterEdge, InnerEdge);

	OuterEdge.Reset();
	InnerEdge.Reset();

	// Connect bottom edge
	for (int32 X = 0; X <= MaxX; X++)
	{
		OuterEdge.Add(Boundary[MaxX + MaxY + X]);
	}

	for (int32 X = InteriorWidth - 1; X >= 0; X--)
	{
		InnerEdge.Add((InteriorHeight - 1) * InteriorWidth + X);
	}

	ConnectEdges(OuterEdge, InnerEdge);

	OuterEdge.Reset();
	InnerEdge.Reset();

	// Connect left edge
	for (int32 Y = 0; Y <= MaxY; Y++)
	{
		OuterEdge.Add(Boundary[(2 * MaxX + MaxY + Y) % Boundary.Num()]);
	}

	for (int32 Y = InteriorHeight - 1; Y >= 0; Y--)
	{
		InnerEdge.Add(Y * InteriorWidth);
	}

	ConnectEdges(OuterEdge, InnerEdge);

	check(Vertices.Num() == TotalVertexCount);
	check(UVs.Num() == TotalVertexCount);
	check(Triangles.Num() == TotalTriangleCount * 3);
	check(Tangents.Num() == Vertices.Num());
	check(Normals.Num() == Vertices.Num());
}

void FTerrainMeshData::ApplyBiomeShading(const FPWGBiomeShading& Shading)
{
	VertexColors.Reset();
	BiomeUVs.Reset();
	BiomeUVs2.Reset();
	if (Shading.Strength <= 0.f) return;
	VertexColors.Reserve(Vertices.Num());
	BiomeUVs.Reserve(Vertices.Num());
	BiomeUVs2.Reserve(Vertices.Num());
	for (const FVector& Vertex : Vertices)
	{
		float Desert = 0.f, Snow = 0.f, Tundra = 0.f;
		VertexColors.Add(Shading.VertexColor(Vertex, &Desert, &Snow, &Tundra));
		BiomeUVs.Emplace(Desert, Snow);
		BiomeUVs2.Emplace(Tundra, 0.f);
	}
}

uint64 FTerrainMeshData::GetAllocatedBytes() const
{
	uint64 TileBytes = CollisionTiles.GetAllocatedSize();
	for (const auto& Tile : CollisionTiles)
		TileBytes += Tile.Vertices.GetAllocatedSize() + Tile.Indices.GetAllocatedSize();
	return TileBytes + SurfaceGrid.GetAllocatedBytes() + static_cast<uint64>(Vertices.GetAllocatedSize())
		+ static_cast<uint64>(Triangles.GetAllocatedSize())
		+ static_cast<uint64>(UVs.GetAllocatedSize())
		+ static_cast<uint64>(BiomeUVs.GetAllocatedSize())
		+ static_cast<uint64>(BiomeUVs2.GetAllocatedSize())
		+ static_cast<uint64>(Normals.GetAllocatedSize())
		+ static_cast<uint64>(Tangents.GetAllocatedSize())
		+ static_cast<uint64>(VertexColors.GetAllocatedSize());
}

void FTerrainMeshData::AddTriangle(int32 IndexA, int32 IndexB, int32 IndexC)
{
	Triangles.Add(IndexA);
	Triangles.Add(IndexB);
	Triangles.Add(IndexC);
}

int32 FTerrainMeshData::GetMeshSimplificationIncrement() const
{
	return LevelOfDetail == 0 ? 1 : LevelOfDetail * 2;
}

int32 FTerrainMeshData::AddVertex(const FNoiseMap& NoiseMap, int32 X, int32 Y, float CellSize, float HeightMultiplier)
{
	const int32 Width = NoiseMap.GetWidth();
	const int32 Height = NoiseMap.GetHeight();

	const double TopLeftX = (Width - 1) * CellSize * -0.5;
	const double TopLeftY = (Height - 1) * CellSize * 0.5;

	const float VertexHeight = GetTerrainHeight(NoiseMap, X, Y, HeightMultiplier);

	FVector Normal;
	FProcMeshTangent Tangent;

	CalculateTangentSpace(NoiseMap, X, Y, CellSize, HeightMultiplier, Normal, Tangent);

	UVs.Add(FVector2D(static_cast<double>(X) / (Width - 1), static_cast<double>(Y) / (Height - 1)));
	Normals.Add(Normal);
	Tangents.Add(Tangent);

	return Vertices.Add(FVector(TopLeftX + X * CellSize, TopLeftY - Y * CellSize, VertexHeight));
}

void FTerrainMeshData::ConnectEdges(const TArray<int32>& OuterEdge, const TArray<int32>& InnerEdge)
{
	if (OuterEdge.Num() < 2 || InnerEdge.Num() < 2)
	{
		return;
	}

	const int32 OuterLast = OuterEdge.Num() - 1;
	const int32 InnerLast = InnerEdge.Num() - 1;

	int32 OuterIndex = 0;
	int32 InnerIndex = 0;

	while (OuterIndex < OuterLast || InnerIndex < InnerLast)
	{
		const bool bAdvanceOuter = OuterIndex < OuterLast &&
			(InnerIndex == InnerLast ||
			static_cast<int64>(OuterIndex + 1) * InnerLast <= static_cast<int64>(InnerIndex + 1) * OuterLast);

		if (bAdvanceOuter)
		{
			AddTriangle(OuterEdge[OuterIndex], OuterEdge[OuterIndex + 1], InnerEdge[InnerIndex]);
			OuterIndex++;
		}
		else
		{
			AddTriangle(OuterEdge[OuterIndex], InnerEdge[InnerIndex + 1], InnerEdge[InnerIndex]);
			InnerIndex++;
		}
	}
}

float FTerrainMeshData::GetTerrainHeight(const FNoiseMap& NoiseMap, int32 X, int32 Y, float HeightMultiplier) const
{
	return FPWGTerrainHeightEvaluator::EvaluateSampleHeight(NoiseMap, X, Y, HeightMultiplier, HeightCurve);
}

void FTerrainMeshData::CalculateTangentSpace(const FNoiseMap& NoiseMap, int32 X, int32 Y, float CellSize, float HeightMultiplier, FVector& OutNormal, FProcMeshTangent& OutTangent) const
{
	OutNormal = FPWGTerrainHeightEvaluator::EvaluateSampleNormal(
		NoiseMap,
		X,
		Y,
		CellSize,
		HeightMultiplier,
		HeightCurve);

	FVector TangentX(OutNormal.Z, 0.0, -OutNormal.X);

	TangentX.Normalize();

	OutTangent = FProcMeshTangent(TangentX, true);
}
