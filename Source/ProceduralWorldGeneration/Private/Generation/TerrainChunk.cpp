// Developed by Neko Creative Technologies


#include "Generation/TerrainChunk.h"

#include "LogCategories.h"
#include "ProceduralMeshComponent.h"
#include "NoiseMap/NoiseMapFunctionLibrary.h"
#include "Generation/TerrainGenerationTask.h"
#include "Terrain/TerrainHeightEvaluator.h"
#include "Terrain/TerrainPalette.h"
#include "Terrain/TerrainCoordinateUtility.h"
#include "Terrain/TerrainTypeEvaluator.h"
#include "Materials/MaterialInstanceDynamic.h"


ATerrainChunk::ATerrainChunk()
{
	PrimaryActorTick.bCanEverTick = false;

	TerrainMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("TerrainMesh"));
	SetRootComponent(TerrainMesh);

	TerrainMesh->bUseAsyncCooking = true;
	TerrainMesh->bUseComplexAsSimpleCollision = true;

	TerrainMesh->SetCanEverAffectNavigation(false);
	TerrainMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TerrainMesh->SetVisibleInRayTracing(false);
	
	CollisionMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("CollisionMesh"));
	CollisionMesh->SetupAttachment(TerrainMesh);

	CollisionMesh->SetVisibility(false);
	CollisionMesh->SetHiddenInGame(true);
	CollisionMesh->SetCastShadow(false);
	CollisionMesh->SetVisibleInRayTracing(false);

	CollisionMesh->SetCollisionProfileName(TEXT("BlockAll"));
	CollisionMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CollisionMesh->SetGenerateOverlapEvents(false);
	CollisionMesh->SetCanEverAffectNavigation(false);

	CollisionMesh->bUseAsyncCooking = false;
	CollisionMesh->bUseComplexAsSimpleCollision = true;
}

void ATerrainChunk::SetChunkParameters(const FChunkGenerationParameters& InGenerationParameters)
{
	InvalidateGenerationRequests();

	GenerationParameters = InGenerationParameters;

	NoiseMap = FNoiseMap();

	CurrentLOD = INDEX_NONE;
	DesiredLOD = GenerationParameters.LevelOfDetail;

	bCollisionRequired = false;
	bCollisionMeshGenerated = false;
}

void ATerrainChunk::GenerateChunk()
{
	if (!IsValid(TerrainMesh))
	{
		return;
	}

	if (!EnsureNoiseMap())
	{
		return;
	}

	if (!IsChunkVisible())
	{
		return;
	}

	InitializeMaterials();

	switch (GenerationParameters.DrawType)
	{
	case ENoiseDrawType::Grayscale:
		if (IsValid(NoiseMapMaterialInstance))
		{
			GeneratePlane();

			UTexture2D* NoiseTexture = NoiseMap.GenerateTexture();

			if (IsValid(NoiseTexture))
			{
				NoiseMapMaterialInstance->SetTextureParameterValue(TEXT("Texture"), NoiseTexture);
				TerrainMesh->SetMaterial(0, NoiseMapMaterialInstance);
			}
		}
		break;

	case ENoiseDrawType::Color:
		GeneratePlane();
		ApplyColoredTextureToMesh();
		break;

	case ENoiseDrawType::Mesh:
		RequestMeshData();
		break;

	default:
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("ATerrainChunk::GenerateChunk - Invalid draw type"));
		break;
	}
}

void ATerrainChunk::GenerateNoiseMap()
{
	NoiseMap = FNoiseMap::GenerateNoiseMap(GenerationParameters.MapChunkSize, GenerationParameters.MapChunkSize, GenerationParameters.NoiseGenerationParameters);
}

void ATerrainChunk::ResetChunk()
{
	InvalidateGenerationRequests();

	ClearDebugTint();

	SetChunkVisible(false);

	CollisionMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	bCollisionRequired = false;
	bCollisionMeshGenerated = false;

	CurrentLOD = INDEX_NONE;
	DesiredLOD = INDEX_NONE;

	NoiseMap = FNoiseMap();

	TerrainMesh->ClearAllMeshSections();
	CollisionMesh->ClearAllMeshSections();

	if (IsValid(TerrainMaterialInstance))
	{
		TerrainMaterialInstance->SetTextureParameterValue(TEXT("Texture"), nullptr);
	}

	if (IsValid(NoiseMapMaterialInstance))
	{
		NoiseMapMaterialInstance->SetTextureParameterValue(TEXT("Texture"), nullptr);
	}
}

