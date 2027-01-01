// Developed by Neko Creative Technologies


#include "Terrain/Actors/PWGTerrainManager.h"
#include "Hydrology/PWGPublicationProfile.h"
#include "Hydrology/PWGHydrologyLibrary.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"
#include "Terrain/Modifiers/PWGHeightEdits.h"
#include "Terrain/Foliage/PWGGrassBuild.h"
#include "Biomes/PWGBiomeSampler.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ProfilingDebugging/MiscTrace.h"

#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "PWGLogCategories.h"
#include "Curves/CurveFloat.h"
#include "Terrain/Geometry/PWGTerrainCoordinateUtility.h"
#include "Terrain/Surface/PWGTerrainHeightEvaluator.h"
#include "Terrain/Surface/PWGTerrainTypeEvaluator.h"
#include "Terrain/Surface/PWGTerrainPalette.h"
#include "NoiseMap/PWGNoiseMap.h"
#include "Terrain/Actors/PWGTerrainChunk.h"
#include "ProceduralMeshComponent.h"
#include "Debug/PWGTerrainDebugSnapshot.h"
#include "Debug/PWGTerrainDebugComponent.h"
#include "Profiling/PWGTerrainProfilingScope.h"


FPWGBiomeSampler APWGTerrainManager::MakeBiomeSampler() const
{
	check(IsInGameThread());
	const auto* Palette = IsValid(BiomePalette.Get()) ? BiomePalette.Get() : GetDefault<UPWGBiomePalette>();
	return FPWGBiomeSampler(ChunkGenerationParameters.NoiseGenerationParameters.Seed, Climate, Palette->Biomes);
}

FPWGBiomePreview APWGTerrainManager::MakeBiomePreview() const
{
	check(IsInGameThread());
	const auto& P = ChunkGenerationParameters;
	const auto& Noise = P.NoiseGenerationParameters;
	return {MakeBiomeSampler(), FPWGTerrainNoiseSampler(Noise),
		HeightCurve ? HeightCurve->FloatCurve : P.HeightCurve, P.MapChunkSize, P.GetScaledCellSize(),
		P.GetScaledHeightMultiplier(), P.WaterLevel, Noise.bUseRegionalTerrain};
}

APWGTerrainManager::APWGTerrainManager()
{
	PrimaryActorTick.bCanEverTick = true;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	ModifierRegistry = CreateDefaultSubobject<UPWGModifierRegistry>(TEXT("ModifierRegistry"));

	TerrainDebugComponent = CreateDefaultSubobject<UPWGTerrainDebugComponent>(TEXT("TerrainDebugComponent"));
}

void APWGTerrainManager::BeginPlay()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ManagerBeginPlay);
	Super::BeginPlay();
	
	if (bProfileOnBeginPlay)
	{
		StartProfiling();
	}
	
	UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("APWGTerrainManager::BeginPlay - No valid world found"));
		return;
	}
	
	APlayerController* PlayerController = GetWorld()->GetFirstPlayerController();
	if (!IsValid(PlayerController))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("APWGTerrainManager::BeginPlay - No valid player controller found"));
		return;
	}
	
	// BeginPlay can precede possession. GetPawnLocation uses the manager as
	// the initial streaming origin until the controller supplies a pawn.
	PlayerController->OnPossessedPawnChanged.AddUniqueDynamic(this, &APWGTerrainManager::OnPossessedPawnChanged);
	Pawn = PlayerController->GetPawn();
	if (!IsValid(Pawn))
	{
		UE_LOG(ProceduralWorldGeneration, Verbose, TEXT("Streaming from terrain manager until pawn possession"));
	}
	
	GenerateTerrainChunks();
}

void APWGTerrainManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ManagerEndPlay);
	StopTravelRequests();
	CancelRiverRequest();
	StopProfiling();
	TerrainProfiler.Reset();
	TerrainRequestTracker.Reset();
	
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PlayerController = World->GetFirstPlayerController())
		{
			PlayerController->OnPossessedPawnChanged.RemoveDynamic(this, &APWGTerrainManager::OnPossessedPawnChanged);
		}
	}

	if (GenerationScheduler.IsValid())
	{
		GenerationScheduler->ClearPendingTasks();
		GenerationScheduler.Reset();
	}

	ReadinessRequests.Empty();
	LastReportedReadyChunks.Empty();

	StreamingSourceOwners.Empty();
	StreamingSources.Empty();
	StreamingRequirements.Empty();

	Pawn = nullptr;

	Super::EndPlay(EndPlayReason);
}

void APWGTerrainManager::OnPossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	Pawn = NewPawn;
}

void APWGTerrainManager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	
	UpdateTerrain();
}

void APWGTerrainManager::GenerateTerrainChunks()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TerrainGeneration);
	PWG_PROFILE_SCOPE(TerrainProfiler, TerrainGeneration);
	InitializeLODSettings();

	ChunkGenerationParameters.HeightCurve = HeightCurve ? HeightCurve->FloatCurve : FRichCurve();

	InvalidateStreamingRequirements();

	ClearTerrainChunks();
	RefreshOceanAppearance();
	if (bEnableHydrology) RebuildRiverCarving();
	else ClearRiverCarving();
	UpdateTerrain();
}

void APWGTerrainManager::RefreshOceanAppearance()
{
	const auto* Ocean = bEnableHydrology && HydrologyLibrary ? HydrologyLibrary->Ocean.Get() : nullptr;
	OceanSurfaceMaterial = Ocean && Ocean->Appearance ? Ocean->Appearance->CreateSurfaceMaterial(this) : nullptr;
	for (const auto& Pair : TerrainMap)
	{
		auto* Chunk=Pair.Value.Get();
		if (!IsValid(Chunk)) continue;
		auto* Material=OceanSurfaceMaterial ? OceanSurfaceMaterial.Get() : ChunkGenerationParameters.WaterSurfaceMaterial.Get();
		Chunk->GenerationParameters.WaterSurfaceMaterial=Material;
		if (Chunk->bHasWater) Chunk->WaterMesh->SetMaterial(0,Material);
	}
}

void APWGTerrainManager::UpdateTerrain()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TerrainUpdate);
	PWG_PROFILE_SCOPE(TerrainProfiler, TerrainUpdate);
	
	InitializeGenerationScheduler();

	GenerationScheduler->SetConcurrencyLimits(MaxConcurrentNoiseTasks, MaxConcurrentMeshTasks, MaxConcurrentCollisionTasks);

	const bool bUseSubmissionBudget = GetWorld() && GetWorld()->IsGameWorld();

	GenerationScheduler->SetSubmissionBudget(MaxSubmissionsPerFrame, SubmissionTimeBudgetMs, bUseSubmissionBudget);

	PawnLocation = GetPawnLocation();

	CleanupInvalidStreamingSources();
	UpdateStreamingRequirements();

	RecycleDistantChunks();
	GenerateMissingChunks();
	UpdateChunkVisibility();

	GenerationScheduler->ProcessCompletedResults();
	PublishHeightGroups();
	GenerationScheduler->Pump();

	if (bUseSubmissionBudget)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_GrassStreaming);
		if (!GrassBudget) GrassBudget = MakeShared<FPWGGrassBudget>();
		auto& Budget = *GrassBudget;
		Budget.Outstanding.RemoveAllSwap([](const auto& Job) { return !Job.IsValid(); });
		Budget.Remaining = FMath::Max(1, MaxGrassInstancesPerFrame);
		Budget.Deadline = GrassSubmissionBudgetMs > 0.f
			? FPlatformTime::Seconds() + GrassSubmissionBudgetMs * .001 : MAX_dbl;
		for (const auto& Pair : TerrainMap)
		{
			if (!Budget.HasTime()) break;
			if (IsValid(Pair.Value)) Pair.Value->PumpGrass(Budget);
		}
	}

	UpdateReadinessRequests();
}

void APWGTerrainManager::EnsureChunkExists(const FIntPoint& ChunkCoord)
{
	if (IsValid(GetChunkAtCoordinate(ChunkCoord)))
	{
		return;
	}

	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkAssignment);
	PWG_PROFILE_CHUNK_SCOPE(TerrainProfiler, ChunkAssignment, ChunkCoord, INDEX_NONE, 0);

	APWGTerrainChunk* Chunk = AcquireChunk(ChunkCoord);

	if (!IsValid(Chunk))
	{
		return;
	}

	TerrainMap.Add(ChunkCoord, Chunk);

	Chunk->GenerateChunk();
}

