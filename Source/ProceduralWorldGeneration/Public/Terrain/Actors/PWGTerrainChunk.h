// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Generation/PWGChunkGenerationParameters.h"
#include "NoiseMap/PWGNoiseMap.h"
#include "Terrain/Geometry/PWGTerrainMeshData.h"
#include "GameFramework/Actor.h"
#include "Generation/PWGTerrainGenerationScheduler.h"
#include "Terrain/Streaming/PWGTerrainReadinessType.h"
#include "Terrain/Surface/PWGTerrainSurfaceData.h"
#include "Terrain/Surface/PWGTerrainType.h"
#include "Profiling/Memory/PWGTerrainMemoryTypes.h"
#include "PWGTerrainChunk.generated.h"


class APWGTerrainManager;
class UProceduralMeshComponent;
class UPWGTerrainPalette;
class UPWGFoliageComponent;
class UTexture2D;
struct FPWGGrassBuild;
struct FPWGGrassBudget;
struct FPWGGrassSurface;

/** Reusable distance batches for one decorative layer on a streamed chunk. */
USTRUCT()
struct FPWGGrassLayer
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UPWGFoliageDefinition> Definition;

	UPROPERTY(Transient)
	TObjectPtr<UPWGFoliageComponent> FarBatch;

	UPROPERTY(Transient)
	TObjectPtr<UPWGFoliageComponent> MediumBatch;

	UPROPERTY(Transient)
	TObjectPtr<UPWGFoliageComponent> NearBatch;

	uint32 SeedSalt = 0;
	bool bInRange = false;
	bool bNeedsBuild = false;
	TSharedPtr<FPWGGrassBuild> Build;

	void Clear();
};

UCLASS()
class PROCEDURALWORLDGENERATION_API APWGTerrainChunk : public AActor
{
	GENERATED_BODY()
	friend class FPWGGrassLayersTest;
	friend class APWGTerrainManager;
	friend class FPWGEnvironmentQueryTest;
	
public:	

	APWGTerrainChunk();
	
	void SetChunkParameters(const FChunkGenerationParameters& InParameters);
	void SetCollisionRequired(bool bRequired);
	void ResetChunk();
	
	UFUNCTION(BlueprintCallable, Category = "Map Generation")
	void GenerateChunk();

	FBox2D GetChunkBounds() const;
	double GetSquaredDistanceToChunk(const FVector2D& Position) const;
	
	void SetChunkVisible(bool bVisible);
	bool IsChunkVisible() const;
	
	/** Refresh grass range from the viewer's squared XY distance to this chunk. */
	void SetGrassDistanceSquared(double DistanceSquared);
	void PumpGrass(FPWGGrassBudget& Budget);

	void SetLOD(int32 NewLOD);

	/** Sample a loaded visual chunk in world centimetres. Empty outside the chunk or without built data. */
	UFUNCTION(BlueprintPure, Category="PWG|Surfaces")
	TArray<FPWGSurfaceContribution> SampleSurfaceBlend(FVector2D WorldXY) const;

	const FPWGSurfaceGrid& GetSurfaceGrid() const { return SurfaceGrid; }

	int32 GetCurrentLOD() const { return CurrentLOD; }
	int32 GetDesiredLOD() const { return DesiredLOD; }
	int32 GetRequestedLOD() const { return RequestedLOD; }
	
	bool IsNoiseReady() const;
	bool IsVisualReady() const;
	bool IsCollisionReady() const;
	bool IsReady(ETerrainReadinessType ReadinessType) const;
	
	bool TryWorldToSampleCoordinate(const FVector2D& WorldLocation, FVector2D& OutSampleCoordinate) const;
	bool TrySampleToWorldCoordinate(const FVector2D& SampleCoordinate, FVector2D& OutWorldLocation) const;
	bool TryGetNoiseValueAtLocation(const FVector2D& WorldLocation, float& OutNoiseValue) const;
	bool TryGetTerrainHeightAtLocation(const FVector2D& WorldLocation, float& OutHeight) const;
	bool TryGetTerrainNormalAtLocation(const FVector2D& WorldLocation, FVector& OutNormal) const;
	bool TryGetTerrainSlopeAtLocation(const FVector2D& WorldLocation, float& OutSlopeDegrees) const;
	bool TryGetTerrainSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData) const;
	bool TryGetTerrainTypeAtLocation(const FVector2D& WorldLocation, FTerrainType& OutTerrainType) const;
	
	void SetGenerationScheduler(const TSharedPtr<FPWGTerrainGenerationScheduler, ESPMode::ThreadSafe>& InScheduler) {GenerationScheduler = InScheduler;}
	
	void SetChunkCoordinate(const FIntPoint& InChunkCoordinate) {ChunkCoordinate = InChunkCoordinate;}

	FIntPoint GetChunkCoordinate() const {return ChunkCoordinate;}
	
	bool IsNoiseRequested() const {return bNoiseMapRequested;}
	bool IsCollisionRequested() const {return bCollisionDataRequested;}
	bool IsCollisionRequired() const {return bCollisionRequired;}
	
	void SetDebugTint(const FLinearColor& Color, float Strength);
	void ClearDebugTint();
	
	void BuildMemorySnapshot(FTerrainChunkMemoryData& OutMemoryData) const;
	
	FTerrainProfilerPtr GetTerrainProfiler() const;
	
	void ApplyEditorTransactionPolicy();
	
protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Destroyed() override;
	
private:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components",
		meta = (AllowPrivateAccess = "true",
			ToolTip = "Procedural mesh component that displays this chunk's terrain or noise preview."))
	TObjectPtr<UProceduralMeshComponent> TerrainMesh;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Terrain",
		meta = (AllowPrivateAccess = "true", ToolTip = "Separate procedural mesh component used for terrain collision."))
	TObjectPtr<UProceduralMeshComponent> CollisionMesh;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation",
		meta = (AllowPrivateAccess = "true",
			ToolTip = "Generation settings for this chunk. The terrain manager supplies these when it assigns a chunk."))
	FChunkGenerationParameters GenerationParameters;
	
	UPROPERTY(Transient, BlueprintReadOnly,Category = "Map Generation|Generated Data",
		meta = (AllowPrivateAccess = "true",
			ToolTip = "Generated noise samples for the current chunk assignment. Use the noise map library or terrain queries to read them."))
	FNoiseMap NoiseMap;

	UPROPERTY(Transient, BlueprintReadOnly,Category = "Map Generation|Generated Data",
		meta = (AllowPrivateAccess = "true",
			ToolTip = "Reserved storage for cached terrain mesh data. The current generator submits its results directly to the mesh component."))
	FTerrainMeshData TerrainMeshData;
	FPWGSurfaceGrid SurfaceGrid;
	
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Terrain",
		meta = (AllowPrivateAccess = "true", ToolTip = "Grid coordinate assigned to this chunk by the terrain manager."))
	FIntPoint ChunkCoordinate = FIntPoint::ZeroValue;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UProceduralMeshComponent> WaterMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPWGFoliageComponent> Grass;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPWGFoliageComponent> GrassMedium;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPWGFoliageComponent> GrassNear;

	/** Clear every distance batch before reuse or removal. */
	void ResetAllGrass();

	UPROPERTY(Transient)
	TArray<FPWGGrassLayer> GrassLayers;

	TWeakPtr<const FPWGGrassSurface> GrassSurface;
	void ConfigureGrassLayers();
	void RefreshGrassLayer(FPWGGrassLayer& Layer);

	/** Rebuild only from a published mesh, or clear when hidden or out of range. */
	void RefreshGrass();

	bool bHasWater = false;
	double WaterPlaneSize = 0.0;
	void ResetWater();
	void UpdateWater(const FTerrainMeshData& MeshData);

	uint64 GenerationID = 0;
	
	int32 CurrentLOD = INDEX_NONE;
	int32 DesiredLOD = INDEX_NONE;
	int32 RequestedLOD = INDEX_NONE;
	
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> TerrainMaterialInstance;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> NoiseMapMaterialInstance;

	// One retained allocation per actor, independent of the current terrain content.
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UTexture2D> RetainedTextureResource;

	// Content cache aliases the retained resource only while its pixels are valid.
	// Generated textures are independent of visual mesh LOD.
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UTexture2D> CachedColoredTexture;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UTexture2D> CachedGrayscaleTexture;

	TWeakObjectPtr<UPWGTerrainPalette> CachedTerrainPalette;
	TArray<TPair<float, FColor>> CachedTerrainPaletteEntries;
	
	bool bNoiseMapRequested = false;
	bool bCollisionRequired = false;
	bool bCollisionDataRequested = false;
	bool bCollisionMeshGenerated = false;
	
	void InvalidateGenerationRequests();
	
	bool EnsureNoiseMap();
	void GeneratePlane();
	void GenerateNoiseMap();
	
	void ApplyColoredTextureToMesh();
	void ApplyGrayscaleTextureToMesh();
	bool IsCachedColoredTextureValid() const;
	void InvalidateColoredTexture();
	void InvalidateGrayscaleTexture();
	void SetRetainedTextureResource(UTexture2D* Texture);
	void InvalidateGeneratedTextures(int32 LOD);
	void InitializeMaterials();
	bool ApplySurfaceMaterial();
	void BindWetnessField(const APWGTerrainManager& Manager);

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UTexture2D> SurfaceDataTexture;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> SurfaceInstance;
	
	void RequestNoiseMap();
	ETerrainRequestOutcome OnNoiseMapReceived(FNoiseMap InNoiseMap);

	void RequestMeshData();
	ETerrainRequestOutcome OnMeshDataReceived(const FTerrainMeshData& MeshData);

	void RequestCollisionData();
	ETerrainRequestOutcome OnCollisionDataReceived(const FTerrainMeshData& MeshData);

	
	TWeakPtr<FPWGTerrainGenerationScheduler, ESPMode::ThreadSafe> GenerationScheduler;
	
	bool QueueGenerationTask(ETerrainGenerationTaskType Type, TFunction<void(APWGTerrainChunk&, uint64, FPWGTerrainGenerationScheduler::FCompletion, FTerrainProfilingContext)> StartTask, int32 LOD = INDEX_NONE);

	static void QueueCompletedGenerationResult(ETerrainGenerationTaskType Type, TWeakObjectPtr<APWGTerrainChunk> WeakChunk, uint64 RequestID, TFunction<ETerrainRequestOutcome(APWGTerrainChunk&)> ApplyResult, FPWGTerrainGenerationScheduler::FCompletion Completion, const FTerrainProfilingContext& ProfilingContext);

	static FTerrainMeshMemoryData GetProceduralMeshMemory(UProceduralMeshComponent* MeshComponent);

	void CollectTextureMemory(FTerrainChunkMemoryData& OutMemoryData) const;
};