void ATerrainChunk::ApplyColoredTextureToMesh()
{
	if (!IsValid(GenerationParameters.TerrainPalette) || GenerationParameters.TerrainPalette->TerrainTypes.IsEmpty())
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("ATerrainChunk::ApplyColoredTextureToMesh - Invalid terrain palette"));
		return;
	}

	if (!IsValid(TerrainMaterialInstance))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("ATerrainChunk::ApplyColoredTextureToMesh - Invalid terrain material instance"));
		return;
	}

	UTexture2D* TerrainTexture = UNoiseMapFunctionLibrary::GenerateColoredTextureFromNoiseMap(NoiseMap, GenerationParameters.TerrainPalette);

	if (!IsValid(TerrainTexture))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("ATerrainChunk::ApplyColoredTextureToMesh - Invalid terrain texture"));
		return;
	}

	TerrainMaterialInstance->SetTextureParameterValue(TEXT("Texture"), TerrainTexture);
	TerrainMesh->SetMaterial(0, TerrainMaterialInstance);
}

void ATerrainChunk::InitializeMaterials()
{
	if (!IsValid(GenerationParameters.TerrainMaterial))
	{
		TerrainMaterialInstance = nullptr;
	}
	else if (!IsValid(TerrainMaterialInstance) || TerrainMaterialInstance->Parent != GenerationParameters.TerrainMaterial)
	{
		TerrainMaterialInstance = UMaterialInstanceDynamic::Create(GenerationParameters.TerrainMaterial, this);
	}

	if (!IsValid(GenerationParameters.NoiseMapMaterial))
	{
		NoiseMapMaterialInstance = nullptr;
	}
	else if (!IsValid(NoiseMapMaterialInstance) || NoiseMapMaterialInstance->Parent != GenerationParameters.NoiseMapMaterial)
	{
		NoiseMapMaterialInstance = UMaterialInstanceDynamic::Create(GenerationParameters.NoiseMapMaterial, this);
	}
}

bool ATerrainChunk::EnsureNoiseMap()
{
	if (NoiseMap.IsValid() && NoiseMap.GetWidth() == GenerationParameters.MapChunkSize && NoiseMap.GetHeight() == GenerationParameters.MapChunkSize)
	{
		return true;
	}

	RequestNoiseMap();

	return false;
}

void ATerrainChunk::GeneratePlane()
{
	if (!IsValid(TerrainMesh))
	{
		return;
	}

	const double HalfSize = GenerationParameters.GetChunkWorldSize() * 0.5;

	const TArray<FVector> Vertices = {
		FVector(-HalfSize, HalfSize, 0),
		FVector(HalfSize, HalfSize, 0),
		FVector(-HalfSize, -HalfSize, 0),
		FVector(HalfSize, -HalfSize, 0)
	};

	const TArray<int32> Triangles = {0, 1, 2, 2, 1, 3};

	const TArray<FVector2D> UVs = {
		FVector2D(0, 0),
		FVector2D(1, 0),
		FVector2D(0, 1),
		FVector2D(1, 1)
	};

	TArray<FVector> Normals;
	Normals.Init(FVector::UpVector, 4);

	TArray<FProcMeshTangent> Tangents;
	Tangents.Init(FProcMeshTangent(FVector::ForwardVector, true), 4);

	TerrainMesh->CreateMeshSection(0, Vertices, Triangles, Normals, UVs, TArray<FColor>(), Tangents, false);
}

FBox2D ATerrainChunk::GetChunkBounds() const
{
	const FVector2D Center(GetActorLocation().X, GetActorLocation().Y);
	const double HalfSize = GenerationParameters.GetChunkWorldSize() * 0.5;
	const FVector2D Extent(HalfSize, HalfSize);

	return FBox2D(Center - Extent, Center + Extent);
}

double ATerrainChunk::GetSquaredDistanceToChunk(const FVector2D& Position) const
{
	return GetChunkBounds().ComputeSquaredDistanceToPoint(Position);
}

