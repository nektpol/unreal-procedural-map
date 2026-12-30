// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Biomes/PWGBiomeSettings.h"
#include "Terrain/Surface/PWGSurfaceBlend.h"
#include "Biomes/PWGEnvironmentData.h"
#include "GameFramework/Actor.h"
#include "Generation/PWGChunkGenerationParameters.h"
#include "Terrain/Geometry/PWGChunkLODSettings.h"
#include "Terrain/Streaming/PWGTerrainReadinessType.h"
#include "Terrain/Streaming/PWGTerrainReadinessProgress.h"
#include "Terrain/Streaming/PWGTerrainReadinessRequest.h"
#include "Terrain/Streaming/PWGTerrainStreamingSource.h"
#include "Terrain/Surface/PWGTerrainSurfaceData.h"
#include "Terrain/Streaming/PWGChunkStreamingRequirements.h"
#include "Terrain/Streaming/PWGTerrainStreamingPriority.h"
#include "Generation/PWGTerrainGenerationScheduler.h"
#include "Profiling/PWGTerrainProfiler.h"
#include "Profiling/Memory/PWGTerrainMemoryTypes.h"
#include "PWGTerrainManager.generated.h"

class APWGTerrainChunk;
class UPWGSurfaceDefinition;
class UPWGSurfaceLibrary;
class UPWGEnvironmentLayers;
class UPWGModifierLibrary;
class UPWGModifierRegistry;
class UPWGTerrainDebugComponent;
struct FTerrainDebugSnapshot;
struct FPWGBiomePreview;
class FPWGBiomeSampler;
struct FPWGGrassBudget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTerrainAreaReady, FGuid, RequestID, FTerrainReadinessProgress, Progress);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTerrainAreaProgressUpdated, FGuid, RequestID, FTerrainReadinessProgress, Progress);

UCLASS()
class PROCEDURALWORLDGENERATION_API APWGTerrainManager : public AActor
{
	GENERATED_BODY()

public:

	APWGTerrainManager();

	/** Schedule runtime collision work through the manager. Disable for immediate CO 02 callbacks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Terrain|Generation|Collision Scheduling")
	bool bScheduleCollisionReplacements = true;

	/** Includes the first tile of a new chunk and later tiles of a replacement. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Terrain|Generation|Collision Scheduling", meta=(ClampMin="1", EditCondition="bScheduleCollisionReplacements"))
	int32 MaxCollisionTileStartsPerFrame = 2;

	/** One initial chunk or one connected terrain edit counts as one publication. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Terrain|Generation|Collision Scheduling", meta=(ClampMin="1", EditCondition="bScheduleCollisionReplacements"))
	int32 MaxCollisionPublicationsPerFrame = 2;

	/** Shared game-thread milliseconds. Zero disables timing. Each nonempty queue can always advance once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Terrain|Generation|Collision Scheduling", meta=(ClampMin="0", EditCondition="bScheduleCollisionReplacements"))
	float CollisionSchedulingBudgetMs = 2.f;

	/** Promote waiting work ahead of new work after this many frames. Zero uses streaming priority only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Terrain|Generation|Collision Scheduling", meta=(ClampMin="0", EditCondition="bScheduleCollisionReplacements"))
	int32 CollisionPromotionFrames = 8;

	UPROPERTY(VisibleInstanceOnly, Transient, BlueprintReadOnly, Category="Terrain|Generation|Collision Scheduling")
	int32 CollisionTileStartsThisFrame = 0;

	UPROPERTY(VisibleInstanceOnly, Transient, BlueprintReadOnly, Category="Terrain|Generation|Collision Scheduling")
	int32 CollisionPublicationsThisFrame = 0;

	UPROPERTY(VisibleInstanceOnly, Transient, BlueprintReadOnly, Category="Terrain|Generation|Collision Scheduling")
	int32 DeferredCollisionWork = 0;

	/** Optional terrain edit presets and sampling settings. Assigning a library never edits terrain. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Terrain Modifiers")
	TObjectPtr<UPWGModifierLibrary> ModifierLibrary;

	/** Runtime edits owned by this manager, independent of chunk lifetime. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Terrain Modifiers")
	TObjectPtr<UPWGModifierRegistry> ModifierRegistry;

	/** Shared by the atlas, environment queries and ground shading. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biomes")
	FPWGClimateSettings Climate;

	/** Leave empty for the eight built-in regional biomes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biomes")
	TObjectPtr<UPWGBiomePalette> BiomePalette;

	/** Built surfaces for visual chunks and surface queries. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biomes")
	TObjectPtr<UPWGSurfaceLibrary> SurfaceLibrary;

	/** Universal surface material instance. Leave empty to use the original terrain material. Regenerate after edits. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biomes")
	TObjectPtr<UMaterialInterface> SurfaceMaterial;

	/** Shared layer controls. Regenerate after editing to refresh surfaces and foliage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Environment")
	TObjectPtr<UPWGEnvironmentLayers> EnvironmentLayers;

	/** Optional linear red wetness field. UV (0,0) is WetnessOrigin, and UVs increase along world X and Y. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Environment|Hydrology")
	TObjectPtr<UTexture> WetnessMask;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Environment|Hydrology", meta=(Units="cm"))
	FVector2D WetnessOrigin = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Environment|Hydrology", meta=(Units="cm"))
	FVector2D WetnessExtent = FVector2D(100000.,100000.);

	/** Bind a linear texture or render target for loaded and future chunks. Null clears it. Coordinates are cm. */
	UFUNCTION(BlueprintCallable, Category="PWG|Environment")
	bool SetWetnessField(UTexture* Mask, FVector2D OriginCm, FVector2D SizeCm);