void APWGTerrainManager::GenerateMissingChunks()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_MissingChunksGeneration);
	PWG_PROFILE_SCOPE(TerrainProfiler, MissingChunksGeneration);
	
	if (!GetWorld())
	{
		return;
	}

	const double ChunkWorldSize = ChunkGenerationParameters.GetChunkWorldSize();

	if (!FMath::IsFinite(ChunkWorldSize) || ChunkWorldSize <= 0.0)
	{
		return;
	}

	// Generate camera-required terrain.
	if (!LODSettings.IsEmpty())
	{
		const int32 ChunkViewRadius = FMath::CeilToInt(MaxViewDistance / ChunkWorldSize);
		const FIntPoint CurrentChunkCoord = GetChunkCoordinate(PawnLocation);

		for (int32 Y = -ChunkViewRadius; Y <= ChunkViewRadius; Y++)
		{
			for (int32 X = -ChunkViewRadius; X <= ChunkViewRadius; X++)
			{
				EnsureChunkExists(CurrentChunkCoord + FIntPoint(X, Y));
			}
		}
	}

	// Generate terrain required by gameplay streaming sources.
	for (const auto& Pair : StreamingRequirements)
	{
		EnsureChunkExists(Pair.Key);
	}
}

void APWGTerrainManager::ClearTerrainChunks()
{
	CancelRiverRequest();
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TerrainClear);
	PWG_PROFILE_SCOPE(TerrainProfiler, TerrainClear);

	if (!GetWorld())
	{
		return;
	}

	TRACE_BOOKMARK(TEXT("PWG TerrainClear.Begin manager=%s"), *GetPathName());
	if (GenerationScheduler.IsValid())
	{
		GenerationScheduler->ClearPendingTasks();
	}

	TArray<APWGTerrainChunk*> ChunksToDestroy;

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkDiscovery);
		PWG_PROFILE_SCOPE(TerrainProfiler, ChunkDiscovery);

		for (TActorIterator<APWGTerrainChunk> It(GetWorld()); It; ++It)
		{
			if (IsValid(*It) && It->GetOwner() == this)
			{
				ChunksToDestroy.Add(*It);
			}
		}
	}

	for (APWGTerrainChunk* Chunk : ChunksToDestroy)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkDestruction);
		PWG_PROFILE_CHUNK_SCOPE(TerrainProfiler, ChunkDestruction, Chunk->GetChunkCoordinate(), Chunk->GetCurrentLOD(), 0);

		Chunk->ApplyEditorTransactionPolicy();
		Chunk->Destroy();
	}

	TerrainMap.Empty();
	PendingHeightChunks.Reset();
	CollisionWork.Reset();
	DeferredCollisionWork = 0;
	ChunkPool.Empty();
	LastFrameVisibleTerrainChunks.Empty();
	TRACE_BOOKMARK(TEXT("PWG TerrainClear.End manager=%s"), *GetPathName());
}

FIntPoint APWGTerrainManager::GetChunkCoordinate(const FVector& WorldLocation) const
{
	const double ChunkWorldSize = ChunkGenerationParameters.GetChunkWorldSize();

	if (!FMath::IsFinite(ChunkWorldSize) || ChunkWorldSize <= 0.0)
	{
		return FIntPoint::ZeroValue;
	}

	return FIntPoint(
		FMath::RoundToInt(WorldLocation.X / ChunkWorldSize),
		FMath::RoundToInt(WorldLocation.Y / ChunkWorldSize));
}

FVector APWGTerrainManager::GetChunkWorldLocation(const FIntPoint& ChunkCoord) const
{
	const double ChunkWorldSize = ChunkGenerationParameters.GetChunkWorldSize();

	return FVector(ChunkCoord.X * ChunkWorldSize, ChunkCoord.Y * ChunkWorldSize, 0.0);
}

APWGTerrainChunk* APWGTerrainManager::GetChunkAtCoordinate(const FIntPoint& ChunkCoord) const
{
	const TObjectPtr<APWGTerrainChunk>* Chunk = TerrainMap.Find(ChunkCoord);

	if (!Chunk || !IsValid(Chunk->Get()))
	{
		return nullptr;
	}

	return Chunk->Get();
}

APWGTerrainChunk* APWGTerrainManager::GetChunkAtLocation(const FVector& WorldLocation) const
{
	const double ChunkWorldSize = ChunkGenerationParameters.GetChunkWorldSize();

	if (!FMath::IsFinite(ChunkWorldSize) || ChunkWorldSize <= 0.0)
	{
		return nullptr;
	}

	return GetChunkAtCoordinate(GetChunkCoordinate(WorldLocation));
}

bool APWGTerrainManager::IsChunkReady(const FIntPoint& ChunkCoord, ETerrainReadinessType ReadinessType) const
{
	const APWGTerrainChunk* Chunk = GetChunkAtCoordinate(ChunkCoord);

	return IsValid(Chunk) && Chunk->IsReady(ReadinessType);
}

bool APWGTerrainManager::IsLocationReady(const FVector& WorldLocation, ETerrainReadinessType ReadinessType) const
{
	const APWGTerrainChunk* Chunk = GetChunkAtLocation(WorldLocation);

	return IsValid(Chunk) && Chunk->IsReady(ReadinessType);
}

bool APWGTerrainManager::IsAreaReady(const FVector& WorldLocation, float Radius, ETerrainReadinessType ReadinessType) const
{
	return GetAreaReadinessProgress(WorldLocation, Radius, ReadinessType).bIsReady;
}

FTerrainReadinessProgress APWGTerrainManager::GetAreaReadinessProgress(const FVector& WorldLocation, float Radius, ETerrainReadinessType ReadinessType) const
{
	FTerrainReadinessProgress Result;

	const double ChunkWorldSize = ChunkGenerationParameters.GetChunkWorldSize();

	if (!FMath::IsFinite(ChunkWorldSize) || ChunkWorldSize <= 0.0 || !FMath::IsFinite(Radius) || Radius < 0.f)
	{
		return Result;
	}

	if (Radius == 0.f)
	{
		Result.RequiredChunks = 1;
		Result.ReadyChunks = IsLocationReady(WorldLocation, ReadinessType) ? 1 : 0;
		Result.UpdateProgress();

		return Result;
	}

	const FVector2D Center(WorldLocation.X, WorldLocation.Y);
	const double HalfSize = ChunkWorldSize * 0.5;
	const double RadiusSquared = FMath::Square(static_cast<double>(Radius));

	const int32 MinX = FMath::CeilToInt((Center.X - Radius - HalfSize) / ChunkWorldSize);
	const int32 MaxX = FMath::FloorToInt((Center.X + Radius + HalfSize) / ChunkWorldSize);
	const int32 MinY = FMath::CeilToInt((Center.Y - Radius - HalfSize) / ChunkWorldSize);
	const int32 MaxY = FMath::FloorToInt((Center.Y + Radius + HalfSize) / ChunkWorldSize);

	const FVector2D ChunkExtent(HalfSize, HalfSize);

	for (int32 Y = MinY; Y <= MaxY; Y++)
	{
		for (int32 X = MinX; X <= MaxX; X++)
		{
			const FIntPoint ChunkCoord(X, Y);
			const FVector2D ChunkCenter(X * ChunkWorldSize, Y * ChunkWorldSize);
			const FBox2D ChunkBounds(ChunkCenter - ChunkExtent, ChunkCenter + ChunkExtent);

			if (ChunkBounds.ComputeSquaredDistanceToPoint(Center) > RadiusSquared)
			{
				continue;
			}

			++Result.RequiredChunks;

			if (IsChunkReady(ChunkCoord, ReadinessType))
			{
				++Result.ReadyChunks;
			}
		}
	}

	Result.UpdateProgress();

	return Result;
}

FGuid APWGTerrainManager::RequestAreaReadiness(const FVector& WorldLocation, float Radius, ETerrainReadinessType ReadinessType)
{
	if (!FMath::IsFinite(Radius) || Radius < 0.f || WorldLocation.ContainsNaN())
	{
		return FGuid();
	}

	FTerrainReadinessRequest Request;

	Request.RequestID = FGuid::NewGuid();
	Request.WorldLocation = WorldLocation;
	Request.Radius = Radius;
	Request.ReadinessType = ReadinessType;

	const FGuid RequestID = Request.RequestID;

	ReadinessRequests.Add(RequestID, MoveTemp(Request));

	return RequestID;
}

void APWGTerrainManager::UpdateReadinessRequests()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ReadinessUpdate);
	PWG_PROFILE_SCOPE(TerrainProfiler, ReadinessUpdate);
	
	if (ReadinessRequests.IsEmpty() || bProcessingReadinessRequests)
	{
		return;
	}

	TGuardValue<bool> ProcessingGuard(bProcessingReadinessRequests, true);

	TArray<FGuid> RequestIDs;
	ReadinessRequests.GenerateKeyArray(RequestIDs);

	for (const FGuid& RequestID : RequestIDs)
	{
		const FTerrainReadinessRequest* Request = ReadinessRequests.Find(RequestID);

		if (!Request)
		{
			continue;
		}

		const FTerrainReadinessProgress Progress = GetAreaReadinessProgress(
			Request->WorldLocation,
			Request->Radius,
			Request->ReadinessType);

		const int32* LastReadyCount = LastReportedReadyChunks.Find(RequestID);

		if (!LastReadyCount || *LastReadyCount != Progress.ReadyChunks)
		{
			LastReportedReadyChunks.Add(RequestID, Progress.ReadyChunks);

			OnTerrainAreaProgressUpdated.Broadcast(RequestID, Progress);
		}

		if (Progress.bIsReady && ReadinessRequests.Contains(RequestID))
		{
			ReadinessRequests.Remove(RequestID);
			LastReportedReadyChunks.Remove(RequestID);

			OnTerrainAreaReady.Broadcast(RequestID, Progress);
		}
	}
}

