// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "Curves/RichCurve.h"
#include "PWGTerrainMeshData.generated.h"

struct FNoiseMap;
struct FPWGBiomeShading;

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
		const FRichCurve& InHeightCurve,
		const int32 InLevelOfDetail = 0
		);
	
	void GenerateMeshData(
		const FNoiseMap& NoiseMap, 
		const float CellSize, 
		const float HeightMultiplier,
		const FRichCurve& InHeightCurve,
		const int32 InLevelOfDetail = 0
		);
	
	void ApplyBiomeShading(const FPWGBiomeShading& Shading);
	uint64 GetAllocatedBytes() const;
	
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
	FRichCurve HeightCurve;
	
	int32 LevelOfDetail = 0;
	
	int32 AddVertex(const FNoiseMap& NoiseMap, int32 X, int32 Y, float CellSize, float HeightMultiplier);
	void ConnectEdges(const TArray<int32>& OuterEdge, const TArray<int32>& InnerEdge);
	
	void AddTriangle(int32 IndexA, int32 IndexB, int32 IndexC);
	int32 GetMeshSimplificationIncrement() const;
	
	float GetTerrainHeight(const FNoiseMap& NoiseMap, int32 X, int32 Y, float HeightMultiplier) const;
	void CalculateTangentSpace(const FNoiseMap& NoiseMap, int32 X, int32 Y, float CellSize, float HeightMultiplier, 
		FVector& OutNormal, FProcMeshTangent& OutTangent) const;
};