	/** Rebuild terrain after changing the surface grid, palette or library. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biomes")
	FPWGSurfaceBlendSettings SurfaceBlend;

	/** Resolve an active biome by name. Returns null for unknown biomes or no library. */
	UFUNCTION(BlueprintPure, Category="PWG|Surfaces")
	UPWGSurfaceDefinition* ResolveBiomeSurface(FName BiomeId) const;

	/** Influence of biome tints on the ground layer. Regenerate terrain after editing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biomes", meta=(ClampMin="0", ClampMax="1"))
	float BiomeTintStrength = 0.75f;

	FPWGBiomeSampler MakeBiomeSampler() const;

	/** Capture immutable worker inputs, excluding actor and asset references. */
	FPWGBiomePreview MakeBiomePreview() const;

	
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
	APWGTerrainChunk* GetChunkAtCoordinate(const FIntPoint& ChunkCoord) const;

	UFUNCTION(BlueprintPure, Category = "Terrain")
	APWGTerrainChunk* GetChunkAtLocation(const FVector& WorldLocation) const;

	UFUNCTION(BlueprintPure, Category = "Terrain|Readiness")
	bool IsChunkReady(const FIntPoint& ChunkCoord, ETerrainReadinessType ReadinessType) const;

	UFUNCTION(BlueprintPure, Category = "Terrain|Readiness")
	bool IsLocationReady(const FVector& WorldLocation, ETerrainReadinessType ReadinessType) const;

	UFUNCTION(BlueprintPure, Category = "Terrain|Readiness")
	bool IsAreaReady(const FVector& WorldLocation, float Radius, ETerrainReadinessType ReadinessType) const;
	
	UFUNCTION(BlueprintPure, Category = "Terrain|Readiness")
	FTerrainReadinessProgress GetAreaReadinessProgress(const FVector& WorldLocation, float Radius, ETerrainReadinessType ReadinessType) const;
	
	UPROPERTY(BlueprintAssignable, Category = "Terrain|Readiness",
		meta = (ToolTip = "Fires once when all chunks in a readiness request satisfy its requested readiness type."))
	FOnTerrainAreaReady OnTerrainAreaReady;

	UPROPERTY(BlueprintAssignable, Category = "Terrain|Readiness",
		meta = (ToolTip = "Fires when a readiness request is first evaluated or its ready chunk count changes."))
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