bool APWGTerrainManager::CancelAreaReadinessRequest(const FGuid& RequestID)
{
	LastReportedReadyChunks.Remove(RequestID);

	return ReadinessRequests.Remove(RequestID) > 0;
}

void APWGTerrainManager::UpdateChunkVisibility()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkVisibilityUpdate);
	PWG_PROFILE_SCOPE(TerrainProfiler, ChunkVisibilityUpdate);
	
	const FVector2D ViewerPosition(PawnLocation.X, PawnLocation.Y);
	const double CollisionDistanceSquared = FMath::Square(static_cast<double>(CollisionDistance));

	for (const auto& Pair : TerrainMap)
	{
		APWGTerrainChunk* Chunk = Pair.Value;

		if (!IsValid(Chunk))
		{
			continue;
		}

		const double DistanceSquared = Chunk->GetSquaredDistanceToChunk(ViewerPosition);

		int32 DesiredLOD = GetLODForDistanceSquared(DistanceSquared);

		bool bNeedsNavigation = false;
		bool bNeedsVisual = DesiredLOD != INDEX_NONE;
		bool bNeedsCollision = bNeedsVisual && DistanceSquared <= CollisionDistanceSquared;

		if (const FChunkStreamingRequirements* Requirements = StreamingRequirements.Find(Pair.Key))
		{
			bNeedsCollision |= Requirements->bRequiresCollision;
			bNeedsNavigation = Requirements->bRequiresNavigation;

			if (Requirements->bRequiresVisual)
			{
				bNeedsVisual = true;

				DesiredLOD = DesiredLOD == INDEX_NONE
					? Requirements->VisualLOD
					: FMath::Min(DesiredLOD, Requirements->VisualLOD);
			}
		}

		Chunk->SetChunkVisible(bNeedsVisual);
		Chunk->SetLOD(DesiredLOD);
		Chunk->SetGrassDistanceSquared(DistanceSquared);
		Chunk->SetNavigationRequired(bNeedsNavigation);
		Chunk->SetCollisionRequired(bNeedsCollision);
	}
}

FVector APWGTerrainManager::GetPawnLocation() const
{
	if (IsValid(Pawn))
	{
		return Pawn->GetActorLocation();
	}

	return GetActorLocation();
}

void APWGTerrainManager::InitializeLODSettings()
{
	MaxViewDistance = 0.f;

	if (LODSettings.IsEmpty())
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("APWGTerrainManager::InitializeLODSettings - No LOD settings defined"));
		return;
	}

	LODSettings.Sort([](const FChunkLODSettings& A, const FChunkLODSettings& B)
	{
		return A.VisibleDistanceThreshold < B.VisibleDistanceThreshold;
	});

	MaxViewDistance = FMath::Max(0.f, LODSettings.Last().VisibleDistanceThreshold);
}

int32 APWGTerrainManager::GetLODForDistanceSquared(double DistanceSquared) const
{
	for (const FChunkLODSettings& Settings : LODSettings)
	{
		if (DistanceSquared <= FMath::Square(static_cast<double>(Settings.VisibleDistanceThreshold)))
		{
			return Settings.LODLevel;
		}
	}

	return INDEX_NONE;
}

bool APWGTerrainManager::CanRecycleChunk(const APWGTerrainChunk* Chunk) const
{
	if (!IsValid(Chunk))
	{
		return false;
	}

	if (StreamingRequirements.Contains(Chunk->GetChunkCoordinate()))
	{
		return false;
	}

	const FVector2D ViewerPosition(PawnLocation.X, PawnLocation.Y);

	const double EffectiveRetentionDistance = FMath::Max(RetentionDistance, MaxViewDistance);
	const double RetentionDistanceSquared = FMath::Square(EffectiveRetentionDistance);

	return Chunk->GetSquaredDistanceToChunk(ViewerPosition) > RetentionDistanceSquared;
}

void APWGTerrainManager::ReleaseChunk(APWGTerrainChunk* Chunk)
{
	if (!IsValid(Chunk))
	{
		return;
	}

	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkRelease);
	PWG_PROFILE_CHUNK_SCOPE(TerrainProfiler, ChunkRelease, Chunk->GetChunkCoordinate(), Chunk->GetCurrentLOD(), 0);

	Chunk->ApplyEditorTransactionPolicy();
	Chunk->ResetChunk();

	ChunkPool.Add(Chunk);

#if WITH_EDITOR
	if (const UWorld* World = GetWorld(); World && World->WorldType == EWorldType::Editor)
	{
		Chunk->SetActorLabel(TEXT("TerrainChunk [Pooled]"), false);
	}
#endif
}

void APWGTerrainManager::RecycleDistantChunks()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkRecycling);
	PWG_PROFILE_SCOPE(TerrainProfiler, ChunkRecycling);
	
	for (auto It = TerrainMap.CreateIterator(); It; ++It)
	{
		APWGTerrainChunk* Chunk = It.Value().Get();

		if (!IsValid(Chunk))
		{
			It.RemoveCurrent();
			continue;
		}

		if (!CanRecycleChunk(Chunk))
		{
			continue;
		}

		It.RemoveCurrent();

		ReleaseChunk(Chunk);
	}
}

APWGTerrainChunk* APWGTerrainManager::AcquireChunk(const FIntPoint& ChunkCoord)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkAcquisition);
	PWG_PROFILE_CHUNK_SCOPE(TerrainProfiler, ChunkAcquisition, ChunkCoord, INDEX_NONE, 0);

	const FVector ChunkLocation = GetChunkWorldLocation(ChunkCoord);
	const FTransform ChunkTransform(FRotator::ZeroRotator, ChunkLocation);

	const FChunkGenerationParameters ChunkParams = GetChunkGenerationParameters(ChunkCoord);

	APWGTerrainChunk* Chunk = nullptr;

	while (!ChunkPool.IsEmpty())
	{
		Chunk = ChunkPool.Pop(EAllowShrinking::No).Get();

		if (IsValid(Chunk))
		{
			break;
		}

		Chunk = nullptr;
	}

	if (IsValid(Chunk))
	{
		Chunk->ApplyEditorTransactionPolicy();
		Chunk->SetActorTransform(ChunkTransform);

		Chunk->SetGenerationScheduler(GenerationScheduler);
		Chunk->SetChunkCoordinate(ChunkCoord);
		Chunk->SetChunkParameters(ChunkParams);
	}
	else
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkSpawn);
		PWG_PROFILE_CHUNK_SCOPE(TerrainProfiler, ChunkSpawn, ChunkCoord, INDEX_NONE, 0);

		FActorSpawnParameters SpawnParameters;

		SpawnParameters.Owner = this;
		SpawnParameters.bDeferConstruction = true;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		UWorld* World = GetWorld();
		if (!World->IsGameWorld())
		{
			SpawnParameters.ObjectFlags |= RF_Transient | RF_DuplicateTransient;
		}

#if WITH_EDITOR
		if (World->WorldType == EWorldType::Editor || World->WorldType == EWorldType::PIE)
		{
			SpawnParameters.ObjectFlags &= ~RF_Transactional;
			// Clear the native component flags before spawn observers and initialization run.
			SpawnParameters.CustomPreSpawnInitialization = [](AActor* Actor)
			{
				CastChecked<APWGTerrainChunk>(Actor)->ApplyEditorTransactionPolicy();
			};
		}
#endif

		Chunk = World->SpawnActor<APWGTerrainChunk>(
			APWGTerrainChunk::StaticClass(),
			ChunkTransform,
			SpawnParameters);

		if (!IsValid(Chunk))
		{
			return nullptr;
		}

		Chunk->SetGenerationScheduler(GenerationScheduler);
		Chunk->SetChunkCoordinate(ChunkCoord);
		Chunk->SetChunkParameters(ChunkParams);

		Chunk->FinishSpawning(ChunkTransform);

		Chunk->ApplyEditorTransactionPolicy();
		Chunk->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
	}

#if WITH_EDITOR
	if (const UWorld* World = GetWorld(); World && World->WorldType == EWorldType::Editor)
	{
		Chunk->SetActorLabel(FString::Printf(TEXT("TerrainChunk [%d, %d]"), ChunkCoord.X, ChunkCoord.Y), false);
	}