void ATerrainChunk::SetChunkVisible(bool bVisible)
{
	if (!IsValid(TerrainMesh))
	{
		return;
	}

	const bool bWasVisible = TerrainMesh->IsVisible();

	if (bWasVisible == bVisible)
	{
		return;
	}

	TerrainMesh->SetVisibility(bVisible);

	if (bVisible && NoiseMap.IsValid())
	{
		InitializeMaterials();

		if (GenerationParameters.DrawType != ENoiseDrawType::Mesh && !IsVisualReady())
		{
			GenerateChunk();
		}
	}
}

bool ATerrainChunk::IsChunkVisible() const
{
	return TerrainMesh->IsVisible();
}

void ATerrainChunk::SetLOD(int32 NewLOD)
{
	if (NewLOD == INDEX_NONE)
	{
		DesiredLOD = INDEX_NONE;
		return;
	}

	DesiredLOD = FMath::Clamp(NewLOD, 0, 6);

	if (GenerationParameters.DrawType != ENoiseDrawType::Mesh)
	{
		return;
	}

	if (!IsChunkVisible() || CurrentLOD == DesiredLOD || RequestedLOD != INDEX_NONE || !NoiseMap.IsValid())
	{
		return;
	}

	RequestMeshData();
}

bool ATerrainChunk::IsNoiseReady() const
{
	return NoiseMap.IsValid();
}

bool ATerrainChunk::IsVisualReady() const
{
	if (!IsValid(TerrainMesh))
	{
		return false;
	}

	return IsNoiseReady() && TerrainMesh->GetNumSections() > 0;
}

bool ATerrainChunk::IsCollisionReady() const
{
	if (!IsValid(CollisionMesh))
	{
		return false;
	}

	return bCollisionMeshGenerated && CollisionMesh->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics;
}

bool ATerrainChunk::IsReady(ETerrainReadinessType ReadinessType) const
{
	switch (ReadinessType)
	{
	case ETerrainReadinessType::Noise:
		return IsNoiseReady();

	case ETerrainReadinessType::Visual:
		return IsVisualReady();

	case ETerrainReadinessType::Collision:
		return IsCollisionReady();

	case ETerrainReadinessType::Full:
		return IsNoiseReady() && IsVisualReady() && IsCollisionReady();

	default:
		return false;
	}
}

bool ATerrainChunk::TryWorldToSampleCoordinate(const FVector2D& WorldLocation, FVector2D& OutSampleCoordinate) const
{
	const FVector2D ChunkCenter(GetActorLocation().X, GetActorLocation().Y);

	return FTerrainCoordinateUtility::TryWorldToSampleCoordinate(
		WorldLocation,
		ChunkCenter,
		GenerationParameters.GetScaledCellSize(),
		GenerationParameters.MapChunkSize,
		OutSampleCoordinate);
}

bool ATerrainChunk::TrySampleToWorldCoordinate(const FVector2D& SampleCoordinate, FVector2D& OutWorldLocation) const
{
	const FVector2D ChunkCenter(GetActorLocation().X, GetActorLocation().Y);

	return FTerrainCoordinateUtility::TrySampleToWorldCoordinate(
		SampleCoordinate,
		ChunkCenter,
		GenerationParameters.GetScaledCellSize(),
		GenerationParameters.MapChunkSize,
		OutWorldLocation);
}

bool ATerrainChunk::TryGetNoiseValueAtLocation(const FVector2D& WorldLocation, float& OutNoiseValue) const
{
	OutNoiseValue = 0.f;

	if (!IsNoiseReady())
	{
		return false;
	}

	FVector2D SampleCoordinate;

	if (!TryWorldToSampleCoordinate(WorldLocation, SampleCoordinate))
	{
		return false;
	}

	return NoiseMap.TrySampleValue(SampleCoordinate.X, SampleCoordinate.Y, OutNoiseValue);
}

