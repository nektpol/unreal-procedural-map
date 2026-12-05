// Developed by Neko Creative Technologies


#include "Terrain/Actors/PWGTerrainChunk.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include "PWGLogCategories.h"
#include "ProceduralMeshComponent.h"
#include "NoiseMap/PWGNoiseMapFunctionLibrary.h"
#include "Generation/PWGTerrainGenerationTask.h"
#include "Terrain/Surface/PWGTerrainHeightEvaluator.h"
#include "Terrain/Surface/PWGTerrainPalette.h"
#include "Terrain/Geometry/PWGTerrainCoordinateUtility.h"
#include "Terrain/Surface/PWGTerrainTypeEvaluator.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Profiling/PWGTerrainProfilingScope.h"
#include "Engine/Texture2D.h"
#include "Components/ActorComponent.h"
#include "Engine/World.h"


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
	const FTerrainProfilerPtr Profiler = GetTerrainProfiler();

	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkParameterAssignment);
	PWG_PROFILE_CHUNK_SCOPE(Profiler, ChunkParameterAssignment, ChunkCoordinate, InGenerationParameters.LevelOfDetail, 0);

	InvalidateGenerationRequests();

	GenerationParameters = InGenerationParameters;

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkNoiseDataRelease);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, ChunkNoiseDataRelease, ChunkCoordinate, CurrentLOD, 0);

		NoiseMap = FNoiseMap();
	}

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

			const FTerrainProfilerPtr Profiler = GetTerrainProfiler();

			UTexture2D* NoiseTexture = nullptr;

			{
				TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureCreation);
				PWG_PROFILE_CHUNK_SCOPE(Profiler, TextureCreation, ChunkCoordinate, CurrentLOD, 0);

				NoiseTexture = NoiseMap.GenerateTexture();
			}

			if (IsValid(NoiseTexture))
			{
				TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureMaterialAssignment);
				PWG_PROFILE_CHUNK_SCOPE(Profiler, TextureMaterialAssignment, ChunkCoordinate, CurrentLOD, 0);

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
	const FTerrainProfilerPtr Profiler = GetTerrainProfiler();

	const int32 PreviousLOD = CurrentLOD;

	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkReset);
	PWG_PROFILE_CHUNK_SCOPE(Profiler, ChunkReset, ChunkCoordinate, PreviousLOD, 0);

	InvalidateGenerationRequests();

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkDebugTintClear);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, ChunkDebugTintClear, ChunkCoordinate, PreviousLOD, 0);

		ClearDebugTint();
	}

	SetChunkVisible(false);

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkCollisionStateUpdate);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, ChunkCollisionStateUpdate, ChunkCoordinate, PreviousLOD, 0);

		CollisionMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

		bCollisionRequired = false;
		bCollisionMeshGenerated = false;
	}

	CurrentLOD = INDEX_NONE;
	DesiredLOD = INDEX_NONE;

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkNoiseDataRelease);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, ChunkNoiseDataRelease, ChunkCoordinate, PreviousLOD, 0);

		NoiseMap = FNoiseMap();
	}

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkVisualMeshClear);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, ChunkVisualMeshClear, ChunkCoordinate, PreviousLOD, 0);

		TerrainMesh->ClearAllMeshSections();
	}

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkCollisionMeshClear);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, ChunkCollisionMeshClear, ChunkCoordinate, GenerationParameters.CollisionLOD, 0);

		CollisionMesh->ClearAllMeshSections();
	}

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkTextureRelease);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, ChunkTextureRelease, ChunkCoordinate, PreviousLOD, 0);

		if (IsValid(TerrainMaterialInstance))
		{
			TerrainMaterialInstance->SetTextureParameterValue(TEXT("Texture"), nullptr);
		}

		if (IsValid(NoiseMapMaterialInstance))
		{
			NoiseMapMaterialInstance->SetTextureParameterValue(TEXT("Texture"), nullptr);
		}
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

	const FTerrainProfilerPtr Profiler = GetTerrainProfiler();

	UTexture2D* TerrainTexture = nullptr;

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureCreation);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, TextureCreation, ChunkCoordinate, CurrentLOD, 0);

		TerrainTexture = UNoiseMapFunctionLibrary::GenerateColoredTextureFromNoiseMap(
			NoiseMap,
			GenerationParameters.TerrainPalette);
	}

	if (!IsValid(TerrainTexture))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("ATerrainChunk::ApplyColoredTextureToMesh - Invalid terrain texture"));

		return;
	}

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureMaterialAssignment);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, TextureMaterialAssignment, ChunkCoordinate, CurrentLOD, 0);

		TerrainMaterialInstance->SetTextureParameterValue(TEXT("Texture"), TerrainTexture);

		TerrainMesh->SetMaterial(0, TerrainMaterialInstance);
	}
}