#endif

	Chunk->SetChunkVisible(false);

	return Chunk;
}

bool APWGTerrainManager::IsValidStreamingSource(const FTerrainStreamingSource& Source) const
{
	return !Source.WorldLocation.ContainsNaN()
		&& FMath::IsFinite(Source.Radius)
		&& Source.Radius >= 0.f
		&& Source.VisualLOD >= 0
		&& Source.VisualLOD <= 6;
}

FGuid APWGTerrainManager::RegisterStreamingSource(const FTerrainStreamingSource& Source, AActor* SourceOwner)
{
	if (!IsValidStreamingSource(Source))
	{
		return FGuid();
	}

	if (SourceOwner && (!IsValid(SourceOwner) || SourceOwner->IsActorBeingDestroyed() || SourceOwner->GetWorld() != GetWorld()))
	{
		return FGuid();
	}

	const FGuid SourceID = FGuid::NewGuid();

	StreamingSources.Add(SourceID, Source);

	if (SourceOwner)
	{
		StreamingSourceOwners.Add(SourceID, TWeakObjectPtr<AActor>(SourceOwner));
	}

	InvalidateStreamingRequirements();

	return SourceID;
}

bool APWGTerrainManager::UpdateStreamingSource(const FGuid& SourceID, const FTerrainStreamingSource& Source)
{
	if (!IsValidStreamingSource(Source))
	{
		return false;
	}

	FTerrainStreamingSource* ExistingSource = StreamingSources.Find(SourceID);

	if (!ExistingSource)
	{
		return false;
	}

	if (ExistingSource->WorldLocation == Source.WorldLocation
		&& ExistingSource->Radius == Source.Radius
		&& ExistingSource->bRequiresVisual == Source.bRequiresVisual
		&& ExistingSource->bRequiresNavigation == Source.bRequiresNavigation
		&& ExistingSource->bRequiresCollision == Source.bRequiresCollision
		&& ExistingSource->VisualLOD == Source.VisualLOD
		&& ExistingSource->Priority == Source.Priority)
	{
		return true;
	}

	*ExistingSource = Source;

	InvalidateStreamingRequirements();

	return true;
}

bool APWGTerrainManager::UnregisterStreamingSource(const FGuid& SourceID)
{
	StreamingSourceOwners.Remove(SourceID);

	if (StreamingSources.Remove(SourceID) == 0)
	{
		return false;
	}

	InvalidateStreamingRequirements();

	return true;
}

bool APWGTerrainManager::TryGetNoiseValueAtLocation(const FVector2D& WorldLocation, float& OutNoiseValue) const
{
	OutNoiseValue = 0.f;

	if (WorldLocation.ContainsNaN())
	{
		return false;
	}

	const APWGTerrainChunk* Chunk = GetChunkAtLocation(FVector(WorldLocation.X, WorldLocation.Y, 0.0));

	if (!IsValid(Chunk))
	{
		return false;
	}

	return Chunk->TryGetNoiseValueAtLocation(WorldLocation, OutNoiseValue);
}

bool APWGTerrainManager::TryGetTerrainHeightAtLocation(const FVector2D& WorldLocation, float& OutHeight) const
{
	OutHeight = 0.f;

	if (WorldLocation.ContainsNaN())
	{
		return false;
	}

	const APWGTerrainChunk* Chunk = GetChunkAtLocation(FVector(WorldLocation.X, WorldLocation.Y, 0.0));

	if (!IsValid(Chunk))
	{
		return false;
	}

	return Chunk->TryGetTerrainHeightAtLocation(WorldLocation, OutHeight);
}

bool APWGTerrainManager::TryGetTerrainNormalAtLocation(const FVector2D& WorldLocation, FVector& OutNormal) const
{
	OutNormal = FVector::UpVector;

	if (WorldLocation.ContainsNaN())
	{
		return false;
	}

	const APWGTerrainChunk* Chunk = GetChunkAtLocation(FVector(WorldLocation.X, WorldLocation.Y, 0.0));

	if (!IsValid(Chunk))
	{
		return false;
	}

	return Chunk->TryGetTerrainNormalAtLocation(WorldLocation, OutNormal);
}

bool APWGTerrainManager::TryGetTerrainSlopeAtLocation(const FVector2D& WorldLocation, float& OutSlopeDegrees) const
{
	OutSlopeDegrees = 0.f;

	if (WorldLocation.ContainsNaN())
	{
		return false;
	}

	const APWGTerrainChunk* Chunk = GetChunkAtLocation(FVector(WorldLocation.X, WorldLocation.Y, 0.0));

	if (!IsValid(Chunk))
	{
		return false;
	}

	return Chunk->TryGetTerrainSlopeAtLocation(WorldLocation, OutSlopeDegrees);
}

bool APWGTerrainManager::TryGetTerrainSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_LoadedSurfaceEvaluation);
	PWG_PROFILE_SCOPE(TerrainProfiler, LoadedSurfaceEvaluation);

	OutSurfaceData = FTerrainSurfaceData();

	if (WorldLocation.ContainsNaN())
	{
		return false;
	}

	const APWGTerrainChunk* Chunk = GetChunkAtLocation(FVector(WorldLocation.X, WorldLocation.Y, 0.0));

	if (!IsValid(Chunk))
	{
		return false;
	}

	return Chunk->TryGetTerrainSurfaceData(WorldLocation, OutSurfaceData);
}

bool APWGTerrainManager::TryGetTerrainTypeAtLocation(const FVector2D& WorldLocation, FTerrainType& OutTerrainType) const
{
	OutTerrainType = FTerrainType();

	if (WorldLocation.ContainsNaN())
	{
		return false;
	}

	const APWGTerrainChunk* Chunk = GetChunkAtLocation(FVector(WorldLocation.X, WorldLocation.Y, 0.0));

	if (!IsValid(Chunk))
	{
		return false;
	}

	return Chunk->TryGetTerrainTypeAtLocation(WorldLocation, OutTerrainType);
}

bool APWGTerrainManager::TryEvaluateProceduralSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData) const
{
	return EvaluateSurfaceInternal(WorldLocation,OutSurfaceData,true);
}

bool APWGTerrainManager::TryEvaluateOriginalSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData) const
{
	return EvaluateSurfaceInternal(WorldLocation,OutSurfaceData,false);
}

void APWGTerrainManager::RefreshModifiedHeights(const FBox2D& Previous, const FBox2D& Current,
	const FBox2D& PreviousMask, const FBox2D& CurrentMask)
{
	check(IsInGameThread());
	const FBox2D Heights[] = {Previous,Current};
	const FBox2D Masks[] = {PreviousMask,CurrentMask};
	RefreshModifierAreas(Heights,Masks);
}

void APWGTerrainManager::RefreshModifierAreas(TConstArrayView<FBox2D> Heights, TConstArrayView<FBox2D> Masks)
{
	CSV_SCOPED_TIMING_STAT(PWGPublication, RefreshTerrain);
	check(IsInGameThread());
	if (TerrainMap.IsEmpty() || (Heights.IsEmpty() && Masks.IsEmpty())) return;
	auto Hits = [](TConstArrayView<FBox2D> Areas, const FBox2D& ChunkBounds)
	{
		for (const auto& Area : Areas)
			if (Area.bIsValid && Area.Intersect(ChunkBounds)) return true;
		return false;
	};
	// Include the one-sample normal halo. Adjacent chunks may share normals.
	const double Reach = ChunkGenerationParameters.GetChunkWorldSize()*.5 + ChunkGenerationParameters.GetScaledCellSize();
	bool bChanged = false;
	for (const auto& Pair : TerrainMap)
	{
		auto* Chunk = Pair.Value.Get();
		if (!IsValid(Chunk)) continue;
		const FVector2D XY(Chunk->GetActorLocation());
		const auto Bounds = FBox2D(XY,XY).ExpandBy(Reach);
		const bool bHeight = Hits(Heights,Bounds);
		if (!bHeight && !Hits(Masks,Chunk->GetChunkBounds())) continue;
		PendingHeightChunks.Add(Pair.Key);
		Chunk->BeginHeightRefresh(!bHeight);
		bChanged = true;
	}
	// Game worlds coalesce edits before the next scheduler pump. Editor worlds may not tick.
	if (bChanged && GenerationScheduler && !GetWorld()->IsGameWorld()) GenerationScheduler->Pump();
}