bool ATerrainChunk::TryGetTerrainHeightAtLocation(const FVector2D& WorldLocation, float& OutHeight) const
{
	OutHeight = 0.f;

	if (!IsNoiseReady())
	{
		return false;
	}

	FVector2D SampleCoordinate;

	if (!TryWorldToSampleCoordinate(WorldLocation, SampleCoordinate))
	{
		return false;
	}

	float LocalHeight = 0.f;

	if (!FTerrainHeightEvaluator::TrySampleHeight(
		NoiseMap,
		SampleCoordinate.X,
		SampleCoordinate.Y,
		GenerationParameters.GetScaledHeightMultiplier(),
		GenerationParameters.HeightCurve,
		LocalHeight))
	{
		return false;
	}

	OutHeight = LocalHeight + GetActorLocation().Z;

	return true;
}

void ATerrainChunk::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	InvalidateGenerationRequests();

	GenerationScheduler.Reset();

	Super::EndPlay(EndPlayReason);
}

void ATerrainChunk::RequestNoiseMap()
{
	if (bNoiseMapRequested)
	{
		return;
	}

	bNoiseMapRequested = QueueGenerationTask(
		ETerrainGenerationTaskType::Noise,
		[](ATerrainChunk& Chunk, uint64 RequestID, FTerrainGenerationScheduler::FCompletion Completion, FTerrainProfilingContext ProfilingContext)
		{
			const TWeakObjectPtr<ATerrainChunk> WeakThis(&Chunk);

			FTerrainGenerationTask::RequestNoiseMap(
				Chunk.GenerationParameters.MapChunkSize,
				Chunk.GenerationParameters.MapChunkSize,
				Chunk.GenerationParameters.NoiseGenerationParameters,
				[WeakThis, RequestID, ProfilingContext, Completion = MoveTemp(Completion)](FNoiseMap GeneratedNoiseMap) mutable
				{
					QueueCompletedGenerationResult(
						ETerrainGenerationTaskType::Noise,
						WeakThis,
						RequestID,
						[NoiseMapData = MoveTemp(GeneratedNoiseMap)](ATerrainChunk& TargetChunk) mutable
						{
							TargetChunk.OnNoiseMapReceived(MoveTemp(NoiseMapData));
						},
						MoveTemp(Completion),
						ProfilingContext);
				},
				ProfilingContext);
		});
}

void ATerrainChunk::OnNoiseMapReceived(FNoiseMap InNoiseMap)
{
	bNoiseMapRequested = false;

	if (!InNoiseMap.IsValid())
	{
		return;
	}

	NoiseMap = MoveTemp(InNoiseMap);

	GenerateChunk();
	
	if (bCollisionRequired)
	{
		RequestCollisionData();
	}
}

void ATerrainChunk::RequestMeshData()
{
	if (RequestedLOD != INDEX_NONE || DesiredLOD == INDEX_NONE || CurrentLOD == DesiredLOD || !NoiseMap.IsValid())
	{
		return;
	}

	RequestedLOD = DesiredLOD;

	const bool bQueued = QueueGenerationTask(
		ETerrainGenerationTaskType::Mesh,
		[](ATerrainChunk& Chunk, uint64 RequestID, FTerrainGenerationScheduler::FCompletion Completion, FTerrainProfilingContext ProfilingContext)
		{
			if (Chunk.DesiredLOD == INDEX_NONE || Chunk.CurrentLOD == Chunk.DesiredLOD)
			{
				Chunk.RequestedLOD = INDEX_NONE;

				Completion();
				return;
			}

			const TWeakObjectPtr<ATerrainChunk> WeakThis(&Chunk);

			Chunk.RequestedLOD = Chunk.DesiredLOD;

			ProfilingContext.LOD = Chunk.RequestedLOD;

			FTerrainGenerationTask::RequestMeshData(
				Chunk.NoiseMap,
				Chunk.GenerationParameters.GetScaledCellSize(),
				Chunk.GenerationParameters.GetScaledHeightMultiplier(),
				Chunk.GenerationParameters.HeightCurve,
				Chunk.RequestedLOD,
				[WeakThis, RequestID, ProfilingContext, Completion = MoveTemp(Completion)](FTerrainMeshData MeshData) mutable
				{
					QueueCompletedGenerationResult(
						ETerrainGenerationTaskType::Mesh,
						WeakThis,
						RequestID,
						[GeneratedMeshData = MoveTemp(MeshData)](ATerrainChunk& TargetChunk) mutable
						{
							TargetChunk.OnMeshDataReceived(MoveTemp(GeneratedMeshData));
						},
						MoveTemp(Completion),
						ProfilingContext);
				},
				ProfilingContext,
				false);
		},
		RequestedLOD);

	if (!bQueued)
	{
		RequestedLOD = INDEX_NONE;
	}
}

