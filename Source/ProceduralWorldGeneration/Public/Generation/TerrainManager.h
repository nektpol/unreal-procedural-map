// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Generation/ChunkGenerationParameters.h"
#include "TerrainManager.generated.h"

class ATerrainChunk;

UCLASS()
class PROCEDURALWORLDGENERATION_API ATerrainManager : public AActor
{
	GENERATED_BODY()

public:

	ATerrainManager();
	virtual void BeginPlay() override;
	
	virtual void Tick(float DeltaSeconds) override;
	
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Terrain")
	void GenerateTerrainChunks();
	
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Terrain")
	void ClearTerrainChunks();
	

private:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain", meta = (AllowPrivateAccess = "true"))
	FChunkGenerationParameters ChunkGenerationParameters;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCurveFloat> HeightCurve;
	
	UPROPERTY(EditAnywhere, Category = "Terrain", meta = (ClampMin = "0"))
	float MaxViewDistance = 30000.f;
	
	UPROPERTY(Transient, DuplicateTransient)
	TMap<FIntPoint, TObjectPtr<ATerrainChunk>> TerrainMap;
	UPROPERTY(Transient, DuplicateTransient)
	TArray<ATerrainChunk*> LastFrameVisibleTerrainChunks;
	
	void UpdateTerrain();
	void GenerateMissingChunks();
	void UpdateChunkVisibility();
	
	
	FVector GetPawnLocation() const;
	FVector PawnLocation;
	
	UPROPERTY(Transient)
	APawn* Pawn;
	
	UFUNCTION()
	void OnPossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);
};
