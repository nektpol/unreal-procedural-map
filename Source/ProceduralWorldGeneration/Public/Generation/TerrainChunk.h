// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "ChunkGenerationParameters.h"
#include "NoiseMap/NoiseMap.h"
#include "Terrain/TerrainMeshData.h"
#include "GameFramework/Actor.h"
#include "TerrainGenerationScheduler.h"
#include "Terrain/TerrainReadinessType.h"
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
	void SetCollisionRequired(bool bRequired);
	void ResetChunk();
	
	UFUNCTION(BlueprintCallable, Category = "Map Generation")
	void GenerateChunk();

	FBox2D GetChunkBounds() const;
	double GetSquaredDistanceToChunk(const FVector2D& Position) const;
	
	void SetChunkVisible(bool bVisible);
	bool IsChunkVisible() const;
	
	void SetLOD(int32 NewLOD);

	int32 GetCurrentLOD() const { return CurrentLOD; }
	int32 GetDesiredLOD() const { return DesiredLOD; }
	int32 GetRequestedLOD() const { return RequestedLOD; }
	
	bool IsNoiseReady() const;
	bool IsVisualReady() const;
	bool IsCollisionReady() const;
	bool IsReady(ETerrainReadinessType ReadinessType) const;
	
	void SetGenerationScheduler(const TSharedPtr<FTerrainGenerationScheduler, ESPMode::ThreadSafe>& InScheduler)
	{
		GenerationScheduler = InScheduler;
	}
	
	void SetChunkCoordinate(const FIntPoint& InChunkCoordinate)
	{
		ChunkCoordinate = InChunkCoordinate;
	}

	FIntPoint GetChunkCoordinate() const
	{
		return ChunkCoordinate;
	}
	
protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
private:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UProceduralMeshComponent> TerrainMesh;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Terrain", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UProceduralMeshComponent> CollisionMesh;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	FChunkGenerationParameters GenerationParameters;
	
	UPROPERTY(Transient, BlueprintReadOnly,Category = "Map Generation|Generated Data",meta = (AllowPrivateAccess = "true"))
	FNoiseMap NoiseMap;

	UPROPERTY(Transient, BlueprintReadOnly,Category = "Map Generation|Generated Data",meta = (AllowPrivateAccess = "true"))
	FTerrainMeshData TerrainMeshData;
	
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Terrain", meta = (AllowPrivateAccess = "true"))
	FIntPoint ChunkCoordinate = FIntPoint::ZeroValue;
	
	uint64 GenerationID = 0;
	
	int32 CurrentLOD = INDEX_NONE;
	int32 DesiredLOD = INDEX_NONE;
	int32 RequestedLOD = INDEX_NONE;
	
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> TerrainMaterialInstance;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> NoiseMapMaterialInstance;
	
	bool bNoiseMapRequested = false;
	bool bCollisionRequired = false;
	bool bCollisionDataRequested = false;
	bool bCollisionMeshGenerated = false;
	
	void InvalidateGenerationRequests();
	
	bool EnsureNoiseMap();
	void GeneratePlane();
	void GenerateNoiseMap();
	
	void ApplyColoredTextureToMesh();
	void InitializeMaterials();
	
	void RequestNoiseMap();
	void OnNoiseMapReceived(FNoiseMap InNoiseMap);

	void RequestMeshData();
	void OnMeshDataReceived(FTerrainMeshData MeshData);
	
	void RequestCollisionData();
	void OnCollisionDataReceived(FTerrainMeshData MeshData);
	
	TWeakPtr<FTerrainGenerationScheduler, ESPMode::ThreadSafe> GenerationScheduler;
	
	bool QueueGenerationTask(ETerrainGenerationTaskType Type, TFunction<void(ATerrainChunk&, uint64, FTerrainGenerationScheduler::FCompletion)> StartTask);

	static void QueueCompletedGenerationResult(ETerrainGenerationTaskType Type, TWeakObjectPtr<ATerrainChunk> WeakChunk, uint64 RequestID, TFunction<void(ATerrainChunk&)> ApplyResult, FTerrainGenerationScheduler::FCompletion Completion);
};