void ATerrainChunk::InitializeMaterials()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkMaterialInitialization);
	PWG_PROFILE_CHUNK_SCOPE(GetTerrainProfiler(), ChunkMaterialInitialization, ChunkCoordinate, CurrentLOD, 0);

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

	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_PlaneMeshCreation);
	PWG_PROFILE_CHUNK_SCOPE(GetTerrainProfiler(), PlaneMeshCreation, ChunkCoordinate, INDEX_NONE, 0);

	const double HalfSize = GenerationParameters.GetChunkWorldSize() * 0.5;

	const TArray<FVector> Vertices = {
		FVector(-HalfSize, HalfSize, 0),
		FVector(HalfSize, HalfSize, 0),
		FVector(-HalfSize, -HalfSize, 0),
		FVector(HalfSize, -HalfSize, 0)
	};

	const TArray<int32> Triangles = {
		0, 1, 2,
		2, 1, 3
	};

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

	TerrainMesh->CreateMeshSection(
		0,
		Vertices,
		Triangles,
		Normals,
		UVs,
		TArray<FColor>(),
		Tangents,
		false);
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

	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkVisibilityTransition);
	PWG_PROFILE_CHUNK_SCOPE(GetTerrainProfiler(), ChunkVisibilityTransition, ChunkCoordinate, CurrentLOD, 0);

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
	const int32 ValidLOD = NewLOD == INDEX_NONE
		? INDEX_NONE
		: FMath::Clamp(NewLOD, 0, 6);

	const bool bLODChanged = DesiredLOD != ValidLOD;

	const FTerrainProfilerPtr Profiler = bLODChanged
		? GetTerrainProfiler()
		: FTerrainProfilerPtr();

	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkLODTransition);
	PWG_PROFILE_CHUNK_SCOPE(Profiler, ChunkLODTransition, ChunkCoordinate, ValidLOD, 0);

	if (NewLOD == INDEX_NONE)
	{
		DesiredLOD = INDEX_NONE;
		return;
	}

	DesiredLOD = ValidLOD;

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
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkEndPlay);
	PWG_PROFILE_CHUNK_SCOPE(GetTerrainProfiler(), ChunkEndPlay, ChunkCoordinate, CurrentLOD, 0);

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

			FTerrainGenerationTask::RequestTrackedNoiseMap(
				Chunk.GenerationParameters.MapChunkSize,
				Chunk.GenerationParameters.MapChunkSize,
				Chunk.GenerationParameters.NoiseGenerationParameters,
				[WeakThis, RequestID, ProfilingContext, Completion = MoveTemp(Completion)](FTerrainTrackedNoiseMapPtr Payload) mutable
				{
					QueueCompletedGenerationResult(
						ETerrainGenerationTaskType::Noise,
						WeakThis,
						RequestID,
						[Payload = MoveTemp(Payload)](ATerrainChunk& TargetChunk) mutable -> ETerrainRequestOutcome
						{
							const ETerrainRequestOutcome Outcome = TargetChunk.OnNoiseMapReceived(Payload->TakeData());

							Payload.Reset();

							return Outcome;
						},
						MoveTemp(Completion),
						ProfilingContext);
				},
				ProfilingContext);
		});
}

