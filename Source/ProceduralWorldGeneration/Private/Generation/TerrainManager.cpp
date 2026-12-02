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

	const double ChunkWorldSize = (ChunkGenerationParameters.MapChunkSize - 1) * ChunkGenerationParameters.CellSize;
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
					NewChunk->SetChunkParameters(ChunkGenerationParameters);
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
}

void ATerrainManager::UpdateChunkVisibility()
{
	const FVector2D ViewerPosition(PawnLocation.X, PawnLocation.Y);
	const double MaxViewDistanceSquared = FMath::Square(static_cast<double>(MaxViewDistance));

	for (const auto& Pair : TerrainMap)
	{
		ATerrainChunk* Chunk = Pair.Value;

		if (!IsValid(Chunk))
		{
			continue;
		}

		const double SquaredDistance = Chunk->GetSquaredDistanceToChunk(ViewerPosition);
		Chunk->SetChunkVisible(SquaredDistance <= MaxViewDistanceSquared);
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
