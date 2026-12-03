// Developed by Neko Creative Technologies


#include "Generation/TerrainManager.h"

#include "EngineUtils.h"
#include "LogCategories.h"
#include "Curves/CurveFloat.h"
#include "Generation/TerrainChunk.h"


ATerrainManager::ATerrainManager()
{
	PrimaryActorTick.bCanEverTick = true;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ATerrainManager::BeginPlay()
{
	Super::BeginPlay();
	
	UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("ATerrainManager::BeginPlay - No valid world found"));
		return;
	}
	
	APlayerController* PlayerController = GetWorld()->GetFirstPlayerController();
	if (!IsValid(PlayerController))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("ATerrainManager::BeginPlay - No valid player controller found"));
		return;
	}
	
	Pawn = PlayerController->GetPawn();
	if (!IsValid(Pawn))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("ATerrainManager::BeginPlay - No valid pawn found"));
	}
	PlayerController->OnPossessedPawnChanged.AddUniqueDynamic(this, &ATerrainManager::OnPossessedPawnChanged);
	
	GenerateTerrainChunks();
}

void ATerrainManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PlayerController = World->GetFirstPlayerController())
		{
			PlayerController->OnPossessedPawnChanged.RemoveDynamic(this, &ATerrainManager::OnPossessedPawnChanged);
		}
	}

	if (GenerationScheduler.IsValid())
	{
		GenerationScheduler->ClearPendingTasks();
		GenerationScheduler.Reset();
	}

	ReadinessRequests.Empty();
	LastReportedReadyChunks.Empty();

	Pawn = nullptr;

	Super::EndPlay(EndPlayReason);
}

void ATerrainManager::OnPossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	Pawn = NewPawn;
}

void ATerrainManager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	
	UpdateTerrain();
}

void ATerrainManager::GenerateTerrainChunks()
{
	InitializeLODSettings();
	
	ChunkGenerationParameters.HeightCurve = HeightCurve ? HeightCurve->FloatCurve : FRichCurve();
	
	ClearTerrainChunks();
	UpdateTerrain();
}

void ATerrainManager::UpdateTerrain()
{
	if (!GenerationScheduler.IsValid())
	{
		GenerationScheduler = MakeShared<FTerrainGenerationScheduler, ESPMode::ThreadSafe>();
	}

	GenerationScheduler->SetConcurrencyLimits(MaxConcurrentNoiseTasks, MaxConcurrentMeshTasks, MaxConcurrentCollisionTasks);

	const bool bUseSubmissionBudget = GetWorld() && GetWorld()->IsGameWorld();

	GenerationScheduler->SetSubmissionBudget(MaxSubmissionsPerFrame, SubmissionTimeBudgetMs, bUseSubmissionBudget);

	PawnLocation = GetPawnLocation();

	GenerationScheduler->SetViewerPosition(FVector2D(PawnLocation.X, PawnLocation.Y));

	RecycleDistantChunks();
	GenerateMissingChunks();
	UpdateChunkVisibility();

	GenerationScheduler->ProcessCompletedResults();
	GenerationScheduler->Pump();

	UpdateReadinessRequests();
}

void ATerrainManager::GenerateMissingChunks()
{
	if (!GetWorld() || LODSettings.IsEmpty())
	{
		return;
	}

	const double ChunkWorldSize = ChunkGenerationParameters.GetChunkWorldSize();

	if (!FMath::IsFinite(ChunkWorldSize) || ChunkWorldSize <= 0.0)
	{
		return;
	}

	const int32 ChunkViewRadius = FMath::CeilToInt(MaxViewDistance / ChunkWorldSize);
	const FIntPoint CurrentChunkCoord = GetChunkCoordinate(PawnLocation);

	for (int32 Y = -ChunkViewRadius; Y <= ChunkViewRadius; Y++)
	{
		for (int32 X = -ChunkViewRadius; X <= ChunkViewRadius; X++)
		{
			const FIntPoint ChunkCoord = CurrentChunkCoord + FIntPoint(X, Y);

			if (IsValid(GetChunkAtCoordinate(ChunkCoord)))
			{
				continue;
			}

			ATerrainChunk* Chunk = AcquireChunk(ChunkCoord);

			if (!IsValid(Chunk))
			{
				continue;
			}

			TerrainMap.Add(ChunkCoord, Chunk);

			Chunk->GenerateChunk();
		}
	}
}