ETerrainRequestOutcome ATerrainChunk::OnNoiseMapReceived(FNoiseMap InNoiseMap)
{
	bNoiseMapRequested = false;

	if (!InNoiseMap.IsValid())
	{
		return ETerrainRequestOutcome::InvalidGeneratedData;
	}

	NoiseMap = MoveTemp(InNoiseMap);

	GenerateChunk();
	
	if (bCollisionRequired)
	{
		RequestCollisionData();
	}

	return ETerrainRequestOutcome::Applied;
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

				ProfilingContext.FinishRequest(ETerrainRequestOutcome::NoLongerRequired);
				Completion();
				return;
			}

			const TWeakObjectPtr<ATerrainChunk> WeakThis(&Chunk);

			Chunk.RequestedLOD = Chunk.DesiredLOD;

			ProfilingContext.LOD = Chunk.RequestedLOD;

			FTerrainGenerationTask::RequestTrackedMeshData(
				Chunk.NoiseMap,
				Chunk.GenerationParameters.GetScaledCellSize(),
				Chunk.GenerationParameters.GetScaledHeightMultiplier(),
				Chunk.GenerationParameters.HeightCurve,
				Chunk.RequestedLOD,
				[WeakThis, RequestID, ProfilingContext, Completion = MoveTemp(Completion)](FTerrainTrackedMeshDataPtr Payload) mutable
				{
					QueueCompletedGenerationResult(
						ETerrainGenerationTaskType::Mesh,
						WeakThis,
						RequestID,
						[Payload = MoveTemp(Payload)](ATerrainChunk& TargetChunk) mutable -> ETerrainRequestOutcome
						{
							const ETerrainRequestOutcome Outcome = TargetChunk.OnMeshDataReceived(Payload->GetData());

							Payload.Reset();

							return Outcome;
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

ETerrainRequestOutcome ATerrainChunk::OnMeshDataReceived(const FTerrainMeshData& MeshData)
{
	const int32 CompletedLOD = RequestedLOD;
	RequestedLOD = INDEX_NONE;

	if (!IsValid(TerrainMesh))
	{
		return ETerrainRequestOutcome::TargetUnavailable;
	}

	if (CompletedLOD != DesiredLOD)
	{
		RequestMeshData();

		return ETerrainRequestOutcome::OutdatedLOD;
	}

	if (MeshData.GetVertices().IsEmpty() || MeshData.GetTriangles().IsEmpty())
	{
		return ETerrainRequestOutcome::InvalidGeneratedData;
	}

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_VisualMeshSectionCreation);
		PWG_PROFILE_CHUNK_SCOPE(GetTerrainProfiler(), VisualMeshSectionCreation, ChunkCoordinate, CompletedLOD, 0);

		TerrainMesh->CreateMeshSection(
			0,
			MeshData.GetVertices(),
			MeshData.GetTriangles(),
			MeshData.GetNormals(),
			MeshData.GetUVs(),
			MeshData.GetVertexColors(),
			MeshData.GetTangents(),
			false);
	}

	CurrentLOD = CompletedLOD;

	ApplyColoredTextureToMesh();

	return ETerrainRequestOutcome::Applied;
}

void ATerrainChunk::SetCollisionRequired(bool bRequired)
{
	const bool bNewCollisionRequired = bRequired && GenerationParameters.bGenerateCollision;

	const ECollisionEnabled::Type CurrentCollisionState = CollisionMesh->GetCollisionEnabled();

	const bool bRequirementChanged = bCollisionRequired != bNewCollisionRequired;

	const bool bCollisionStateChanged =
		(!bNewCollisionRequired && CurrentCollisionState != ECollisionEnabled::NoCollision)
		|| (bNewCollisionRequired && bCollisionMeshGenerated && CurrentCollisionState != ECollisionEnabled::QueryAndPhysics);

	const FTerrainProfilerPtr Profiler = bRequirementChanged || bCollisionStateChanged
		? GetTerrainProfiler()
		: FTerrainProfilerPtr();

	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkCollisionStateUpdate);
	PWG_PROFILE_CHUNK_SCOPE(Profiler, ChunkCollisionStateUpdate, ChunkCoordinate, GenerationParameters.CollisionLOD, 0);

	bCollisionRequired = bNewCollisionRequired;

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

				ProfilingContext.FinishRequest(ETerrainRequestOutcome::NoLongerRequired);
				Completion();
				return;
			}

			const TWeakObjectPtr<ATerrainChunk> WeakThis(&Chunk);

			ProfilingContext.LOD = Chunk.GenerationParameters.CollisionLOD;

			FTerrainGenerationTask::RequestTrackedMeshData(
				Chunk.NoiseMap,
				Chunk.GenerationParameters.GetScaledCellSize(),
				Chunk.GenerationParameters.GetScaledHeightMultiplier(),
				Chunk.GenerationParameters.HeightCurve,
				Chunk.GenerationParameters.CollisionLOD,
				[WeakThis, RequestID, ProfilingContext, Completion = MoveTemp(Completion)](FTerrainTrackedMeshDataPtr Payload) mutable
				{
					QueueCompletedGenerationResult(
						ETerrainGenerationTaskType::Collision,
						WeakThis,
						RequestID,
						[Payload = MoveTemp(Payload)](ATerrainChunk& TargetChunk) mutable -> ETerrainRequestOutcome
						{
							const ETerrainRequestOutcome Outcome = TargetChunk.OnCollisionDataReceived(Payload->GetData());

							Payload.Reset();

							return Outcome;
						},
						MoveTemp(Completion),
						ProfilingContext);
				},
				ProfilingContext,
				true);
		},
		GenerationParameters.CollisionLOD);
}