	/** Original procedural surface before registered edits. */
	UFUNCTION(BlueprintCallable, Category="Terrain|Data Access|Procedural")
	bool TryEvaluateOriginalSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData) const;

	void RefreshModifiedHeights(const FBox2D& Previous, const FBox2D& Current,
	const FBox2D& PreviousMask, const FBox2D& CurrentMask);
	void RefreshModifierAreas(TConstArrayView<FBox2D> Heights, TConstArrayView<FBox2D> Masks);

	UFUNCTION(BlueprintCallable, Category = "Terrain|Data Access")
	bool TryGetOrEvaluateTerrainSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData) const;

	/** Sample terrain and climate at world XY in cm without requesting chunks. False clears the result. */
	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "Terrain|Environment")
	bool TryGetEnvironmentData(const FVector2D& WorldLocation, FPWGEnvironmentData& OutEnvironment, EPWGEnvironmentQueryMode Mode = EPWGEnvironmentQueryMode::PreferLoaded) const;
	
	void BuildDebugSnapshot(FTerrainDebugSnapshot& OutSnapshot) const;
	
	UFUNCTION(BlueprintPure, Category = "Terrain|Debug")
	UPWGTerrainDebugComponent* GetTerrainDebugComponent() const {return TerrainDebugComponent.Get();}
	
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
	friend struct FPWGHeightEdits;
	friend class APWGTerrainChunk;
	TSet<FIntPoint> PendingHeightChunks;
	TMap<TWeakObjectPtr<APWGTerrainChunk>, uint64> CollisionWork;
	uint64 CollisionBudgetFrame = MAX_uint64;
	double CollisionSpentMs = 0;
	void PublishHeightGroups();
	bool EvaluateSurfaceInternal(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData, bool bModified, FGuid IgnoreId = FGuid()) const;
	friend class FPWGEnvironmentQueryTest;
	friend class FPWGHeightRefreshTest;
	friend class FPWGFoliageMaskTest;
	friend struct FPWGFoliageMask;
	friend class FPWGHeightEditTest;
	friend class FPWGFoundationTest;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Terrain|Debug",
		meta = (AllowPrivateAccess = "true",
			ToolTip = "Component that draws this manager's terrain debug overlay and surface inspector."))
	TObjectPtr<UPWGTerrainDebugComponent> TerrainDebugComponent;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain|LOD",
		meta = (AllowPrivateAccess = "true",
			ToolTip = "Distance thresholds and LODs for viewer-driven terrain. The first matching threshold in distance order selects the LOD."))
	TArray<FChunkLODSettings> LODSettings;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Collision",
		meta = (ClampMin = "0.0", AllowPrivateAccess = "true",
			ToolTip = "Maximum distance in centimetres from the viewer to a chunk's bounds for collision requests within the visual range."))
	float CollisionDistance = 36000.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain|Streaming",
		meta = (ClampMin = "0.0", AllowPrivateAccess = "true",
			ToolTip = "Viewer distance in centimetres beyond which chunks may be recycled. The effective range is at least the maximum view distance."))
	float RetentionDistance = 180000.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain",
		meta = (AllowPrivateAccess = "true",
			ToolTip = "Base noise, mesh, material, and collision settings shared by chunks managed by this actor."))
	FChunkGenerationParameters ChunkGenerationParameters;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain",
		meta = (AllowPrivateAccess = "true", ToolTip = "Curve asset used to shape terrain elevations from normalized noise."))
	TObjectPtr<UCurveFloat> HeightCurve;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain|Generation",
		meta = (ClampMin = "1", AllowPrivateAccess = "true",
			ToolTip = "Maximum outstanding noise tasks, including completed results waiting for submission."))
	int32 MaxConcurrentNoiseTasks = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain|Generation",
		meta = (ClampMin = "1", AllowPrivateAccess = "true",
			ToolTip = "Maximum outstanding visual mesh tasks, including completed results waiting for submission."))
	int32 MaxConcurrentMeshTasks = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain|Generation",
		meta = (ClampMin = "1", AllowPrivateAccess = "true",
			ToolTip = "Maximum outstanding collision mesh tasks, including completed results waiting for submission."))
	int32 MaxConcurrentCollisionTasks = 2;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain|Generation|Submission",
		meta = (ClampMin = "1", AllowPrivateAccess = "true",
			ToolTip = "Maximum number of completed terrain results to process per gameplay frame."))
	int32 MaxSubmissionsPerFrame = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain|Generation|Submission",
		meta = (ClampMin = "0.0", AllowPrivateAccess = "true",
			ToolTip = "Soft game-thread budget in milliseconds for processing results each gameplay frame. Zero removes the time limit."))
	float SubmissionTimeBudgetMs = 2.0f;

	/** Shared across all streamed terrain chunks. Zero time allows the full instance count. */
	UPROPERTY(EditAnywhere, Category="Terrain|Generation|Submission", meta=(ClampMin="0"))
	float GrassSubmissionBudgetMs = 1.5f;

	UPROPERTY(EditAnywhere, Category="Terrain|Generation|Submission", meta=(ClampMin="1"))
	int32 MaxGrassInstancesPerFrame = 4096;

	TSharedPtr<FPWGGrassBudget> GrassBudget;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain|Streaming",
		meta = (AllowPrivateAccess = "true", ToolTip = "Generation priority for terrain requested by the viewer's position."))
	ETerrainStreamingPriority CameraStreamingPriority = ETerrainStreamingPriority::Normal;
	
	TSharedPtr<FPWGTerrainGenerationScheduler, ESPMode::ThreadSafe> GenerationScheduler;
	
	float MaxViewDistance = 0;
	
	UPROPERTY(Transient, DuplicateTransient)
	TMap<FIntPoint, TObjectPtr<APWGTerrainChunk>> TerrainMap;
	
	UPROPERTY(Transient, DuplicateTransient)
	TArray<APWGTerrainChunk*> LastFrameVisibleTerrainChunks;
	
	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<APWGTerrainChunk>> ChunkPool;
	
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
	
	APWGTerrainChunk* AcquireChunk(const FIntPoint& ChunkCoord);
	
	UPROPERTY(Transient)
	APawn* Pawn = nullptr;
	
	UFUNCTION()
	void OnPossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);
	
	void InitializeLODSettings();
	int32 GetLODForDistanceSquared(double DistanceSquared) const;
	
	bool CanRecycleChunk(const APWGTerrainChunk* Chunk) const;
	void ReleaseChunk(APWGTerrainChunk* Chunk);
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