void ATerrainChunk::OnMeshDataReceived(FTerrainMeshData MeshData)
{
	const int32 CompletedLOD = RequestedLOD;
	RequestedLOD = INDEX_NONE;

	if (!IsValid(TerrainMesh))
	{
		return;
	}

	if (CompletedLOD != DesiredLOD)
	{
		RequestMeshData();
		return;
	}

	if (MeshData.GetVertices().IsEmpty() || MeshData.GetTriangles().IsEmpty())
	{
		return;
	}

	TerrainMesh->CreateMeshSection(
		0,
		MeshData.GetVertices(),
		MeshData.GetTriangles(),
		MeshData.GetNormals(),
		MeshData.GetUVs(),
		MeshData.GetVertexColors(),
		MeshData.GetTangents(),
		false);

	CurrentLOD = CompletedLOD;

	ApplyColoredTextureToMesh();
}

void ATerrainChunk::SetCollisionRequired(bool bRequired)
{
	bCollisionRequired = bRequired && GenerationParameters.bGenerateCollision;

	if (!bCollisionRequired)
	{
		CollisionMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return;
	}

	if (bCollisionMeshGenerated)
	{
		CollisionMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		return;
	}

	RequestCollisionData();
}

void ATerrainChunk::RequestCollisionData()
{
	if (!bCollisionRequired || bCollisionDataRequested || bCollisionMeshGenerated || !NoiseMap.IsValid())
	{
		return;
	}

	bCollisionDataRequested = QueueGenerationTask(
		ETerrainGenerationTaskType::Collision,
		[](ATerrainChunk& Chunk, uint64 RequestID, FTerrainGenerationScheduler::FCompletion Completion, FTerrainProfilingContext ProfilingContext)
		{
			if (!Chunk.bCollisionRequired)
			{
				Chunk.bCollisionDataRequested = false;

				Completion();
				return;
			}

			const TWeakObjectPtr<ATerrainChunk> WeakThis(&Chunk);

			ProfilingContext.LOD = Chunk.GenerationParameters.CollisionLOD;

			FTerrainGenerationTask::RequestMeshData(
				Chunk.NoiseMap,
				Chunk.GenerationParameters.GetScaledCellSize(),
				Chunk.GenerationParameters.GetScaledHeightMultiplier(),
				Chunk.GenerationParameters.HeightCurve,
				Chunk.GenerationParameters.CollisionLOD,
				[WeakThis, RequestID, ProfilingContext, Completion = MoveTemp(Completion)](FTerrainMeshData MeshData) mutable
				{
					QueueCompletedGenerationResult(
						ETerrainGenerationTaskType::Collision,
						WeakThis,
						RequestID,
						[GeneratedMeshData = MoveTemp(MeshData)](ATerrainChunk& TargetChunk) mutable
						{
							TargetChunk.OnCollisionDataReceived(MoveTemp(GeneratedMeshData));
						},
						MoveTemp(Completion),
						ProfilingContext);
				},
				ProfilingContext,
				true);
		},
		GenerationParameters.CollisionLOD);
}

void ATerrainChunk::OnCollisionDataReceived(FTerrainMeshData MeshData)
{
	bCollisionDataRequested = false;

	if (!IsValid(CollisionMesh) || !bCollisionRequired)
	{
		return;
	}

	if (MeshData.GetVertices().IsEmpty() || MeshData.GetTriangles().IsEmpty())
	{
		return;
	}

	CollisionMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);

	CollisionMesh->CreateMeshSection(0,
		MeshData.GetVertices(),
		MeshData.GetTriangles(),
		TArray<FVector>(),
		TArray<FVector2D>(),
		TArray<FColor>(),
		TArray<FProcMeshTangent>(),
		true);

	bCollisionMeshGenerated = true;
}

void ATerrainChunk::InvalidateGenerationRequests()
{
	++GenerationID;

	bNoiseMapRequested = false;
	bCollisionDataRequested = false;

	RequestedLOD = INDEX_NONE;
}

