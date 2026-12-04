// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Generation/ChunkGenerationParameters.h"
#include "Terrain/ChunkLODSettings.h"
#include "Terrain/TerrainReadinessType.h"
#include "Terrain/TerrainReadinessProgress.h"
#include "Terrain/TerrainReadinessRequest.h"
#include "Terrain/TerrainStreamingSource.h"
#include "Terrain/TerrainSurfaceData.h"
#include "ChunkStreamingRequirements.h"
#include "Terrain/TerrainStreamingPriority.h"
#include "TerrainGenerationScheduler.h"
#include "Profiling/TerrainProfiler.h"
#include "Profiling/TerrainMemoryTypes.h"
#include "TerrainManager.generated.h"

class ATerrainChunk;
class UTerrainDebugComponent;
struct FTerrainDebugSnapshot;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTerrainAreaReady, FGuid, RequestID, FTerrainReadinessProgress, Progress);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTerrainAreaProgressUpdated, FGuid, RequestID, FTerrainReadinessProgress, Progress);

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
	
	UFUNCTION(BlueprintPure, Category = "Terrain|Coordinates")
	FIntPoint GetChunkCoordinate(const FVector& WorldLocation) const;

	UFUNCTION(BlueprintPure, Category = "Terrain|Coordinates")
	FVector GetChunkWorldLocation(const FIntPoint& ChunkCoord) const;

	UFUNCTION(BlueprintPure, Category = "Terrain")
	ATerrainChunk* GetChunkAtCoordinate(const FIntPoint& ChunkCoord) const;

	UFUNCTION(BlueprintPure, Category = "Terrain")
	ATerrainChunk* GetChunkAtLocation(const FVector& WorldLocation) const;

	UFUNCTION(BlueprintPure, Category = "Terrain|Readiness")
	bool IsChunkReady(const FIntPoint& ChunkCoord, ETerrainReadinessType ReadinessType) const;

	UFUNCTION(BlueprintPure, Category = "Terrain|Readiness")
	bool IsLocationReady(const FVector& WorldLocation, ETerrainReadinessType ReadinessType) const;

	UFUNCTION(BlueprintPure, Category = "Terrain|Readiness")
	bool IsAreaReady(const FVector& WorldLocation, float Radius, ETerrainReadinessType ReadinessType) const;
	
	UFUNCTION(BlueprintPure, Category = "Terrain|Readiness")
	FTerrainReadinessProgress GetAreaReadinessProgress(const FVector& WorldLocation, float Radius, ETerrainReadinessType ReadinessType) const;
	
	UPROPERTY(BlueprintAssignable, Category = "Terrain|Readiness")
	FOnTerrainAreaReady OnTerrainAreaReady;

	UPROPERTY(BlueprintAssignable, Category = "Terrain|Readiness")
	FOnTerrainAreaProgressUpdated OnTerrainAreaProgressUpdated;

	UFUNCTION(BlueprintCallable, Category = "Terrain|Readiness")
	FGuid RequestAreaReadiness(const FVector& WorldLocation, float Radius, ETerrainReadinessType ReadinessType);

	UFUNCTION(BlueprintCallable, Category = "Terrain|Readiness")
	bool CancelAreaReadinessRequest(const FGuid& RequestID);
	
	UFUNCTION(BlueprintCallable, Category = "Terrain|Streaming")
	FGuid RegisterStreamingSource(const FTerrainStreamingSource& Source, AActor* SourceOwner = nullptr);

	UFUNCTION(BlueprintCallable, Category = "Terrain|Streaming")
	bool UpdateStreamingSource(const FGuid& SourceID, const FTerrainStreamingSource& Source);

	UFUNCTION(BlueprintCallable, Category = "Terrain|Streaming")
	bool UnregisterStreamingSource(const FGuid& SourceID);
	
	UFUNCTION(BlueprintPure, Category = "Terrain|Data Access")
	bool TryGetNoiseValueAtLocation(const FVector2D& WorldLocation, float& OutNoiseValue) const;
	
	UFUNCTION(BlueprintPure, Category = "Terrain|Data Access")
	bool TryGetTerrainHeightAtLocation(const FVector2D& WorldLocation, float& OutHeight) const;
	
	UFUNCTION(BlueprintPure, Category = "Terrain|Data Access")
	bool TryGetTerrainNormalAtLocation(const FVector2D& WorldLocation, FVector& OutNormal) const;

	UFUNCTION(BlueprintPure, Category = "Terrain|Data Access")
	bool TryGetTerrainSlopeAtLocation(const FVector2D& WorldLocation, float& OutSlopeDegrees) const;

	UFUNCTION(BlueprintPure, Category = "Terrain|Data Access")
	bool TryGetTerrainSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData) const;

	UFUNCTION(BlueprintPure, Category = "Terrain|Data Access")
	bool TryGetTerrainTypeAtLocation(const FVector2D& WorldLocation, FTerrainType& OutTerrainType) const;
	
	UFUNCTION(BlueprintCallable, Category = "Terrain|Data Access|Procedural")
	bool TryEvaluateProceduralSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData) const;

	UFUNCTION(BlueprintCallable, Category = "Terrain|Data Access")
	bool TryGetOrEvaluateTerrainSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData) const;
	
	void BuildDebugSnapshot(FTerrainDebugSnapshot& OutSnapshot) const;
	
	UFUNCTION(BlueprintPure, Category = "Terrain|Debug")
	UTerrainDebugComponent* GetTerrainDebugComponent() const {return TerrainDebugComponent.Get();}
	
	FTerrainProfilerPtr GetTerrainProfiler() const;
	FTerrainRequestTrackerPtr GetTerrainRequestTracker() const;
	void StartProfiling();
	void StopProfiling();
	void ResetProfiling();
	bool IsProfilingEnabled() const;
	void BuildProfilingSnapshot(FTerrainProfilingSnapshot& OutSnapshot) const;
	
	UFUNCTION(CallInEditor, Category = "Terrain|Profiling")
	void PrintProfilingStatistics() const;
	
	void BuildMemorySnapshot(FTerrainMemorySnapshot& OutSnapshot) const;

	UFUNCTION(CallInEditor, Category = "Terrain|Profiling")
	void PrintMemoryStatistics() const;
	
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Terrain|Debug", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTerrainDebugComponent> TerrainDebugComponent;
	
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
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain|Generation", meta = (ClampMin = "1", AllowPrivateAccess = "true"))
	int32 MaxConcurrentNoiseTasks = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain|Generation", meta = (ClampMin = "1", AllowPrivateAccess = "true"))
	int32 MaxConcurrentMeshTasks = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain|Generation", meta = (ClampMin = "1", AllowPrivateAccess = "true"))
	int32 MaxConcurrentCollisionTasks = 2;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain|Generation|Submission", meta = (ClampMin = "1", AllowPrivateAccess = "true"))
	int32 MaxSubmissionsPerFrame = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain|Generation|Submission", meta = (ClampMin = "0.0", AllowPrivateAccess = "true"))
	float SubmissionTimeBudgetMs = 2.0f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain|Streaming", meta = (AllowPrivateAccess = "true"))
	ETerrainStreamingPriority CameraStreamingPriority = ETerrainStreamingPriority::Normal;
	
	TSharedPtr<FTerrainGenerationScheduler, ESPMode::ThreadSafe> GenerationScheduler;
	
	float MaxViewDistance = 0;
	
	UPROPERTY(Transient, DuplicateTransient)
	TMap<FIntPoint, TObjectPtr<ATerrainChunk>> TerrainMap;
	
	UPROPERTY(Transient, DuplicateTransient)
	TArray<ATerrainChunk*> LastFrameVisibleTerrainChunks;
	
	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<ATerrainChunk>> ChunkPool;
	
	UPROPERTY(Transient)
	TMap<FGuid, FTerrainReadinessRequest> ReadinessRequests;

	TMap<FGuid, int32> LastReportedReadyChunks;

	bool bProcessingReadinessRequests = false;

	void UpdateReadinessRequests();
	
	void UpdateTerrain();
	void EnsureChunkExists(const FIntPoint& ChunkCoord);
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

	
	UPROPERTY(Transient, DuplicateTransient)
	TMap<FGuid, FTerrainStreamingSource> StreamingSources;

	TMap<FIntPoint, FChunkStreamingRequirements> StreamingRequirements;

	void UpdateStreamingRequirements();

	void AddStreamingRequirements(const FTerrainStreamingSource& Source);
	
	bool IsValidStreamingSource(const FTerrainStreamingSource& Source) const;
	
	FTerrainGenerationPriority CalculateGenerationPriority(const FIntPoint& ChunkCoord, ETerrainGenerationTaskType TaskType) const;	

	void InitializeGenerationScheduler();

	FBox2D GetChunkBounds(const FIntPoint& ChunkCoord) const;
	
	TMap<FGuid, TWeakObjectPtr<AActor>> StreamingSourceOwners;

	void CleanupInvalidStreamingSources();
	
	bool bStreamingRequirementsDirty = true;

	void InvalidateStreamingRequirements();
	
	FChunkGenerationParameters GetChunkGenerationParameters(const FIntPoint& ChunkCoord) const;
	
	FTerrainProfilerPtr TerrainProfiler;
	FTerrainRequestTrackerPtr TerrainRequestTracker;

	UPROPERTY(EditAnywhere, Category = "Terrain|Profiling")
	bool bProfileOnBeginPlay = false;

	UPROPERTY(EditAnywhere, Category = "Terrain|Profiling", meta = (ClampMin = "0", ClampMax = "1000000"))
	int32 ProfilingHistoryCapacity = 16384;
	
	uint64 GetContainerAllocatedBytes() const;
};