void ATerrainManager::ClearTerrainChunks()
{
	if (!GetWorld())
	{
		return;
	}

	if (GenerationScheduler.IsValid())
	{
		GenerationScheduler->ClearPendingTasks();
	}

	TArray<ATerrainChunk*> ChunksToDestroy;

	for (TActorIterator<ATerrainChunk> It(GetWorld()); It; ++It)
	{
		if (IsValid(*It) && It->GetOwner() == this)
		{
			ChunksToDestroy.Add(*It);
		}
	}

	for (ATerrainChunk* Chunk : ChunksToDestroy)
	{
		Chunk->Destroy();
	}

	TerrainMap.Empty();
	ChunkPool.Empty();
	LastFrameVisibleTerrainChunks.Empty();
}

FIntPoint ATerrainManager::GetChunkCoordinate(const FVector& WorldLocation) const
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

FVector ATerrainManager::GetChunkWorldLocation(const FIntPoint& ChunkCoord) const
{
	const double ChunkWorldSize = ChunkGenerationParameters.GetChunkWorldSize();

	return FVector(ChunkCoord.X * ChunkWorldSize, ChunkCoord.Y * ChunkWorldSize, 0.0);
}

ATerrainChunk* ATerrainManager::GetChunkAtCoordinate(const FIntPoint& ChunkCoord) const
{
	const TObjectPtr<ATerrainChunk>* Chunk = TerrainMap.Find(ChunkCoord);

	if (!Chunk || !IsValid(Chunk->Get()))
	{
		return nullptr;
	}

	return Chunk->Get();
}

ATerrainChunk* ATerrainManager::GetChunkAtLocation(const FVector& WorldLocation) const
{
	const double ChunkWorldSize = ChunkGenerationParameters.GetChunkWorldSize();

	if (!FMath::IsFinite(ChunkWorldSize) || ChunkWorldSize <= 0.0)
	{
		return nullptr;
	}

	return GetChunkAtCoordinate(GetChunkCoordinate(WorldLocation));
}

bool ATerrainManager::IsChunkReady(const FIntPoint& ChunkCoord, ETerrainReadinessType ReadinessType) const
{
	const ATerrainChunk* Chunk = GetChunkAtCoordinate(ChunkCoord);

	return IsValid(Chunk) && Chunk->IsReady(ReadinessType);
}

bool ATerrainManager::IsLocationReady(const FVector& WorldLocation, ETerrainReadinessType ReadinessType) const
{
	const ATerrainChunk* Chunk = GetChunkAtLocation(WorldLocation);

	return IsValid(Chunk) && Chunk->IsReady(ReadinessType);
}

bool ATerrainManager::IsAreaReady(const FVector& WorldLocation, float Radius, ETerrainReadinessType ReadinessType) const
{
	return GetAreaReadinessProgress(WorldLocation, Radius, ReadinessType).bIsReady;
}

FTerrainReadinessProgress ATerrainManager::GetAreaReadinessProgress(const FVector& WorldLocation, float Radius, ETerrainReadinessType ReadinessType) const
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

FGuid ATerrainManager::RequestAreaReadiness(const FVector& WorldLocation, float Radius, ETerrainReadinessType ReadinessType)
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