bool APWGTerrainManager::EvaluateSurfaceInternal(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData, bool bModified, FGuid IgnoreId) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ProceduralSurfaceEvaluation);
	PWG_PROFILE_SCOPE(TerrainProfiler, ProceduralSurfaceEvaluation);

	OutSurfaceData = FTerrainSurfaceData();

	const double ChunkWorldSize = ChunkGenerationParameters.GetChunkWorldSize();

	if (WorldLocation.ContainsNaN()
		|| !FMath::IsFinite(ChunkWorldSize)
		|| ChunkWorldSize <= 0.0
		|| ChunkGenerationParameters.MapChunkSize < 2)
	{
		return false;
	}

	const double ChunkX = WorldLocation.X / ChunkWorldSize;
	const double ChunkY = WorldLocation.Y / ChunkWorldSize;

	if (FMath::Abs(ChunkX) > MAX_int32 - 1.0 || FMath::Abs(ChunkY) > MAX_int32 - 1.0)
	{
		return false;
	}

	const FIntPoint ChunkCoord = GetChunkCoordinate(FVector(WorldLocation.X, WorldLocation.Y, 0.0));

	const FVector ChunkLocation = GetChunkWorldLocation(ChunkCoord);
	const FVector2D ChunkCenter(ChunkLocation.X, ChunkLocation.Y);

	FChunkGenerationParameters ChunkParams = GetChunkGenerationParameters(ChunkCoord);

	const int32 MapSize = ChunkParams.MapChunkSize;

	const float CellSize = ChunkParams.GetScaledCellSize();
	const float HeightMultiplier = ChunkParams.GetScaledHeightMultiplier();

	FVector2D SampleCoordinate;

	if (!FPWGTerrainCoordinateUtility::TryWorldToSampleCoordinate(
		WorldLocation,
		ChunkCenter,
		CellSize,
		MapSize,
		SampleCoordinate))
	{
		return false;
	}

	const FIntPoint StartSample(
		FMath::Clamp(FMath::FloorToInt(SampleCoordinate.X), 0, MapSize - 2),
		FMath::Clamp(FMath::FloorToInt(SampleCoordinate.Y), 0, MapSize - 2));

	const FVector2D WindowCoordinate(
		SampleCoordinate.X - StartSample.X,
		SampleCoordinate.Y - StartSample.Y);

	FNoiseMap SamplingWindow = FNoiseMap::GenerateSamplingWindow(
		MapSize,
		MapSize,
		StartSample,
		ChunkParams.NoiseGenerationParameters);

	if (!SamplingWindow.IsValid())
	{
		return false;
	}

	// Queries can precede GenerateTerrainChunks, which populates the chunk curve snapshot.
	const FRichCurve& TerrainHeightCurve = HeightCurve ? HeightCurve->FloatCurve : ChunkParams.HeightCurve;
	if (bModified && ModifierRegistry && ModifierRegistry->GetModifierCount())
	{
		if (HeightCurve) ChunkParams.HeightCurve = TerrainHeightCurve;
		if (auto Apply = FPWGHeightEdits::Capture(this,ChunkParams,ChunkLocation,StartSample,SamplingWindow.GetWidth(),IgnoreId))
			Apply(SamplingWindow);
	}

	float NoiseValue = 0.f;
	float LocalHeight = 0.f;

	FVector Normal = FVector::UpVector;

	if (!SamplingWindow.TrySampleValue(WindowCoordinate.X, WindowCoordinate.Y, NoiseValue))
	{
		return false;
	}

	if (!FPWGTerrainHeightEvaluator::TrySampleHeight(
		SamplingWindow,
		WindowCoordinate.X,
		WindowCoordinate.Y,
		HeightMultiplier,
		TerrainHeightCurve,
		LocalHeight))
	{
		return false;
	}

	if (!FPWGTerrainHeightEvaluator::TrySampleNormal(
		SamplingWindow,
		WindowCoordinate.X,
		WindowCoordinate.Y,
		CellSize,
		HeightMultiplier,
		TerrainHeightCurve,
		Normal))
	{
		return false;
	}

	const double WorldHeight = LocalHeight + ChunkLocation.Z;

	if (!FMath::IsFinite(WorldHeight) || FMath::Abs(WorldHeight) > TNumericLimits<float>::Max())
	{
		return false;
	}

	OutSurfaceData.ChunkCoordinate = ChunkCoord;
	OutSurfaceData.SampleCoordinate = SampleCoordinate;

	OutSurfaceData.NoiseValue = NoiseValue;
	OutSurfaceData.Height = static_cast<float>(WorldHeight);

	OutSurfaceData.WorldLocation = FVector(WorldLocation.X, WorldLocation.Y, WorldHeight);

	OutSurfaceData.Normal = Normal;

	OutSurfaceData.SlopeDegrees = FPWGTerrainHeightEvaluator::CalculateSlopeDegrees(Normal);
	OutSurfaceData.SlopePercentage = FPWGTerrainHeightEvaluator::CalculateSlopePercentage(Normal);

	if (IsValid(ChunkParams.TerrainPalette))
	{
		OutSurfaceData.bHasTerrainType = FPWGTerrainTypeEvaluator::TryEvaluateTerrainType(
			NoiseValue,
			ChunkParams.TerrainPalette->TerrainTypes,
			OutSurfaceData.TerrainType);
	}

	return true;
}

bool APWGTerrainManager::TryGetEnvironmentData(const FVector2D& WorldLocation, FPWGEnvironmentData& OutEnvironment, EPWGEnvironmentQueryMode Mode) const
{
	check(IsInGameThread());
	OutEnvironment = {};
	const double Size = ChunkGenerationParameters.GetChunkWorldSize();
	const float WaterLevel = ChunkGenerationParameters.WaterLevel;
	if (WorldLocation.ContainsNaN() || !FMath::IsFinite(Size) || Size <= 0 || !FMath::IsFinite(WaterLevel)
		|| WorldLocation.GetAbsMax() / Size > MAX_int32 - 1.0)
	{
		return false;
	}

	FTerrainSurfaceData Surface;
	bool bLoaded = false;
	switch (Mode)
	{
	case EPWGEnvironmentQueryMode::LoadedOnly:
	case EPWGEnvironmentQueryMode::PreferLoaded:
		bLoaded = TryGetTerrainSurfaceData(WorldLocation, Surface);
		if (!bLoaded && Mode == EPWGEnvironmentQueryMode::LoadedOnly) return false;
		break;
	case EPWGEnvironmentQueryMode::ProceduralOnly:
		break;
	default:
		return false;
	}
	if (!bLoaded && !TryEvaluateProceduralSurfaceData(WorldLocation, Surface)) return false;

	const float Altitude = (Surface.Height - WaterLevel) * .01f;
	if (!FMath::IsFinite(Altitude)) return false;
	const auto Sampler = MakeBiomeSampler();
	const auto Sample = Sampler.Evaluate(WorldLocation, Altitude);
	if (!FMath::IsFinite(Sample.Temperature) || !FMath::IsFinite(Sample.Precipitation) || !FMath::IsFinite(Sample.Moisture)) return false;

	OutEnvironment.Surface = MoveTemp(Surface);
	OutEnvironment.bFromLoadedChunk = bLoaded;
	OutEnvironment.AltitudeMetres = Altitude;
	OutEnvironment.Temperature = Sample.Temperature;
	OutEnvironment.Precipitation = Sample.Precipitation;
	OutEnvironment.Moisture = Sample.Moisture;
	const auto& Rules = Sampler.GetRules();
	if (Sample.Dominant != INDEX_NONE)
	{
		OutEnvironment.bHasBiome = true;
		OutEnvironment.DominantBiomeId = Rules[Sample.Dominant].Id;
		OutEnvironment.DominantWeight = Sample.Weights[Sample.Dominant];
	}
	if (Sample.Secondary != INDEX_NONE)
	{
		OutEnvironment.SecondaryBiomeId = Rules[Sample.Secondary].Id;
		OutEnvironment.SecondaryWeight = Sample.Weights[Sample.Secondary];
	}
	for (int32 I = 0; I < Rules.Num(); ++I)
	{
		if (Sample.Weights[I] > 0.f) OutEnvironment.BiomeWeights.Add(Rules[I].Id, Sample.Weights[I]);
	}
	return true;
}

bool APWGTerrainManager::TryGetOrEvaluateTerrainSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_SurfaceEvaluation);
	PWG_PROFILE_SCOPE(TerrainProfiler, SurfaceEvaluation);

	if (TryGetTerrainSurfaceData(WorldLocation, OutSurfaceData))
	{
		return true;
	}

	return TryEvaluateProceduralSurfaceData(WorldLocation, OutSurfaceData);
}