bool ATerrainChunk::QueueGenerationTask(ETerrainGenerationTaskType Type, TFunction<void(ATerrainChunk&, uint64, FTerrainGenerationScheduler::FCompletion, FTerrainProfilingContext)> StartTask, int32 LOD)
{
	const auto Scheduler = GenerationScheduler.Pin();

	if (!Scheduler.IsValid())
	{
		return false;
	}

	const uint64 RequestID = GenerationID;
	const TWeakObjectPtr<ATerrainChunk> WeakThis(this);

	Scheduler->Enqueue(
		Type,
		ChunkCoordinate,
		[WeakThis, RequestID]()
		{
			const ATerrainChunk* Chunk = WeakThis.Get();

			return IsValid(Chunk) && Chunk->GenerationID == RequestID;
		},
		[WeakThis, RequestID, StartTask = MoveTemp(StartTask)](FTerrainGenerationScheduler::FCompletion Completion, FTerrainProfilingContext ProfilingContext)
		{
			ATerrainChunk* Chunk = WeakThis.Get();

			if (!IsValid(Chunk) || Chunk->GenerationID != RequestID)
			{
				Completion();
				return;
			}

			StartTask(*Chunk, RequestID, MoveTemp(Completion), MoveTemp(ProfilingContext));
		}, LOD);

	return true;
}

void ATerrainChunk::QueueCompletedGenerationResult(ETerrainGenerationTaskType Type, TWeakObjectPtr<ATerrainChunk> WeakChunk, uint64 RequestID, TFunction<void(ATerrainChunk&)> ApplyResult, FTerrainGenerationScheduler::FCompletion Completion, const FTerrainProfilingContext& ProfilingContext)
{
	check(IsInGameThread());

	ATerrainChunk* Chunk = WeakChunk.Get();

	if (!IsValid(Chunk) || Chunk->GenerationID != RequestID)
	{
		Completion();
		return;
	}

	const auto Scheduler = Chunk->GenerationScheduler.Pin();

	if (!Scheduler.IsValid())
	{
		Completion();
		return;
	}

	Scheduler->EnqueueCompletedResult(
		Type,
		Chunk->GetChunkCoordinate(),
		[WeakChunk, RequestID]()
		{
			const ATerrainChunk* TargetChunk = WeakChunk.Get();

			return IsValid(TargetChunk) && TargetChunk->GenerationID == RequestID;
		},
		[WeakChunk, RequestID, ApplyResult = MoveTemp(ApplyResult)]()
		{
			ATerrainChunk* TargetChunk = WeakChunk.Get();

			if (!IsValid(TargetChunk) || TargetChunk->GenerationID != RequestID)
			{
				return;
			}

			ApplyResult(*TargetChunk);
		},
		MoveTemp(Completion), ProfilingContext);
}

bool ATerrainChunk::TryGetTerrainNormalAtLocation(const FVector2D& WorldLocation, FVector& OutNormal) const
{
	OutNormal = FVector::UpVector;

	if (!IsNoiseReady())
	{
		return false;
	}

	FVector2D SampleCoordinate;

	if (!TryWorldToSampleCoordinate(WorldLocation, SampleCoordinate))
	{
		return false;
	}

	return FTerrainHeightEvaluator::TrySampleNormal(
		NoiseMap,
		SampleCoordinate.X,
		SampleCoordinate.Y,
		GenerationParameters.GetScaledCellSize(),
		GenerationParameters.GetScaledHeightMultiplier(),
		GenerationParameters.HeightCurve,
		OutNormal);
}

bool ATerrainChunk::TryGetTerrainSlopeAtLocation(const FVector2D& WorldLocation, float& OutSlopeDegrees) const
{
	OutSlopeDegrees = 0.f;

	FVector Normal;

	if (!TryGetTerrainNormalAtLocation(WorldLocation, Normal))
	{
		return false;
	}

	OutSlopeDegrees = FTerrainHeightEvaluator::CalculateSlopeDegrees(Normal);

	return true;
}