void ATerrainManager::UpdateReadinessRequests()
{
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

bool ATerrainManager::CancelAreaReadinessRequest(const FGuid& RequestID)
{
	LastReportedReadyChunks.Remove(RequestID);

	return ReadinessRequests.Remove(RequestID) > 0;
}

void ATerrainManager::UpdateChunkVisibility()
{
	const FVector2D ViewerPosition(PawnLocation.X, PawnLocation.Y);
	const double CollisionDistanceSquared = FMath::Square(static_cast<double>(CollisionDistance));

	for (const auto& Pair : TerrainMap)
	{
		ATerrainChunk* Chunk = Pair.Value;

		if (!IsValid(Chunk))
		{
			continue;
		}

		const double DistanceSquared = Chunk->GetSquaredDistanceToChunk(ViewerPosition);
		const int32 DesiredLOD = GetLODForDistanceSquared(DistanceSquared);
		const bool bVisible = DesiredLOD != INDEX_NONE;

		Chunk->SetChunkVisible(bVisible);

		if (bVisible)
		{
			Chunk->SetLOD(DesiredLOD);
		}

		const bool bNeedsCollision = bVisible && DistanceSquared <= CollisionDistanceSquared;

		Chunk->SetCollisionRequired(bNeedsCollision);
	}
}

FVector ATerrainManager::GetPawnLocation() const
{
	if (IsValid(Pawn))
	{
		return Pawn->GetActorLocation();
	}

	return GetActorLocation();
}

void ATerrainManager::InitializeLODSettings()
{
	MaxViewDistance = 0.f;

	if (LODSettings.IsEmpty())
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("ATerrainManager::InitializeLODSettings - No LOD settings defined"));
		return;
	}

	LODSettings.Sort([](const FChunkLODSettings& A, const FChunkLODSettings& B)
	{
		return A.VisibleDistanceThreshold < B.VisibleDistanceThreshold;
	});

	MaxViewDistance = FMath::Max(0.f, LODSettings.Last().VisibleDistanceThreshold);
}

int32 ATerrainManager::GetLODForDistanceSquared(double DistanceSquared) const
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

bool ATerrainManager::CanRecycleChunk(const ATerrainChunk* Chunk) const
{
	if (!IsValid(Chunk))
	{
		return false;
	}

	const FVector2D ViewerPosition(PawnLocation.X, PawnLocation.Y);

	const double EffectiveRetentionDistance = FMath::Max(RetentionDistance, MaxViewDistance);
	const double RetentionDistanceSquared = FMath::Square(EffectiveRetentionDistance);

	return Chunk->GetSquaredDistanceToChunk(ViewerPosition) > RetentionDistanceSquared;
}

void ATerrainManager::ReleaseChunk(ATerrainChunk* Chunk)
{
	if (!IsValid(Chunk))
	{
		return;
	}

	Chunk->ResetChunk();

	ChunkPool.Add(Chunk);

#if WITH_EDITOR
	Chunk->SetActorLabel(TEXT("TerrainChunk [Pooled]"));
#endif
}

void ATerrainManager::RecycleDistantChunks()
{
	for (auto It = TerrainMap.CreateIterator(); It; ++It)
	{
		ATerrainChunk* Chunk = It.Value().Get();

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

ATerrainChunk* ATerrainManager::AcquireChunk(const FIntPoint& ChunkCoord)
{
	const double ChunkWorldSize = ChunkGenerationParameters.GetChunkWorldSize();

	const FVector ChunkLocation(ChunkCoord.X * ChunkWorldSize, ChunkCoord.Y * ChunkWorldSize, 0.0);
	const FTransform ChunkTransform(FRotator::ZeroRotator, ChunkLocation);

	FChunkGenerationParameters ChunkParams = ChunkGenerationParameters;

	const double SampleSize = ChunkParams.MapChunkSize - 1;

	ChunkParams.NoiseGenerationParameters.Offset += FVector2D(ChunkCoord.X * SampleSize, -ChunkCoord.Y * SampleSize);

	ATerrainChunk* Chunk = nullptr;

	// Attempt to reuse an existing actor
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
		Chunk->SetActorTransform(ChunkTransform);
		Chunk->SetChunkParameters(ChunkParams);
	}
	else
	{
		FActorSpawnParameters SpawnParameters;

		SpawnParameters.Owner = this;
		SpawnParameters.bDeferConstruction = true;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		if (!GetWorld()->IsGameWorld())
		{
			SpawnParameters.ObjectFlags |= RF_Transient | RF_DuplicateTransient;
		}

		Chunk = GetWorld()->SpawnActor<ATerrainChunk>(ATerrainChunk::StaticClass(), ChunkTransform, SpawnParameters);

		if (!IsValid(Chunk))
		{
			return nullptr;
		}

		Chunk->SetChunkParameters(ChunkParams);
		Chunk->FinishSpawning(ChunkTransform);

		Chunk->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
	}

#if WITH_EDITOR
	Chunk->SetActorLabel(FString::Printf(TEXT("TerrainChunk [%d, %d]"), ChunkCoord.X, ChunkCoord.Y));
#endif

	Chunk->SetChunkVisible(false);
	Chunk->SetGenerationScheduler(GenerationScheduler);

	return Chunk;
}