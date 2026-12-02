// Developed by Neko Creative Technologies

#include "Terrain/TerrainMeshData.h"

#include "KismetProceduralMeshLibrary.h"
#include "LogCategories.h"
#include "Curves/CurveFloat.h"
#include "NoiseMap/NoiseMap.h"

FTerrainMeshData::FTerrainMeshData(const FNoiseMap& NoiseMap, const float CellSize, const float HeightMultiplier,const int32 InLevelOfDetail, const TObjectPtr<UCurveFloat> InHeightCurve)
{
	GenerateMeshData(NoiseMap, CellSize, HeightMultiplier, InLevelOfDetail, InHeightCurve);
}



void FTerrainMeshData::GenerateMeshData(const FNoiseMap& NoiseMap, const float CellSize, const float HeightMultiplier, const int32 InLevelOfDetail, const TObjectPtr<UCurveFloat>& InHeightCurve)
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
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("FTerrainMeshData::GenerateMeshData - Invalid parameters for mesh generation: Width=%d, Height=%d, CellSize=%f, HeightMultiplier=%f"), Width, Height, CellSize, HeightMultiplier);
		return;
	}
	
	HeightCurve = InHeightCurve;
	LevelOfDetail = FMath::Clamp(InLevelOfDetail, 0, 6);;
	const int32 MeshSimplificationIncrement = GetMeshSimplificationIncrement();
	const int32 VerticesPerRow = (Width - 1) / MeshSimplificationIncrement + 1;
	const int32 VerticesPerColumn = (Height - 1) / MeshSimplificationIncrement + 1;

	if ((Width - 1) % MeshSimplificationIncrement != 0 || (Height - 1) % MeshSimplificationIncrement != 0)
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("FTerrainMeshData::GenerateMeshData - Incompatible mesh dimensions: %dx%d, LOD: %d, Increment: %d"), Width, Height, LevelOfDetail, MeshSimplificationIncrement);
		return;
	}

	const int64 NumVertices = static_cast<int64>(VerticesPerRow) * VerticesPerColumn;
	if (NumVertices > MAX_int32)
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("FTerrainMeshData::GenerateMeshData - Too many vertices for mesh generation: %lld"), NumVertices);
		return;
	}
	
	const int64 NumTriangleIndices = static_cast<int64>(VerticesPerRow - 1) * (VerticesPerColumn - 1) * 6;
	if (NumTriangleIndices > MAX_int32)
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("FTerrainMeshData::GenerateMeshData - Too many triangle indices for mesh generation: %lld"), NumTriangleIndices);
		return;
	}

	Vertices.SetNumUninitialized(static_cast<int32>(NumVertices));
	Triangles.SetNumUninitialized(static_cast<int32>(NumTriangleIndices));
	UVs.SetNumUninitialized(static_cast<int32>(NumVertices));

	const double TopLeftX = (Width - 1) * CellSize * -0.5;
	const double TopLeftY = (Height - 1) * CellSize * 0.5;

	int32 VertexIndex = 0;

	for (int32 Y = 0; Y < Height; Y+= MeshSimplificationIncrement)
	{
		for (int32 X = 0; X < Width; X+= MeshSimplificationIncrement)
		{
			const float NoiseValue = NoiseMap.Value(X, Y);
			const float VertexHeight = NoiseValue * HeightMultiplier * GetCurveValue(NoiseValue);

			Vertices[VertexIndex] = FVector(TopLeftX + X * CellSize, TopLeftY - Y * CellSize, VertexHeight);			
			UVs[VertexIndex] = FVector2D(static_cast<double>(X) / (Width - 1), static_cast<double>(Y) / (Height - 1));

			if (X < Width - 1 && Y < Height - 1)
			{
				AddTriangle(VertexIndex, VertexIndex + 1, VertexIndex + VerticesPerRow);
				AddTriangle(VertexIndex + VerticesPerRow, VertexIndex + 1, VertexIndex + VerticesPerRow + 1);
			}

			VertexIndex++;
		}
	}

	check(VertexIndex == Vertices.Num());
	check(TriangleIndex == Triangles.Num());

	// UKismetProceduralMeshLibrary::CalculateTangentsForMesh(Vertices, Triangles, UVs, Normals, Tangents);
}

void FTerrainMeshData::AddTriangle(int32 IndexA, int32 IndexB, int32 IndexC)
{
	Triangles[TriangleIndex] = IndexA;
	Triangles[TriangleIndex + 1] = IndexB;
	Triangles[TriangleIndex + 2] = IndexC;
	TriangleIndex += 3;
}

float FTerrainMeshData::GetCurveValue(const float Input) const
{
	if (HeightCurve)
	{
		return HeightCurve->GetFloatValue(Input);
	}

	return 1.0f;
}

int32 FTerrainMeshData::GetMeshSimplificationIncrement() const
{
	return LevelOfDetail == 0 ? 1 : LevelOfDetail * 2;
}