ETerrainRequestOutcome ATerrainChunk::OnCollisionDataReceived(const FTerrainMeshData& MeshData)
{
	bCollisionDataRequested = false;

	if (!IsValid(CollisionMesh))
	{
		return ETerrainRequestOutcome::TargetUnavailable;
	}

	if (!bCollisionRequired)
	{
		return ETerrainRequestOutcome::NoLongerRequired;
	}

	if (MeshData.GetVertices().IsEmpty() || MeshData.GetTriangles().IsEmpty())
	{
		return ETerrainRequestOutcome::InvalidGeneratedData;
	}

	const FTerrainProfilerPtr Profiler = GetTerrainProfiler();

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkCollisionStateUpdate);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, ChunkCollisionStateUpdate, ChunkCoordinate, GenerationParameters.CollisionLOD, 0);

		CollisionMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_CollisionCooking);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, CollisionCooking, ChunkCoordinate, GenerationParameters.CollisionLOD, 0);

		CollisionMesh->CreateMeshSection(
			0,
			MeshData.GetVertices(),
			MeshData.GetTriangles(),
			TArray<FVector>(),
			TArray<FVector2D>(),
			TArray<FColor>(),
			TArray<FProcMeshTangent>(),
			true);
	}

	bCollisionMeshGenerated = true;

	return ETerrainRequestOutcome::Applied;
}

void ATerrainChunk::InvalidateGenerationRequests()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkRequestInvalidation);
	PWG_PROFILE_CHUNK_SCOPE(GetTerrainProfiler(), ChunkRequestInvalidation, ChunkCoordinate, CurrentLOD, 0);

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
				ProfilingContext.FinishRequest(ETerrainRequestOutcome::CancelledPending);
				Completion();
				return;
			}

			StartTask(*Chunk, RequestID, MoveTemp(Completion), MoveTemp(ProfilingContext));
		}, LOD);

	return true;
}

void ATerrainChunk::QueueCompletedGenerationResult(ETerrainGenerationTaskType Type, TWeakObjectPtr<ATerrainChunk> WeakChunk, uint64 RequestID, TFunction<ETerrainRequestOutcome(ATerrainChunk&)> ApplyResult, FTerrainGenerationScheduler::FCompletion Completion, const FTerrainProfilingContext& ProfilingContext)
{
	check(IsInGameThread());

	ATerrainChunk* Chunk = WeakChunk.Get();

	if (!IsValid(Chunk) || Chunk->GenerationID != RequestID)
	{
		ProfilingContext.FinishRequest(ETerrainRequestOutcome::InvalidatedAfterDispatch);
		Completion();
		return;
	}

	const auto Scheduler = Chunk->GenerationScheduler.Pin();

	if (!Scheduler.IsValid())
	{
		ProfilingContext.FinishRequest(ETerrainRequestOutcome::SchedulerUnavailable);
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
		[WeakChunk, RequestID, ApplyResult = MoveTemp(ApplyResult)]() -> ETerrainRequestOutcome
		{
			ATerrainChunk* TargetChunk = WeakChunk.Get();

			if (!IsValid(TargetChunk) || TargetChunk->GenerationID != RequestID)
			{
				return ETerrainRequestOutcome::InvalidatedAfterDispatch;
			}

			return ApplyResult ? ApplyResult(*TargetChunk) : ETerrainRequestOutcome::Abandoned;
		},
		MoveTemp(Completion), ProfilingContext);
}

