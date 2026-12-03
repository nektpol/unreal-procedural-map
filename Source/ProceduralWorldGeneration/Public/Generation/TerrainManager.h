// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Generation/ChunkGenerationParameters.h"
#include "Terrain/ChunkLODSettings.h"
#include "TerrainGenerationScheduler.h"
#include "TerrainManager.generated.h"

class ATerrainChunk;

UCLASS()
class PROCEDURALWORLDGENERATION_API ATerrainManager : public AActor
{
	GENERATED_BODY()

public:

	ATerrainManager();

	
	virtual void Tick(float DeltaSeconds) override;
	
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Terrain")
	void GenerateTerrainChunks();
	
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Terrain")
	void ClearTerrainChunks();
	
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain|LOD", meta = (AllowPrivateAccess = "true"))
	TArray<FChunkLODSettings> LODSettings;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Collision", meta = (ClampMin = "0.0", AllowPrivateAccess = "true"))
	float CollisionDistance = 36000.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain|Streaming", meta = (ClampMin = "0.0", AllowPrivateAccess = "true"))
	float RetentionDistance = 180000.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain", meta = (AllowPrivateAccess = "true"))
	FChunkGenerationParameters ChunkGenerationParameters;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCurveFloat> HeightCurve;
	
	TSharedPtr<FTerrainGenerationScheduler, ESPMode::ThreadSafe> GenerationScheduler;
	
	float MaxViewDistance = 0;
	
	UPROPERTY(Transient, DuplicateTransient)
	TMap<FIntPoint, TObjectPtr<ATerrainChunk>> TerrainMap;
	
	UPROPERTY(Transient, DuplicateTransient)
	TArray<ATerrainChunk*> LastFrameVisibleTerrainChunks;
	
	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<ATerrainChunk>> ChunkPool;
	
	void UpdateTerrain();
	void GenerateMissingChunks();
	void UpdateChunkVisibility();
	
	FVector GetPawnLocation() const;
	FVector PawnLocation;
	
	ATerrainChunk* AcquireChunk(const FIntPoint& ChunkCoord);
	
	UPROPERTY(Transient)
	APawn* Pawn = nullptr;
	
	UFUNCTION()
	void OnPossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);
	
	void InitializeLODSettings();
	int32 GetLODForDistanceSquared(double DistanceSquared) const;
	
	bool CanRecycleChunk(const ATerrainChunk* Chunk) const;
	void ReleaseChunk(ATerrainChunk* Chunk);
	void RecycleDistantChunks();


};
