// Developed by Neko Creative Technologies

#include "TerrainMeshData.h"

#include "KismetProceduralMeshLibrary.h"
#include "NoiseMap.h"

FTerrainMeshData::FTerrainMeshData(const FNoiseMap& NoiseMap, const float CellSize, const float HeightMultiplier)
{
	GenerateMeshData(NoiseMap, CellSize, HeightMultiplier);
}

void FTerrainMeshData::GenerateMeshData(const FNoiseMap& NoiseMap, const float CellSize, const float HeightMultiplier)
{
	Vertices.Reset();
	Triangles.Reset();
	UVs.Reset();
	Normals.Reset();
	Tangents.Reset();
	VertexColors.Reset();

	TriangleIndex = 0;

	const int32 Width = NoiseMap.GetWidth();
	const int32 Height = NoiseMap.GetHeight();

	if (!NoiseMap.IsValid() || Width < 2 || Height < 2 || CellSize <= 0.0f || !FMath::IsFinite(CellSize) || !FMath::IsFinite(HeightMultiplier))
	{
		return;
	}

	const int64 NumVertices = static_cast<int64>(Width) * Height;

	if (NumVertices > MAX_int32)
	{
		return;
	}

	const int64 NumTriangleIndices = static_cast<int64>(Width - 1) * (Height - 1) * 6;

	if (NumTriangleIndices > MAX_int32)
	{
		return;
	}

	Vertices.SetNumUninitialized(static_cast<int32>(NumVertices));
	Triangles.SetNumUninitialized(static_cast<int32>(NumTriangleIndices));
	UVs.SetNumUninitialized(static_cast<int32>(NumVertices));

	const double TopLeftX = (Width - 1) * CellSize * -0.5;
	const double TopLeftY = (Height - 1) * CellSize * 0.5;

	int32 VertexIndex = 0;

	for (int32 Y = 0; Y < Height; Y++)
	{
		for (int32 X = 0; X < Width; X++)
		{
			Vertices[VertexIndex] = FVector(TopLeftX + X * CellSize, TopLeftY - Y * CellSize, NoiseMap.Value(X, Y) * HeightMultiplier);
			UVs[VertexIndex] = FVector2D(static_cast<double>(X) / (Width - 1), static_cast<double>(Y) / (Height - 1));

			if (X < Width - 1 && Y < Height - 1)
			{
				AddTriangle(VertexIndex, VertexIndex + 1, VertexIndex + Width);
				AddTriangle(VertexIndex + Width, VertexIndex + 1, VertexIndex + Width + 1);
			}

			VertexIndex++;
		}
	}

	check(VertexIndex == Vertices.Num());
	check(TriangleIndex == Triangles.Num());

	UKismetProceduralMeshLibrary::CalculateTangentsForMesh(Vertices, Triangles, UVs, Normals, Tangents);
}

void FTerrainMeshData::AddTriangle(int32 IndexA, int32 IndexB, int32 IndexC)
{
	Triangles[TriangleIndex] = IndexA;
	Triangles[TriangleIndex + 1] = IndexB;
	Triangles[TriangleIndex + 2] = IndexC;
	TriangleIndex += 3;
}