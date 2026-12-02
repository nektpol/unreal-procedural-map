// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "TerrainMeshData.generated.h"

struct FNoiseMap;

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FTerrainMeshData
{
	GENERATED_BODY()
	
public:
	const TArray<FVector>& GetVertices() const { return Vertices; }
	const TArray<int32>& GetTriangles() const { return Triangles; }
	const TArray<FVector2D>& GetUVs() const { return UVs; }
	const TArray<FVector>& GetNormals() const { return Normals; }
	const TArray<FProcMeshTangent>& GetTangents() const { return Tangents; }
	const TArray<FColor>& GetVertexColors() const { return VertexColors; }

	FTerrainMeshData() = default;
	FTerrainMeshData(
		const FNoiseMap& NoiseMap,
		const float CellSize,
		const float HeightMultiplier,
		const int32 InLevelOfDetail = 0,
		const TObjectPtr<UCurveFloat> InHeightCurve = nullptr);
	
	void GenerateMeshData(
		const FNoiseMap& NoiseMap, 
		const float CellSize, 
		const float HeightMultiplier,
		const int32 InLevelOfDetail = 0,
		const TObjectPtr<UCurveFloat>& InHeightCurve = nullptr);
	
private:
	UPROPERTY()
	TArray<FVector> Vertices;

	UPROPERTY()
	TArray<int32> Triangles;

	UPROPERTY()
	TArray<FVector2D> UVs;

	UPROPERTY()
	TArray<FVector> Normals;

	UPROPERTY()
	TArray<FProcMeshTangent> Tangents;

	UPROPERTY()
	TArray<FColor> VertexColors;
	
	UPROPERTY(Transient)
	TObjectPtr<UCurveFloat> HeightCurve = nullptr;
	int32 LevelOfDetail = 0;
	
	int32 TriangleIndex = 0;
	
	void AddTriangle(int32 IndexA, int32 IndexB, int32 IndexC);
	float GetCurveValue(const float Input) const;
	int32 GetMeshSimplificationIncrement() const;
};