FTerrainGenerationPriority APWGTerrainManager::CalculateGenerationPriority(const FIntPoint& ChunkCoord, ETerrainGenerationTaskType TaskType) const
{
	const FBox2D ChunkBounds = GetChunkBounds(ChunkCoord);

	const FVector2D ViewerPosition(PawnLocation.X, PawnLocation.Y);
	const double CameraDistanceSquared = ChunkBounds.ComputeSquaredDistanceToPoint(ViewerPosition);

	FTerrainGenerationPriority BestPriority(ETerrainStreamingPriority::Low, CameraDistanceSquared);

	const int32 CameraLOD = GetLODForDistanceSquared(CameraDistanceSquared);
	const bool bCameraRequiresVisual = CameraLOD != INDEX_NONE;
	const bool bCameraRequiresCollision = bCameraRequiresVisual && CameraDistanceSquared <= FMath::Square(static_cast<double>(CollisionDistance));

	bool bHasRelevantSource = false;

	switch (TaskType)
	{
	case ETerrainGenerationTaskType::Noise:
	case ETerrainGenerationTaskType::Mesh:
		bHasRelevantSource = bCameraRequiresVisual;
		break;

	case ETerrainGenerationTaskType::Collision:
		bHasRelevantSource = bCameraRequiresCollision;
		break;

	default:
		return BestPriority;
	}

	if (bHasRelevantSource)
	{
		BestPriority = FTerrainGenerationPriority(CameraStreamingPriority, CameraDistanceSquared);
	}

	const FChunkStreamingRequirements* Requirements = StreamingRequirements.Find(ChunkCoord);

	if (!Requirements)
	{
		return BestPriority;
	}

	const FTerrainGenerationPriority* CachedPriority = nullptr;

	switch (TaskType)
	{
	case ETerrainGenerationTaskType::Noise:
		if (Requirements->bRequired)
		{
			CachedPriority = &Requirements->NoisePriority;
		}
		break;

	case ETerrainGenerationTaskType::Mesh:
		if (Requirements->bRequiresVisual)
		{
			CachedPriority = &Requirements->MeshPriority;
		}
		break;

	case ETerrainGenerationTaskType::Collision:
		if (Requirements->bRequiresCollision)
		{
			CachedPriority = &Requirements->CollisionPriority;
		}
		break;

	default:
		break;
	}

	if (CachedPriority && (!bHasRelevantSource || CachedPriority->IsHigherPriorityThan(BestPriority)))
	{
		return *CachedPriority;
	}

	return BestPriority;
}

void APWGTerrainManager::AddStreamingRequirements(const FTerrainStreamingSource& Source)
{
	const double ChunkWorldSize = ChunkGenerationParameters.GetChunkWorldSize();

	if (!FMath::IsFinite(ChunkWorldSize) || ChunkWorldSize <= 0.0 || !IsValidStreamingSource(Source))
	{
		return;
	}

	const FVector2D Center(Source.WorldLocation.X, Source.WorldLocation.Y);

	if (Source.Radius == 0.f)
	{
		const FIntPoint ChunkCoord = GetChunkCoordinate(Source.WorldLocation);

		FChunkStreamingRequirements& Requirements = StreamingRequirements.FindOrAdd(ChunkCoord);

		const FTerrainGenerationPriority SourcePriority(Source.Priority, 0.0);

		Requirements.bRequiresNavigation |= Source.bRequiresNavigation;
		Requirements.AddSource(Source.bRequiresVisual, Source.bRequiresCollision || Source.bRequiresNavigation, Source.VisualLOD, SourcePriority);

		return;
	}

	const double HalfSize = ChunkWorldSize * 0.5;
	const double RadiusSquared = FMath::Square(static_cast<double>(Source.Radius));

	const int32 MinX = FMath::CeilToInt((Center.X - Source.Radius - HalfSize) / ChunkWorldSize);
	const int32 MaxX = FMath::FloorToInt((Center.X + Source.Radius + HalfSize) / ChunkWorldSize);
	const int32 MinY = FMath::CeilToInt((Center.Y - Source.Radius - HalfSize) / ChunkWorldSize);
	const int32 MaxY = FMath::FloorToInt((Center.Y + Source.Radius + HalfSize) / ChunkWorldSize);

	for (int32 Y = MinY; Y <= MaxY; Y++)
	{
		for (int32 X = MinX; X <= MaxX; X++)
		{
			const FIntPoint ChunkCoord(X, Y);

			const FBox2D ChunkBounds = GetChunkBounds(ChunkCoord);

			const double DistanceSquared = ChunkBounds.ComputeSquaredDistanceToPoint(Center);

			if (DistanceSquared > RadiusSquared)
			{
				continue;
			}

			const FTerrainGenerationPriority SourcePriority(Source.Priority, DistanceSquared);

			FChunkStreamingRequirements& Requirements = StreamingRequirements.FindOrAdd(ChunkCoord);

			Requirements.bRequiresNavigation |= Source.bRequiresNavigation;
			Requirements.AddSource(Source.bRequiresVisual, Source.bRequiresCollision || Source.bRequiresNavigation, Source.VisualLOD, SourcePriority);
		}
	}
}

void APWGTerrainManager::UpdateStreamingRequirements()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_StreamingRequirementsUpdate);
	PWG_PROFILE_SCOPE(TerrainProfiler, StreamingRequirementsUpdate);
	
	if (!bStreamingRequirementsDirty)
	{
		return;
	}

	StreamingRequirements.Reset();

	for (const auto& Pair : StreamingSources)
	{
		AddStreamingRequirements(Pair.Value);
	}

	bStreamingRequirementsDirty = false;
}

void APWGTerrainManager::InitializeGenerationScheduler()
{
	if (GenerationScheduler.IsValid())
	{
		return;
	}

	GenerationScheduler = MakeShared<FPWGTerrainGenerationScheduler, ESPMode::ThreadSafe>();

	GenerationScheduler->SetProfiler(TerrainProfiler);
	GenerationScheduler->SetRequestTracker(TerrainRequestTracker);

	const TWeakObjectPtr<APWGTerrainManager> WeakThis(this);

	GenerationScheduler->SetPriorityProvider(
		[WeakThis](const FIntPoint& ChunkCoord, ETerrainGenerationTaskType TaskType)
		{
			const APWGTerrainManager* Manager = WeakThis.Get();

			if (!IsValid(Manager))
			{
				return FTerrainGenerationPriority();
			}

			return Manager->CalculateGenerationPriority(ChunkCoord, TaskType);
		});
}

FBox2D APWGTerrainManager::GetChunkBounds(const FIntPoint& ChunkCoord) const
{
	const double ChunkWorldSize = ChunkGenerationParameters.GetChunkWorldSize();
	const double HalfSize = ChunkWorldSize * 0.5;

	const FVector2D Center(ChunkCoord.X * ChunkWorldSize, ChunkCoord.Y * ChunkWorldSize);
	const FVector2D Extent(HalfSize, HalfSize);

	return FBox2D(Center - Extent, Center + Extent);
}

void APWGTerrainManager::CleanupInvalidStreamingSources()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_StreamingSourceCleanup);
	PWG_PROFILE_SCOPE(TerrainProfiler, StreamingSourceCleanup);
	
	for (auto It = StreamingSourceOwners.CreateIterator(); It; ++It)
	{
		const AActor* SourceOwner = It.Value().Get();

		if (IsValid(SourceOwner) && !SourceOwner->IsActorBeingDestroyed() && SourceOwner->GetWorld() == GetWorld())
		{
			continue;
		}

		if (StreamingSources.Remove(It.Key()) > 0)
		{
			InvalidateStreamingRequirements();
		}

		It.RemoveCurrent();
	}
}

void APWGTerrainManager::InvalidateStreamingRequirements()
{
	bStreamingRequirementsDirty = true;
}

FChunkGenerationParameters APWGTerrainManager::GetChunkGenerationParameters(const FIntPoint& ChunkCoord) const
{
	FChunkGenerationParameters ChunkParams = ChunkGenerationParameters;
	if (OceanSurfaceMaterial) ChunkParams.WaterSurfaceMaterial = OceanSurfaceMaterial;

	const double SampleSize = ChunkParams.MapChunkSize - 1;

	ChunkParams.NoiseGenerationParameters.Offset += FVector2D(
		ChunkCoord.X * SampleSize,
		-ChunkCoord.Y * SampleSize);

	return ChunkParams;
}

