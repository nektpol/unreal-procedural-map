// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "ChunkGenerationParameters.h"
#include "../NoiseMap/NoiseMap.h"
#include "Terrain/TerrainMeshData.h"
#include "GameFramework/Actor.h"
#include "TerrainChunk.generated.h"

class UProceduralMeshComponent;
class UTerrainPalette;

UCLASS()
class PROCEDURALWORLDGENERATION_API ATerrainChunk : public AActor
{
	GENERATED_BODY()
	
public:	

	ATerrainChunk();
	
	void SetChunkParameters(const FChunkGenerationParameters& InParameters);
	
	UFUNCTION(BlueprintCallable, Category = "Map Generation")
	void GenerateChunk();

	FBox2D GetChunkBounds() const;
	double GetSquaredDistanceToChunk(const FVector2D& Position) const;
	
	void SetChunkVisible(bool bVisible);
	bool IsChunkVisible() const;
	
private:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UProceduralMeshComponent> TerrainMesh;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	FChunkGenerationParameters GenerationParameters;
	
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
	
	bool EnsureNoiseMap();
	void GeneratePlane();
	void GenerateNoiseMap();
	
	void ApplyColoredTextureToMesh();
	
	void InitializeMaterials();
	
	bool bNoiseMapRequested = false;

	void RequestNoiseMap();
	void OnNoiseMapReceived(FNoiseMap InNoiseMap);
	
	bool bMeshDataRequested = false;

	void RequestMeshData();
	void OnMeshDataReceived(FTerrainMeshData MeshData);
};