FTerrainMeshMemoryData ATerrainChunk::GetProceduralMeshMemory(UProceduralMeshComponent* MeshComponent)
{
	check(IsInGameThread());

	FTerrainMeshMemoryData Result;

	if (!IsValid(MeshComponent))
	{
		return Result;
	}

	const int32 NumSections = MeshComponent->GetNumSections();

	for (int32 SectionIndex = 0; SectionIndex < NumSections; ++SectionIndex)
	{
		const FProcMeshSection* Section = MeshComponent->GetProcMeshSection(SectionIndex);

		if (!Section)
		{
			continue;
		}

		++Result.SectionCount;

		Result.VertexCount += static_cast<uint64>(Section->ProcVertexBuffer.Num());

		Result.IndexCount += static_cast<uint64>(Section->ProcIndexBuffer.Num());

		Result.VertexBufferBytes += static_cast<uint64>(Section->ProcVertexBuffer.GetAllocatedSize());

		Result.IndexBufferBytes += static_cast<uint64>(Section->ProcIndexBuffer.GetAllocatedSize());
	}

	return Result;
}

void ATerrainChunk::CollectTextureMemory(FTerrainChunkMemoryData& OutMemoryData) const
{
	check(IsInGameThread());

	const UTexture2D* TerrainTexture = nullptr;
	const UTexture2D* NoiseTexture = nullptr;

	if (IsValid(TerrainMaterialInstance))
	{
		TerrainTexture = Cast<UTexture2D>(
			TerrainMaterialInstance->K2_GetTextureParameterValue(TEXT("Texture")));
	}

	if (IsValid(NoiseMapMaterialInstance))
	{
		NoiseTexture = Cast<UTexture2D>(
			NoiseMapMaterialInstance->K2_GetTextureParameterValue(TEXT("Texture")));
	}

	auto AccountTexture = [&OutMemoryData](const UTexture2D* Texture)
	{
		if (!IsValid(Texture) || !Texture->HasAnyFlags(RF_Transient))
		{
			return;
		}

		const int32 Width = Texture->GetSizeX();
		const int32 Height = Texture->GetSizeY();

		if (Width <= 0 || Height <= 0)
		{
			return;
		}

		++OutMemoryData.TextureCount;

		OutMemoryData.EstimatedTextureBytes +=
			static_cast<uint64>(Width)
			* static_cast<uint64>(Height)
			* 4ull;
	};

	AccountTexture(TerrainTexture);

	if (NoiseTexture != TerrainTexture)
	{
		AccountTexture(NoiseTexture);
	}
}

void ATerrainChunk::BuildMemorySnapshot(FTerrainChunkMemoryData& OutMemoryData) const
{
	check(IsInGameThread());

	OutMemoryData = FTerrainChunkMemoryData();

	OutMemoryData.NoiseValuesBytes = NoiseMap.GetValuesAllocatedBytes();

	OutMemoryData.NoiseColorsBytes = NoiseMap.GetColorsAllocatedBytes();

	OutMemoryData.CachedMeshDataBytes = TerrainMeshData.GetAllocatedBytes();

	OutMemoryData.VisualMesh = GetProceduralMeshMemory(TerrainMesh);

	OutMemoryData.CollisionMesh = GetProceduralMeshMemory(CollisionMesh);

	CollectTextureMemory(OutMemoryData);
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

FTerrainProfilerPtr ATerrainChunk::GetTerrainProfiler() const
{
	check(IsInGameThread());

	const auto Scheduler = GenerationScheduler.Pin();

	return Scheduler.IsValid()
		? Scheduler->GetProfiler()
		: FTerrainProfilerPtr();
}

void ATerrainChunk::ApplyEditorTransactionPolicy()
{
#if WITH_EDITOR
	const UWorld* World = GetWorld();

	if (!World || World->WorldType != EWorldType::Editor)
	{
		return;
	}

	ClearFlags(RF_Transactional);

	TInlineComponentArray<UActorComponent*> Components;
	GetComponents(Components);

	for (UActorComponent* Component : Components)
	{
		if (IsValid(Component))
		{
			Component->ClearFlags(RF_Transactional);
		}
	}
#endif
}