void APWGTerrainManager::BuildDebugSnapshot(FTerrainDebugSnapshot& OutSnapshot) const
{
	check(IsInGameThread());

	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_DebugSnapshotCreation);
	PWG_PROFILE_SCOPE(TerrainProfiler, DebugSnapshotCreation);

	OutSnapshot.ViewerLocation = PawnLocation;

	OutSnapshot.ChunkWorldSize = ChunkGenerationParameters.GetChunkWorldSize();

	OutSnapshot.MaxViewDistance = MaxViewDistance;
	OutSnapshot.RetentionDistance = FMath::Max(RetentionDistance, MaxViewDistance);
	OutSnapshot.CollisionDistance = CollisionDistance;

	OutSnapshot.AssignedChunkCount = 0;
	OutSnapshot.PooledChunkCount = 0;

	OutSnapshot.VisibleChunkCount = 0;
	OutSnapshot.NoiseReadyChunkCount = 0;
	OutSnapshot.VisualReadyChunkCount = 0;
	OutSnapshot.CollisionReadyChunkCount = 0;

	OutSnapshot.StreamingSourceCount = StreamingSources.Num();
	OutSnapshot.StreamingRequirementCount = StreamingRequirements.Num();
	OutSnapshot.ReadinessRequestCount = ReadinessRequests.Num();

	OutSnapshot.Chunks.Reset();
	OutSnapshot.Chunks.Reserve(TerrainMap.Num());

	OutSnapshot.StreamingSources.Reset();
	OutSnapshot.StreamingSources.Reserve(StreamingSources.Num());

	OutSnapshot.SchedulerData = FTerrainDebugSchedulerData();

	for (const auto& Pair : TerrainMap)
	{
		const APWGTerrainChunk* Chunk = Pair.Value.Get();

		if (!IsValid(Chunk))
		{
			continue;
		}

		FTerrainDebugChunkData& ChunkData = OutSnapshot.Chunks.AddDefaulted_GetRef();

		ChunkData.ChunkCoordinate = Pair.Key;
		ChunkData.WorldLocation = Chunk->GetActorLocation();
		ChunkData.Bounds = Chunk->GetChunkBounds();

		ChunkData.CurrentLOD = Chunk->GetCurrentLOD();
		ChunkData.DesiredLOD = Chunk->GetDesiredLOD();
		ChunkData.RequestedLOD = Chunk->GetRequestedLOD();

		ChunkData.bVisible = Chunk->IsChunkVisible();

		ChunkData.bNoiseReady = Chunk->IsNoiseReady();
		ChunkData.bVisualReady = Chunk->IsVisualReady();
		ChunkData.bCollisionReady = Chunk->IsCollisionReady();

		ChunkData.bNoiseRequested = Chunk->IsNoiseRequested();
		ChunkData.bCollisionRequested = Chunk->IsCollisionRequested();
		ChunkData.bCollisionRequired = Chunk->IsCollisionRequired();

		ChunkData.bRequiredByStreamingSource = StreamingRequirements.Contains(Pair.Key);

		++OutSnapshot.AssignedChunkCount;

		OutSnapshot.VisibleChunkCount += ChunkData.bVisible ? 1 : 0;
		OutSnapshot.NoiseReadyChunkCount += ChunkData.bNoiseReady ? 1 : 0;
		OutSnapshot.VisualReadyChunkCount += ChunkData.bVisualReady ? 1 : 0;
		OutSnapshot.CollisionReadyChunkCount += ChunkData.bCollisionReady ? 1 : 0;
	}

	for (const auto& Chunk : ChunkPool)
	{
		if (IsValid(Chunk.Get()))
		{
			++OutSnapshot.PooledChunkCount;
		}
	}

	for (const auto& Pair : StreamingSources)
	{
		FTerrainDebugStreamingSourceData& SourceData = OutSnapshot.StreamingSources.AddDefaulted_GetRef();

		SourceData.SourceID = Pair.Key;
		SourceData.Source = Pair.Value;
	}

	if (GenerationScheduler.IsValid())
	{
		FTerrainDebugSchedulerData& SchedulerData = OutSnapshot.SchedulerData;

		SchedulerData.PendingNoiseTasks = GenerationScheduler->GetPendingTaskCount(ETerrainGenerationTaskType::Noise);
		SchedulerData.PendingMeshTasks = GenerationScheduler->GetPendingTaskCount(ETerrainGenerationTaskType::Mesh);
		SchedulerData.PendingCollisionTasks = GenerationScheduler->GetPendingTaskCount(ETerrainGenerationTaskType::Collision);

		SchedulerData.ActiveNoiseTasks = GenerationScheduler->GetActiveTaskCount(ETerrainGenerationTaskType::Noise);
		SchedulerData.ActiveMeshTasks = GenerationScheduler->GetActiveTaskCount(ETerrainGenerationTaskType::Mesh);
		SchedulerData.ActiveCollisionTasks = GenerationScheduler->GetActiveTaskCount(ETerrainGenerationTaskType::Collision);

		SchedulerData.CompletedResults = GenerationScheduler->GetCompletedResultCount();
	}
}

FTerrainProfilerPtr APWGTerrainManager::GetTerrainProfiler() const
{
	return TerrainProfiler;
}

FTerrainRequestTrackerPtr APWGTerrainManager::GetTerrainRequestTracker() const
{
	check(IsInGameThread());
	return TerrainRequestTracker;
}

void APWGTerrainManager::StartProfiling()
{
	check(IsInGameThread());

	if (!TerrainProfiler.IsValid())
	{
		TerrainProfiler = MakeShared<FPWGTerrainProfiler, ESPMode::ThreadSafe>(ProfilingHistoryCapacity);
	}

	const uint64 PreviousToken = TerrainProfiler->GetRecordingToken();
	TerrainProfiler->StartRecording();

	const uint64 CurrentToken = TerrainProfiler->GetRecordingToken();
	if (CurrentToken != 0 && (CurrentToken != PreviousToken || !TerrainRequestTracker.IsValid()))
	{
		TerrainRequestTracker = MakeShared<FPWGTerrainRequestTracker, ESPMode::ThreadSafe>(ProfilingHistoryCapacity);
	}

	if (GenerationScheduler.IsValid())
	{
		GenerationScheduler->SetProfiler(TerrainProfiler);
		GenerationScheduler->SetRequestTracker(TerrainRequestTracker);
	}
}

void APWGTerrainManager::StopProfiling()
{
	check(IsInGameThread());

	if (TerrainProfiler.IsValid())
	{
		TerrainProfiler->StopRecording();
	}
}

void APWGTerrainManager::ResetProfiling()
{
	check(IsInGameThread());

	if (TerrainProfiler.IsValid())
	{
		TerrainProfiler->Reset();

		if (TerrainProfiler->GetRecordingToken() != 0)
		{
			TerrainRequestTracker = MakeShared<FPWGTerrainRequestTracker, ESPMode::ThreadSafe>(ProfilingHistoryCapacity);
			if (GenerationScheduler.IsValid())
			{
				GenerationScheduler->SetRequestTracker(TerrainRequestTracker);
			}
		}
	}
}

bool APWGTerrainManager::IsProfilingEnabled() const
{
	return TerrainProfiler.IsValid() && TerrainProfiler->IsEnabled();
}

void APWGTerrainManager::BuildProfilingSnapshot(FTerrainProfilingSnapshot& OutSnapshot) const
{
	check(IsInGameThread());

	if (TerrainProfiler.IsValid())
	{
		TerrainProfiler->BuildSnapshot(OutSnapshot);

		return;
	}

	OutSnapshot.Reset();
}

uint64 APWGTerrainManager::GetContainerAllocatedBytes() const
{
	check(IsInGameThread());

	return static_cast<uint64>(TerrainMap.GetAllocatedSize())
		+ static_cast<uint64>(ChunkPool.GetAllocatedSize())
		+ static_cast<uint64>(LastFrameVisibleTerrainChunks.GetAllocatedSize())
		+ static_cast<uint64>(LODSettings.GetAllocatedSize())
		+ static_cast<uint64>(StreamingSources.GetAllocatedSize())
		+ static_cast<uint64>(StreamingSourceOwners.GetAllocatedSize())
		+ static_cast<uint64>(StreamingRequirements.GetAllocatedSize())
		+ static_cast<uint64>(ReadinessRequests.GetAllocatedSize())
		+ static_cast<uint64>(LastReportedReadyChunks.GetAllocatedSize());
}

void APWGTerrainManager::BuildMemorySnapshot(FTerrainMemorySnapshot& OutSnapshot) const
{
	check(IsInGameThread());

	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_MemorySnapshotCreation);
	PWG_PROFILE_SCOPE(TerrainProfiler, MemorySnapshotCreation);

	OutSnapshot.Reset();

	OutSnapshot.TimestampSeconds = FPlatformTime::Seconds();

	for (const auto& Pair : TerrainMap)
	{
		const APWGTerrainChunk* Chunk = Pair.Value.Get();

		if (!IsValid(Chunk))
		{
			continue;
		}

		FTerrainChunkMemoryData ChunkMemory;

		Chunk->BuildMemorySnapshot(ChunkMemory);

		OutSnapshot.AssignedChunks.Accumulate(ChunkMemory);

		++OutSnapshot.AssignedChunkCount;
	}

	for (const auto& ChunkPtr : ChunkPool)
	{
		const APWGTerrainChunk* Chunk = ChunkPtr.Get();

		if (!IsValid(Chunk))
		{
			continue;
		}

		FTerrainChunkMemoryData ChunkMemory;

		Chunk->BuildMemorySnapshot(ChunkMemory);

		OutSnapshot.PooledChunks.Accumulate(ChunkMemory);

		++OutSnapshot.PooledChunkCount;
	}

	OutSnapshot.ManagerContainerBytes = GetContainerAllocatedBytes();

	if (GenerationScheduler.IsValid())
	{
		OutSnapshot.SchedulerContainerBytes =
			GenerationScheduler->GetContainerAllocatedBytes();

		GenerationScheduler->BuildAsyncMemorySnapshot(
			OutSnapshot.AsyncMemory);
	}

	if (TerrainProfiler.IsValid())
	{
		OutSnapshot.ProfilerAllocatedBytes =
			TerrainProfiler->GetAllocatedBytes();
	}

	if (TerrainRequestTracker.IsValid())
	{
		OutSnapshot.ProfilerAllocatedBytes += TerrainRequestTracker->GetAllocatedBytes();
	}
}