bool ATerrainChunk::TryGetTerrainSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData) const
{
	OutSurfaceData = FTerrainSurfaceData();

	if (!IsNoiseReady())
	{
		return false;
	}

	FVector2D SampleCoordinate;

	if (!TryWorldToSampleCoordinate(WorldLocation, SampleCoordinate))
	{
		return false;
	}

	const float CellSize = GenerationParameters.GetScaledCellSize();
	const float HeightMultiplier = GenerationParameters.GetScaledHeightMultiplier();

	const FRichCurve& HeightCurve = GenerationParameters.HeightCurve;

	float NoiseValue = 0.f;
	float LocalHeight = 0.f;

	FVector Normal = FVector::UpVector;

	if (!NoiseMap.TrySampleValue(SampleCoordinate.X, SampleCoordinate.Y, NoiseValue))
	{
		return false;
	}

	if (!FTerrainHeightEvaluator::TrySampleHeight(
		NoiseMap,
		SampleCoordinate.X,
		SampleCoordinate.Y,
		HeightMultiplier,
		HeightCurve,
		LocalHeight))
	{
		return false;
	}

	if (!FTerrainHeightEvaluator::TrySampleNormal(
		NoiseMap,
		SampleCoordinate.X,
		SampleCoordinate.Y,
		CellSize,
		HeightMultiplier,
		HeightCurve,
		Normal))
	{
		return false;
	}

	const double WorldHeight = LocalHeight + GetActorLocation().Z;

	if (!FMath::IsFinite(WorldHeight) || FMath::Abs(WorldHeight) > TNumericLimits<float>::Max())
	{
		return false;
	}

	OutSurfaceData.ChunkCoordinate = ChunkCoordinate;
	OutSurfaceData.SampleCoordinate = SampleCoordinate;

	OutSurfaceData.NoiseValue = NoiseValue;
	OutSurfaceData.Height = static_cast<float>(WorldHeight);

	OutSurfaceData.WorldLocation = FVector(WorldLocation.X, WorldLocation.Y, WorldHeight);

	OutSurfaceData.Normal = Normal;

	OutSurfaceData.SlopeDegrees = FTerrainHeightEvaluator::CalculateSlopeDegrees(Normal);
	OutSurfaceData.SlopePercentage = FTerrainHeightEvaluator::CalculateSlopePercentage(Normal);

	if (IsValid(GenerationParameters.TerrainPalette))
	{
		OutSurfaceData.bHasTerrainType = FTerrainTypeEvaluator::TryEvaluateTerrainType(
			NoiseValue,
			GenerationParameters.TerrainPalette->TerrainTypes,
			OutSurfaceData.TerrainType);
	}

	return true;
}

bool ATerrainChunk::TryGetTerrainTypeAtLocation(const FVector2D& WorldLocation, FTerrainType& OutTerrainType) const
{
	OutTerrainType = FTerrainType();

	if (!IsValid(GenerationParameters.TerrainPalette))
	{
		return false;
	}

	float NoiseValue = 0.f;

	if (!TryGetNoiseValueAtLocation(WorldLocation, NoiseValue))
	{
		return false;
	}

	return FTerrainTypeEvaluator::TryEvaluateTerrainType(
		NoiseValue,
		GenerationParameters.TerrainPalette->TerrainTypes,
		OutTerrainType);
}

void ATerrainChunk::SetDebugTint(const FLinearColor& Color, float Strength)
{
	if (!IsValid(TerrainMesh))
	{
		return;
	}

	UMaterialInstanceDynamic* MaterialInstance =
		Cast<UMaterialInstanceDynamic>(TerrainMesh->GetMaterial(0));

	if (!IsValid(MaterialInstance))
	{
		return;
	}

	const float ValidStrength = FMath::Clamp(Strength, 0.f, 1.f);

	MaterialInstance->SetVectorParameterValue(TEXT("DebugTintColor"), Color);

	MaterialInstance->SetScalarParameterValue(TEXT("DebugTintStrength"), ValidStrength);
}

void ATerrainChunk::ClearDebugTint()
{
	SetDebugTint(FLinearColor::White, 0.f);

	if (IsValid(TerrainMaterialInstance))
	{
		TerrainMaterialInstance->SetScalarParameterValue(TEXT("DebugTintStrength"), 0.f);
	}

	if (IsValid(NoiseMapMaterialInstance))
	{
		NoiseMapMaterialInstance->SetScalarParameterValue(TEXT("DebugTintStrength"), 0.f);
	}
}