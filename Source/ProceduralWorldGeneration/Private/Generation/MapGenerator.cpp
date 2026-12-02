// Developed by Neko Creative Technologies


#include "Generation/MapGenerator.h"

#include "LogCategories.h"
#include "ProceduralMeshComponent.h"
#include "NoiseMap/NoiseMapFunctionLibrary.h"
#include "Terrain/TerrainPalette.h"


AMapGenerator::AMapGenerator()
{
	PrimaryActorTick.bCanEverTick = false;
	
	TerrainMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("TerrainMesh"));

	SetRootComponent(TerrainMesh);

	TerrainMesh->bUseAsyncCooking = true;
	TerrainMesh->bUseComplexAsSimpleCollision = true;
}

void AMapGenerator::GenerateMap()
{
	if (!IsValid(TerrainMesh) || !EnsureNoiseMap())
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("AMapGenerator::GenerateMap - Invalid terrain mesh or noise map"));
		return;
	}

	InitializeMaterials();

	switch (DrawType)
	{
	case ENoiseDrawType::Grayscale:
		if (IsValid(NoiseMapMaterialInstance))
		{
			GeneratePlane();
			UTexture2D* NoiseTexture = NoiseMap.GenerateTexture();

			if (IsValid(NoiseTexture))
			{
				NoiseMapMaterialInstance->SetTextureParameterValue(TEXT("Texture"), NoiseTexture);
				TerrainMesh->SetMaterial(0, NoiseMapMaterialInstance);
			}
		}
		break;

	case ENoiseDrawType::Color:
		GeneratePlane();
		ApplyColoredTextureToMesh();
		break;

	case ENoiseDrawType::Mesh:
		GenerateMesh();
		ApplyColoredTextureToMesh();
		break;

	default:
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("AMapGenerator::GenerateMap - Invalid draw type"));
	}
}

void AMapGenerator::GenerateMesh()
{
	if (!IsValid(TerrainMesh) || !EnsureNoiseMap())
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("AMapGenerator::GenerateMesh - Invalid terrain mesh or noise map"));
		return;
	}

	TerrainMeshData = FTerrainMeshData(NoiseMap,CellSize,HeightMultiplier,LevelOfDetail, HeightCurve);

	if (TerrainMeshData.GetVertices().IsEmpty() || TerrainMeshData.GetTriangles().IsEmpty())
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("AMapGenerator::GenerateMesh - Failed to generate mesh data"));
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

void AMapGenerator::ApplyColoredTextureToMesh()
{
	if (!IsValid(TerrainPalette) || TerrainPalette->TerrainTypes.IsEmpty())
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("AMapGenerator::ApplyColoredTextureToMesh - Invalid terrain palette"));
		return;
	}

	if (!IsValid(TerrainMaterialInstance))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("AMapGenerator::ApplyColoredTextureToMesh - Invalid terrain material instance"));
		return;
	}

	UTexture2D* TerrainTexture = UNoiseMapFunctionLibrary::GenerateColoredTextureFromNoiseMap(NoiseMap, TerrainPalette);

	if (!IsValid(TerrainTexture))
	{
		return;
	}

	TerrainMaterialInstance->SetTextureParameterValue(TEXT("Texture"), TerrainTexture);
	TerrainMesh->SetMaterial(0, TerrainMaterialInstance);
}

void AMapGenerator::InitializeMaterials()
{
	if (!IsValid(TerrainMaterial))
	{
		TerrainMaterialInstance = nullptr;
	}
	else if (!IsValid(TerrainMaterialInstance) || TerrainMaterialInstance->Parent != TerrainMaterial)
	{
		TerrainMaterialInstance = UMaterialInstanceDynamic::Create(TerrainMaterial, this);
	}

	if (!IsValid(NoiseMapMaterial))
	{
		NoiseMapMaterialInstance = nullptr;
	}
	else if (!IsValid(NoiseMapMaterialInstance) || NoiseMapMaterialInstance->Parent != NoiseMapMaterial)
	{
		NoiseMapMaterialInstance = UMaterialInstanceDynamic::Create(NoiseMapMaterial, this);
	}
}

bool AMapGenerator::EnsureNoiseMap()
{
	if (!NoiseMap.IsValid() || NoiseMap.GetWidth() != MapChunkSize || NoiseMap.GetHeight() != MapChunkSize)
	{
		GenerateNoiseMap();
	}

	return NoiseMap.IsValid();
}

void AMapGenerator::GeneratePlane()
{
	if (!IsValid(TerrainMesh))
	{
		return;
	}

	const double HalfSize = (MapChunkSize - 1) * CellSize * 0.5;

	const TArray<FVector> Vertices = {
		FVector(-HalfSize, HalfSize, 0),
		FVector(HalfSize, HalfSize, 0),
		FVector(-HalfSize, -HalfSize, 0),
		FVector(HalfSize, -HalfSize, 0)
	};

	const TArray<int32> Triangles = {0, 1, 2, 2, 1, 3};

	const TArray<FVector2D> UVs = {
		FVector2D(0, 0),
		FVector2D(1, 0),
		FVector2D(0, 1),
		FVector2D(1, 1)
	};

	TArray<FVector> Normals;
	Normals.Init(FVector::UpVector, 4);

	TArray<FProcMeshTangent> Tangents;
	Tangents.Init(FProcMeshTangent(FVector::ForwardVector, true), 4);

	TerrainMesh->CreateMeshSection(0, Vertices, Triangles, Normals, UVs, TArray<FColor>(), Tangents, false);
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
		PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, HeightCurve) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, TerrainMaterial) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, NoiseMapMaterial);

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