void APWGTerrainManager::PrintMemoryStatistics() const
{
	FTerrainMemorySnapshot Snapshot;

	BuildMemorySnapshot(Snapshot);

	auto LogMemoryEntry = [](const TCHAR* Name, uint64 Bytes)
	{
		UE_LOG(
			LogTemp,
			Display,
			TEXT("%-32s | %10.3f MiB | %llu bytes"),
			Name,
			static_cast<double>(Bytes) / (1024.0 * 1024.0),
			static_cast<unsigned long long>(Bytes));
	};

	auto LogAsyncMemory = [&Snapshot](const TCHAR* Name, ETerrainAsyncMemoryCategory Category)
	{
		const FTerrainAsyncMemoryStatistics& Statistics =
			Snapshot.AsyncMemory.GetStatistics(Category);

		UE_LOG(
			LogTemp,
			Display,
			TEXT("%-32s | Current: %8.3f MiB | Peak: %8.3f MiB | Active: %llu | Total payloads: %llu"),
			Name,
			static_cast<double>(Statistics.CurrentBytes) / (1024.0 * 1024.0),
			static_cast<double>(Statistics.PeakBytes) / (1024.0 * 1024.0),
			static_cast<unsigned long long>(Statistics.ActivePayloads),
			static_cast<unsigned long long>(Statistics.TotalRegisteredPayloads));
	};

	UE_LOG(LogTemp, Display, TEXT("========== PWG MEMORY =========="));

	UE_LOG(LogTemp, Display, TEXT("Assigned chunks: %d"), Snapshot.AssignedChunkCount);

	UE_LOG(LogTemp, Display, TEXT("Pooled chunks: %d"), Snapshot.PooledChunkCount);

	UE_LOG(LogTemp, Display, TEXT(""));

	LogMemoryEntry(TEXT("Assigned chunks"), Snapshot.GetAssignedChunkBytes());

	LogMemoryEntry(TEXT("Pooled chunks"), Snapshot.GetPooledChunkBytes());

	LogMemoryEntry(TEXT("Noise values and colors"), Snapshot.GetTotalNoiseBytes());

	LogMemoryEntry(TEXT("Visual mesh buffers"), Snapshot.GetTotalVisualMeshBytes());

	LogMemoryEntry(TEXT("Collision mesh buffers"), Snapshot.GetTotalCollisionMeshBytes());

	LogMemoryEntry(
		TEXT("Cached mesh arrays"),
		Snapshot.AssignedChunks.CachedMeshDataBytes
		+ Snapshot.PooledChunks.CachedMeshDataBytes);

	LogMemoryEntry(TEXT("Manager containers"), Snapshot.ManagerContainerBytes);

	LogMemoryEntry(TEXT("Scheduler containers"), Snapshot.SchedulerContainerBytes);

	LogMemoryEntry(TEXT("Profiler arrays"), Snapshot.ProfilerAllocatedBytes);

	UE_LOG(LogTemp, Display, TEXT(""));
	UE_LOG(LogTemp, Display, TEXT("ASYNCHRONOUS PAYLOADS"));

	LogAsyncMemory(TEXT("Visual mesh worker input"), ETerrainAsyncMemoryCategory::VisualMeshWorkerInput);

	LogAsyncMemory(TEXT("Collision worker input"), ETerrainAsyncMemoryCategory::CollisionWorkerInput);

	LogAsyncMemory(TEXT("Noise results"), ETerrainAsyncMemoryCategory::NoiseResult);

	LogAsyncMemory(TEXT("Visual mesh results"), ETerrainAsyncMemoryCategory::VisualMeshResult);

	LogAsyncMemory(TEXT("Collision results"), ETerrainAsyncMemoryCategory::CollisionResult);

	LogAsyncMemory(TEXT("Texture upload buffers"), ETerrainAsyncMemoryCategory::TextureUploadBuffer);

	UE_LOG(LogTemp, Display, TEXT(""));

	LogMemoryEntry(TEXT("Resident measured allocations"), Snapshot.GetTotalResidentMeasuredBytes());

	LogMemoryEntry(TEXT("Current async allocations"), Snapshot.GetTotalAsyncBytes());

	LogMemoryEntry(TEXT("Peak async allocations"), Snapshot.GetPeakAsyncBytes());

	LogMemoryEntry(TEXT("Total measured allocations"), Snapshot.GetTotalMeasuredBytes());

	LogMemoryEntry(TEXT("Estimated texture payload"), Snapshot.GetTotalEstimatedTextureBytes());

	UE_LOG(
		LogTemp,
		Display,
		TEXT("Active async payloads: %llu"),
		static_cast<unsigned long long>(Snapshot.AsyncMemory.Total.ActivePayloads));

	UE_LOG(
		LogTemp,
		Display,
		TEXT("Total registered async payloads: %llu"),
		static_cast<unsigned long long>(Snapshot.AsyncMemory.Total.TotalRegisteredPayloads));

	UE_LOG(
		LogTemp,
		Display,
		TEXT("Visual vertices: %llu"),
		static_cast<unsigned long long>(
			Snapshot.AssignedChunks.VisualMesh.VertexCount
			+ Snapshot.PooledChunks.VisualMesh.VertexCount));

	UE_LOG(
		LogTemp,
		Display,
		TEXT("Visual triangles: %llu"),
		static_cast<unsigned long long>(
			Snapshot.AssignedChunks.VisualMesh.GetTriangleCount()
			+ Snapshot.PooledChunks.VisualMesh.GetTriangleCount()));

	UE_LOG(
		LogTemp,
		Display,
		TEXT("Collision triangles: %llu"),
		static_cast<unsigned long long>(
			Snapshot.AssignedChunks.CollisionMesh.GetTriangleCount()
			+ Snapshot.PooledChunks.CollisionMesh.GetTriangleCount()));

	UE_LOG(LogTemp, Display, TEXT("================================"));
}

void APWGTerrainManager::PrintProfilingStatistics() const
{
	FTerrainProfilingSnapshot Snapshot;

	BuildProfilingSnapshot(Snapshot);

	if (Snapshot.TotalSamples == 0)
	{
		UE_LOG(LogTemp, Display, TEXT("PWG Profiling: No measurements available."));

		return;
	}

	UE_LOG(LogTemp, Display, TEXT("========== PWG PROFILING =========="));

	UE_LOG(LogTemp, Display, TEXT("Recording enabled: %s"), Snapshot.bEnabled ? TEXT("Yes") : TEXT("No"));

	UE_LOG(LogTemp, Display, TEXT("Recording duration: %.2f seconds"), Snapshot.DurationSeconds);

	UE_LOG(LogTemp, Display, TEXT("Total recorded samples: %llu"), static_cast<unsigned long long>(Snapshot.TotalSamples));

	UE_LOG(LogTemp, Display, TEXT("Stored history samples: %d"), Snapshot.StoredSamples);

	UE_LOG(LogTemp, Display, TEXT("Overwritten samples: %llu"), static_cast<unsigned long long>(Snapshot.OverwrittenSamples));

	UE_LOG(LogTemp, Display, TEXT(""));

	for (int32 Index = 0; Index < static_cast<int32>(ETerrainProfilingOperation::Count); ++Index)
	{
		const ETerrainProfilingOperation Operation = static_cast<ETerrainProfilingOperation>(Index);

		const FTerrainProfilingStatistics* Statistics = Snapshot.FindStatistics(Operation);

		if (!Statistics || !Statistics->HasSamples())
		{
			continue;
		}

		UE_LOG(
			LogTemp,
			Display,
			TEXT("%-32s | Count: %8llu | Avg: %9.4f ms | Min: %9.4f ms | Max: %9.4f ms | Total: %12.4f ms"),
			GetTerrainProfilingOperationName(Operation),
			static_cast<unsigned long long>(Statistics->SampleCount),
			Statistics->GetAverageDurationMs(),
			Statistics->MinDurationMs,
			Statistics->MaxDurationMs,
			Statistics->TotalDurationMs);
	}

	UE_LOG(LogTemp, Display, TEXT("==================================="));
}
