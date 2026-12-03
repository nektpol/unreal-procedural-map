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
	PawnLocation = GetPawnLocation();

	GenerateMissingChunks();
	UpdateChunkVisibility();
}
void ATerrainManager::GenerateMissingChunks()
{
	if (!GetWorld() || ChunkGenerationParameters.MapChunkSize < 2 || ChunkGenerationParameters.CellSize <= 0.f)
	{
		return;
	}

	const double ChunkWorldSize = ChunkGenerationParameters.GetChunkWorldSize();
	const int32 ChunksVisibleInViewDst = FMath::CeilToInt(MaxViewDistance / ChunkWorldSize);

	const int32 CurrentChunkCoordX = FMath::RoundToInt(PawnLocation.X / ChunkWorldSize);
	const int32 CurrentChunkCoordY = FMath::RoundToInt(PawnLocation.Y / ChunkWorldSize);

	for (int32 OffsetY = -ChunksVisibleInViewDst; OffsetY <= ChunksVisibleInViewDst; OffsetY++)
	{
		for (int32 OffsetX = -ChunksVisibleInViewDst; OffsetX <= ChunksVisibleInViewDst; OffsetX++)
		{
			const FIntPoint ChunkCoord(CurrentChunkCoordX + OffsetX, CurrentChunkCoordY + OffsetY);

			if (!TerrainMap.Contains(ChunkCoord) || !IsValid(TerrainMap[ChunkCoord]))
			{
				const FVector ChunkPosition(ChunkCoord.X * ChunkWorldSize, ChunkCoord.Y * ChunkWorldSize, 0);
				const FTransform ChunkTransform(FRotator::ZeroRotator, ChunkPosition);

				FActorSpawnParameters SpawnParameters;
				SpawnParameters.Owner = this;
				SpawnParameters.bDeferConstruction = true;

				if (!GetWorld()->IsGameWorld())
				{
					SpawnParameters.ObjectFlags |= RF_Transient | RF_DuplicateTransient;
				}

				ATerrainChunk* NewChunk = GetWorld()->SpawnActor<ATerrainChunk>(ATerrainChunk::StaticClass(), ChunkTransform, SpawnParameters);

				if (IsValid(NewChunk))
				{
					FChunkGenerationParameters ChunkParams = ChunkGenerationParameters;

					const double SampleSize = ChunkParams.MapChunkSize - 1;

					ChunkParams.NoiseGenerationParameters.Offset += FVector2D(ChunkCoord.X * SampleSize, -ChunkCoord.Y * SampleSize);

					NewChunk->SetChunkParameters(ChunkParams);
					NewChunk->FinishSpawning(ChunkTransform);
					NewChunk->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
#if WITH_EDITOR
					NewChunk->SetActorLabel(FString::Printf(TEXT("TerrainChunk [%d, %d]"), ChunkCoord.X, ChunkCoord.Y));
#endif
					NewChunk->GenerateChunk();

					TerrainMap.Add(ChunkCoord, NewChunk);
				}
			}
		}
	}
}

void ATerrainManager::ClearTerrainChunks()
{
	const double StartTime = FPlatformTime::Seconds();

	TArray<ATerrainChunk*> ChunksToDestroy;
	
	for (ATerrainChunk* Chunk : ChunksToDestroy)
	{
		Chunk->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}

	for (TActorIterator<ATerrainChunk> It(GetWorld()); It; ++It)
	{
		if (IsValid(*It) && It->GetOwner() == this)
		{
			ChunksToDestroy.Add(*It);
		}
	}

	UE_LOG(ProceduralWorldGeneration, Warning, TEXT("Clearing %d chunks"), ChunksToDestroy.Num());

	for (ATerrainChunk* Chunk : ChunksToDestroy)
	{
		const double DestroyStartTime = FPlatformTime::Seconds();
		const FString ChunkName = Chunk->GetName();

		Chunk->Destroy();

		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("Destroyed %s in %.2f ms"), *ChunkName, (FPlatformTime::Seconds() - DestroyStartTime) * 1000.0);
	}

	TerrainMap.Empty();
	LastFrameVisibleTerrainChunks.Empty();

	UE_LOG(ProceduralWorldGeneration, Warning, TEXT("ClearTerrainChunks completed in %.2f ms"), (FPlatformTime::Seconds() - StartTime) * 1000.0);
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
	if (LODSettings.IsEmpty())
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("ATerrainManager::InitializeLODSettings - No LOD settings defined"));
		return;
	}

	LODSettings.Sort([](const FChunkLODSettings& A, const FChunkLODSettings& B)
	{
		return A.VisibleDistanceThreshold < B.VisibleDistanceThreshold;
	});

	MaxViewDistance = LODSettings.Last().VisibleDistanceThreshold;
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