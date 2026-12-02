// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Generation/DrawType.h"
#include "../NoiseMap/NoiseMap.h"
#include "Terrain/TerrainMeshData.h"
#include "GameFramework/Actor.h"
#include "MapGenerator.generated.h"

class UProceduralMeshComponent;
class UTerrainPalette;

UCLASS()
class PROCEDURALWORLDGENERATION_API AMapGenerator : public AActor
{
	GENERATED_BODY()
	
public:	

	AMapGenerator();
	
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Map Generation")
	void GenerateMap();
	
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UProceduralMeshComponent> TerrainMesh;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true", ClampMin = "0", ClampMax = "6", UIMin = "0", UIMax = "6"))
	int32 LevelOfDetail = 0;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true", ClampMin = "10"))
	float CellSize = 10.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true", ClampMin = "0"))
	float HeightMultiplier = 500.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	FNoiseMapGenerationParameters GenerationParameters;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	bool bAutoGenerate = true;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	ENoiseDrawType DrawType = ENoiseDrawType::Grayscale;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCurveFloat> HeightCurve;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite,Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTerrainPalette> TerrainPalette;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite,Category = "Materials", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> TerrainMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite,Category = "Materials", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> NoiseMapMaterial;
	
	UPROPERTY(Transient, BlueprintReadOnly,
		Category = "Map Generation|Generated Data",
		meta = (AllowPrivateAccess = "true"))
	FNoiseMap NoiseMap;

	UPROPERTY(Transient, BlueprintReadOnly,
		Category = "Map Generation|Generated Data",
		meta = (AllowPrivateAccess = "true"))
	FTerrainMeshData TerrainMeshData;
	
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> TerrainMaterialInstance;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> NoiseMapMaterialInstance;
	
	static constexpr int32 MapChunkSize = 241;
	
	bool EnsureNoiseMap();
	void GeneratePlane();
	void GenerateMesh();
	void GenerateNoiseMap();
	
	void ApplyColoredTextureToMesh();
	
	void InitializeMaterials();
};
