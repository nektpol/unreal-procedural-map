// Developed by Neko Creative Technologies


#include "MapGenerator.h"

#include "ProceduralMeshComponent.h"
#include "TerrainMeshData.h"

AMapGenerator::AMapGenerator()
{
	PrimaryActorTick.bCanEverTick = false;
	
	TerrainMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("TerrainMesh"));

	SetRootComponent(TerrainMesh);

	TerrainMesh->bUseAsyncCooking = true;
	TerrainMesh->bUseComplexAsSimpleCollision = true;
}

void AMapGenerator::GenerateMesh()
{
	if (!IsValid(TerrainMesh) || !EnsureNoiseMap())
	{
		return;
	}

	TerrainMeshData = FTerrainMeshData(NoiseMap,CellSize,HeightMultiplier,LevelOfDetail, HeightCurve);

	if (TerrainMeshData.GetVertices().IsEmpty() || TerrainMeshData.GetTriangles().IsEmpty())
	{
		return;
	}

	TerrainMesh->CreateMeshSection(
		0,
		TerrainMeshData.GetVertices(),
		TerrainMeshData.GetTriangles(),
		TerrainMeshData.GetNormals(),
		TerrainMeshData.GetUVs(),
		TerrainMeshData.GetVertexColors(),
		TerrainMeshData.GetTangents(),
		false
	);
}

void AMapGenerator::GenerateNoiseMap()
{
	NoiseMap = FNoiseMap::GenerateNoiseMap(MapChunkSize, MapChunkSize, GenerationParameters);
}



bool AMapGenerator::EnsureNoiseMap()
{
	if (!NoiseMap.IsValid() || NoiseMap.GetWidth() != MapChunkSize || NoiseMap.GetHeight() != MapChunkSize)
	{
		GenerateNoiseMap();
	}

	return NoiseMap.IsValid();
}

void AMapGenerator::GenerateMap_Implementation()
{
}


#if WITH_EDITOR
void AMapGenerator::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	const FName PropertyName = PropertyChangedEvent.GetMemberPropertyName();

	const bool bNoiseChanged = PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, GenerationParameters);

	const bool bVisualizationChanged =
		PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, CellSize) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, LevelOfDetail) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, DrawType) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, TerrainPalette) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, HeightMultiplier) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, HeightCurve);

	if (bNoiseChanged)
	{
		NoiseMap = FNoiseMap();
	}
	
	if (!bAutoGenerate)
	{
		return;
	}
	
	if (PropertyChangedEvent.ChangeType & EPropertyChangeType::Interactive)
	{
		return;
	}

	if (bNoiseChanged || bVisualizationChanged)
	{
		GenerateMap();
	}
}
#endif
