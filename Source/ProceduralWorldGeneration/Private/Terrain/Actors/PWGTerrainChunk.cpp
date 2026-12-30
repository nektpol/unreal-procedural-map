// Developed by Neko Creative Technologies


#include "Terrain/Actors/PWGTerrainChunk.h"
#include "Terrain/Actors/PWGCollisionMeshComponent.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Modifiers/PWGHeightEdits.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"
#include "Biomes/PWGBiomeSampler.h"
#include "Terrain/Surface/PWGSurfaceLibrary.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include "Terrain/Foliage/PWGFoliageComponent.h"
#include "Terrain/Foliage/PWGGrassBuild.h"
#include "Async/Async.h"
#include "Terrain/Foliage/PWGFoliageDefinition.h"
#include "Misc/Crc.h"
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
#include "Profiling/PWGTerrainProfilingContext.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "Components/ActorComponent.h"
#include "Engine/World.h"


static void CreatePWGFlatSection(UProceduralMeshComponent* Target, double HalfSize);

APWGTerrainChunk::APWGTerrainChunk()
{
	PrimaryActorTick.bCanEverTick = false;

	TerrainMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("TerrainMesh"));
	SetRootComponent(TerrainMesh);

	TerrainMesh->bUseAsyncCooking = true;
	TerrainMesh->bUseComplexAsSimpleCollision = true;

	TerrainMesh->SetCanEverAffectNavigation(false);
	TerrainMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TerrainMesh->SetVisibleInRayTracing(false);
	
	Grass = CreateDefaultSubobject<UPWGFoliageComponent>(TEXT("Grass"));
	Grass->SetupAttachment(TerrainMesh);
	GrassMedium = CreateDefaultSubobject<UPWGFoliageComponent>(TEXT("GrassMedium"));
	GrassMedium->SetupAttachment(TerrainMesh);
	GrassNear = CreateDefaultSubobject<UPWGFoliageComponent>(TEXT("GrassNear"));
	GrassNear->SetupAttachment(TerrainMesh);

	WaterMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("WaterMesh"));
	WaterMesh->SetupAttachment(TerrainMesh);
	WaterMesh->SetVisibility(false);
	WaterMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WaterMesh->SetGenerateOverlapEvents(false);
	WaterMesh->SetCanEverAffectNavigation(false);
	WaterMesh->SetCastShadow(false);
	WaterMesh->SetVisibleInRayTracing(false);

	CollisionMesh = CreateDefaultSubobject<UPWGCollisionMeshComponent>(TEXT("CollisionMesh"));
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

void APWGTerrainChunk::SetChunkParameters(const FChunkGenerationParameters& InGenerationParameters)
{
	const FTerrainProfilerPtr Profiler = GetTerrainProfiler();

	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkParameterAssignment);
	PWG_PROFILE_CHUNK_SCOPE(Profiler, ChunkParameterAssignment, ChunkCoordinate, InGenerationParameters.LevelOfDetail, 0);

	InvalidateGenerationRequests();
	InvalidateGeneratedTextures(CurrentLOD);

	ResetAllGrass();
	ResetWater();
	GenerationParameters = InGenerationParameters;
	ConfigureGrassLayers();

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkNoiseDataRelease);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, ChunkNoiseDataRelease, ChunkCoordinate, CurrentLOD, 0);

		NoiseMap = FNoiseMap();
	}

	SurfaceDataTexture = nullptr;
	SurfaceInstance = nullptr;
	SurfaceGrid = {};
	CurrentLOD = INDEX_NONE;
	StreamingLOD = DesiredLOD = GenerationParameters.LevelOfDetail;

	bCollisionRequired = false;
	bCollisionMeshGenerated = false;
}

void APWGTerrainChunk::GenerateChunk()
{
	if (bHeightRefresh) return;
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
			ApplyGrayscaleTextureToMesh();
			GeneratePlane();
		}
		break;

	case ENoiseDrawType::Color:
		ApplyColoredTextureToMesh();

		GeneratePlane();

		break;

	case ENoiseDrawType::Mesh:
		RequestMeshData();

		break;

	default:
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("APWGTerrainChunk::GenerateChunk - Invalid draw type"));

		break;
	}
}

void APWGTerrainChunk::GenerateNoiseMap()
{
	InvalidateGeneratedTextures(CurrentLOD);
	NoiseMap = FNoiseMap::GenerateNoiseMap(GenerationParameters.MapChunkSize, GenerationParameters.MapChunkSize, GenerationParameters.NoiseGenerationParameters);
	if (auto Apply = FPWGHeightEdits::Capture(Cast<APWGTerrainManager>(GetOwner()), GenerationParameters,
		GetActorLocation(), FIntPoint::ZeroValue, GenerationParameters.MapChunkSize)) Apply(NoiseMap);
}

TArray<FPWGSurfaceContribution> APWGTerrainChunk::SampleSurfaceBlend(FVector2D WorldXY) const
{
	if (!SurfaceGrid.Cells) return {};
	const double Size = GenerationParameters.GetChunkWorldSize();
	if (Size <= 0) return {};
	const auto Delta = (WorldXY - FVector2D(GetActorLocation())) / Size;
	return SurfaceGrid.Sample({Delta.X + .5, .5 - Delta.Y});
}

void APWGTerrainChunk::ResetChunk()
{
	SetNavigationRequired(false);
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
	ResetAllGrass();
	ResetWater();

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkCollisionStateUpdate);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, ChunkCollisionStateUpdate, ChunkCoordinate, PreviousLOD, 0);

		CollisionMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

		bCollisionRequired = false;
		bCollisionMeshGenerated = false;
	}

	SurfaceDataTexture = nullptr;
	SurfaceInstance = nullptr;
	SurfaceGrid = {};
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
		ClearExtraCollision();
	}

	InvalidateGeneratedTextures(PreviousLOD);
}

void APWGTerrainChunk::ApplyColoredTextureToMesh()
{
	if (!IsValid(GenerationParameters.TerrainPalette) || GenerationParameters.TerrainPalette->TerrainTypes.IsEmpty())
	{
		InvalidateColoredTexture();
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("APWGTerrainChunk::ApplyColoredTextureToMesh - Invalid terrain palette"));
		return;
	}

	if (!IsValid(TerrainMaterialInstance))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("APWGTerrainChunk::ApplyColoredTextureToMesh - Invalid terrain material instance"));
		return;
	}

	const FTerrainProfilerPtr Profiler = GetTerrainProfiler();

	if (!IsCachedColoredTextureValid())
	{
		InvalidateColoredTexture();
		InvalidateGrayscaleTexture();

		{
			TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureCreation);
			PWG_PROFILE_CHUNK_SCOPE(Profiler, TextureCreation, ChunkCoordinate, CurrentLOD, 0);

			FTerrainProfilingContext ProfilingContext;
			ProfilingContext.Profiler = Profiler;
			ProfilingContext.ChunkCoordinate = ChunkCoordinate;
			ProfilingContext.LOD = CurrentLOD;

			if (const auto Scheduler = GenerationScheduler.Pin())
			{
				ProfilingContext.MemoryTracker = Scheduler->GetMemoryTracker();
			}

			CachedColoredTexture = UPWGNoiseMapFunctionLibrary::GenerateColoredTextureFromNoiseMapProfiled(NoiseMap, GenerationParameters.TerrainPalette, ProfilingContext, RetainedTextureResource.Get(), true);
			if (IsValid(CachedColoredTexture))
			{
				SetRetainedTextureResource(CachedColoredTexture.Get());
			}
		}

		if (!IsValid(CachedColoredTexture))
		{
			UE_LOG(ProceduralWorldGeneration, Warning, TEXT("APWGTerrainChunk::ApplyColoredTextureToMesh - Invalid terrain texture"));
			return;
		}

		CachedTerrainPalette = GenerationParameters.TerrainPalette.Get();
		const TArray<FTerrainType>& TerrainTypes = GenerationParameters.TerrainPalette->TerrainTypes;
		CachedTerrainPaletteEntries.Reserve(TerrainTypes.Num());

		for (const FTerrainType& TerrainType : TerrainTypes)
		{
			CachedTerrainPaletteEntries.Emplace(TerrainType.HeightThreshold, TerrainType.Color);
		}
	}
	else
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureContentCacheHit);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, TextureContentCacheHit, ChunkCoordinate, CurrentLOD, 0);
	}

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureMaterialAssignment);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, TextureMaterialAssignment, ChunkCoordinate, CurrentLOD, 0);

		TerrainMaterialInstance->SetTextureParameterValue(TEXT("Texture"), CachedColoredTexture.Get());
		TerrainMesh->SetMaterial(0, TerrainMaterialInstance);
	}
}

void APWGTerrainChunk::ApplyGrayscaleTextureToMesh()
{
	const FTerrainProfilerPtr Profiler = GetTerrainProfiler();

	if (!IsValid(NoiseMapMaterialInstance))
	{
		return;
	}

	if (!IsValid(CachedGrayscaleTexture))
	{
		InvalidateColoredTexture();
		InvalidateGrayscaleTexture();
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureCreation);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, TextureCreation, ChunkCoordinate, CurrentLOD, 0);

		FTerrainProfilingContext ProfilingContext;
		ProfilingContext.Profiler = Profiler;
		ProfilingContext.ChunkCoordinate = ChunkCoordinate;
		ProfilingContext.LOD = CurrentLOD;

		if (const auto Scheduler = GenerationScheduler.Pin())
		{
			ProfilingContext.MemoryTracker = Scheduler->GetMemoryTracker();
		}

		CachedGrayscaleTexture = NoiseMap.GenerateOrUpdateTexture(false, ProfilingContext, RetainedTextureResource.Get());
		if (IsValid(CachedGrayscaleTexture))
		{
			SetRetainedTextureResource(CachedGrayscaleTexture.Get());
		}
	}
	else
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureContentCacheHit);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, TextureContentCacheHit, ChunkCoordinate, CurrentLOD, 0);
	}

	if (IsValid(CachedGrayscaleTexture))
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureMaterialAssignment);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, TextureMaterialAssignment, ChunkCoordinate, CurrentLOD, 0);

		NoiseMapMaterialInstance->SetTextureParameterValue(TEXT("Texture"), CachedGrayscaleTexture.Get());
		TerrainMesh->SetMaterial(0, NoiseMapMaterialInstance);
	}
}

bool APWGTerrainChunk::IsCachedColoredTextureValid() const
{
	const UPWGTerrainPalette* Palette = GenerationParameters.TerrainPalette.Get();

	if (!IsValid(CachedColoredTexture) || !IsValid(Palette) || CachedTerrainPalette.Get() != Palette)
	{
		return false;
	}

	const TArray<FTerrainType>& TerrainTypes = Palette->TerrainTypes;

	if (TerrainTypes.Num() != CachedTerrainPaletteEntries.Num())
	{
		return false;
	}

	for (int32 Index = 0; Index < TerrainTypes.Num(); ++Index)
	{
		const FTerrainType& TerrainType = TerrainTypes[Index];
		const TPair<float, FColor>& CachedEntry = CachedTerrainPaletteEntries[Index];
		const bool bCurrentFinite = FMath::IsFinite(TerrainType.HeightThreshold);
		const bool bCachedFinite = FMath::IsFinite(CachedEntry.Key);

		// The palette evaluator ignores all non-finite thresholds.
		if (bCurrentFinite != bCachedFinite)
		{
			return false;
		}

		if (bCurrentFinite && (TerrainType.HeightThreshold != CachedEntry.Key || TerrainType.Color != CachedEntry.Value))
		{
			return false;
		}
	}

	return true;
}

void APWGTerrainChunk::InvalidateColoredTexture()
{
	CachedColoredTexture = nullptr;
	CachedTerrainPalette.Reset();
	CachedTerrainPaletteEntries.Reset();

	if (IsValid(TerrainMaterialInstance))
	{
		TerrainMaterialInstance->SetTextureParameterValue(TEXT("Texture"), nullptr);
	}
}

void APWGTerrainChunk::InvalidateGrayscaleTexture()
{
	CachedGrayscaleTexture = nullptr;

	if (IsValid(NoiseMapMaterialInstance))
	{
		NoiseMapMaterialInstance->SetTextureParameterValue(TEXT("Texture"), nullptr);
	}
}

void APWGTerrainChunk::InvalidateGeneratedTextures(int32 LOD)
{
	// Preserve the legacy scope for comparison: this now releases content references only.
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkTextureRelease);
	PWG_PROFILE_CHUNK_SCOPE(GetTerrainProfiler(), ChunkTextureRelease, ChunkCoordinate, LOD, 0);

	InvalidateColoredTexture();
	InvalidateGrayscaleTexture();
}

void APWGTerrainChunk::SetRetainedTextureResource(UTexture2D* Texture)
{
	if (RetainedTextureResource.Get() == Texture)
	{
		return;
	}

	if (RetainedTextureResource)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureResourceRelease);
		PWG_PROFILE_CHUNK_SCOPE(GetTerrainProfiler(), TextureResourceRelease, ChunkCoordinate, CurrentLOD, 0);
		RetainedTextureResource = nullptr;
	}

	RetainedTextureResource = Texture;
}

void APWGTerrainChunk::InitializeMaterials()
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

bool APWGTerrainChunk::EnsureNoiseMap()
{
	if (NoiseMap.IsValid() && NoiseMap.GetWidth() == GenerationParameters.MapChunkSize && NoiseMap.GetHeight() == GenerationParameters.MapChunkSize)
	{
		return true;
	}

	RequestNoiseMap();

	return false;
}

void APWGTerrainChunk::GeneratePlane()
{
	if (!IsValid(TerrainMesh))
	{
		return;
	}

	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_PlaneMeshCreation);
	PWG_PROFILE_CHUNK_SCOPE(GetTerrainProfiler(), PlaneMeshCreation, ChunkCoordinate, INDEX_NONE, 0);

	const double HalfSize = GenerationParameters.GetChunkWorldSize() * 0.5;

	CreatePWGFlatSection(TerrainMesh, HalfSize);
}

void FPWGGrassLayer::Clear()
{
	Build.Reset();
	bNeedsBuild = false;
	if (!FarBatch) return;
	FarBatch->ResetGrass();
	MediumBatch->ResetGrass();
	NearBatch->ResetGrass();
}

void APWGTerrainChunk::ConfigureGrassLayers()
{
	// Retain registered batches across pooled assignments, but release old definitions.
	for (FPWGGrassLayer& Layer : GrassLayers) Layer.Definition = nullptr;
	int32 Count = 0;
	auto AddLayer = [this, &Count](UPWGFoliageDefinition* Definition, bool bBase)
	{
		if (!IsValid(Definition)) return;
		if (GrassLayers.ContainsByPredicate([Definition](const FPWGGrassLayer& Layer) { return Layer.Definition == Definition; })) return;
		if (Count == GrassLayers.Num()) GrassLayers.AddDefaulted();
		FPWGGrassLayer& Layer = GrassLayers[Count++];
		Layer.Definition = Definition;
		// Stable across list edits and reloads. Preserve the original base grass seed exactly.
		Layer.SeedSalt = bBase ? 0 : FCrc::StrCrc32(*Definition->GetPathName());
	};
	AddLayer(GenerationParameters.GrassDefinition.Get(), true);
	for (UPWGFoliageDefinition* Definition : GenerationParameters.AdditionalGrassDefinitions)
	{
		AddLayer(Definition, false);
	}
	if (Count > 0)
	{
		GrassLayers[0].FarBatch = Grass;
		GrassLayers[0].MediumBatch = GrassMedium;
		GrassLayers[0].NearBatch = GrassNear;
	}
}

void APWGTerrainChunk::SetGrassDistanceSquared(double DistanceSquared)
{
	const bool bVisibleMesh = IsChunkVisible() && GenerationParameters.DrawType == ENoiseDrawType::Mesh;
	for (FPWGGrassLayer& Layer : GrassLayers)
	{
		const UPWGFoliageDefinition* D = Layer.Definition.Get();
		const bool bInRange = bVisibleMesh && IsValid(D) && IsValid(D->Mesh.Get())
			&& D->GenerationDistance > 0.f && DistanceSquared <= FMath::Square(double(D->GenerationDistance));
		if (Layer.bInRange == bInRange) continue;
		Layer.bInRange = bInRange;
		RefreshGrassLayer(Layer);
	}
}

void APWGTerrainChunk::ResetAllGrass()
{
	GrassSurface.Reset();
	for (FPWGGrassLayer& Layer : GrassLayers)
	{
		Layer.bInRange = false;
		Layer.Clear();
	}
}

void APWGTerrainChunk::RefreshGrass()
{
	GrassSurface.Reset();
	for (FPWGGrassLayer& Layer : GrassLayers)
	{
		if (Layer.bInRange) RefreshGrassLayer(Layer);
	}
}

void APWGTerrainChunk::RefreshGrassLayer(FPWGGrassLayer& Layer)
{
	const FProcMeshSection* Section = Layer.bInRange && IsChunkVisible() && CurrentLOD != INDEX_NONE && TerrainMesh->GetNumSections() > 0
		? TerrainMesh->GetProcMeshSection(0) : nullptr;
	if (!Section)
	{
		Layer.Clear();
		return;
	}

	if (!Layer.FarBatch)
	{
		auto CreateBatch = [this]()
		{
			auto* Batch = NewObject<UPWGFoliageComponent>(this, NAME_None, RF_Transient);
			Batch->SetupAttachment(TerrainMesh);
			Batch->RegisterComponent();
			return Batch;
		};
		Layer.FarBatch = CreateBatch();
		Layer.MediumBatch = CreateBatch();
		Layer.NearBatch = CreateBatch();
	}
	if (GetWorld()->IsGameWorld() && GenerationScheduler.IsValid() && Cast<APWGTerrainManager>(GetOwner()))
	{
		// Defer until the manager has accepted all mesh changes for this frame.
		Layer.Build.Reset();
		Layer.bNeedsBuild = true;
		return;
	}
	Layer.FarBatch->BuildLayer(GenerationParameters, ChunkCoordinate, *Section, Layer.Definition.Get(), Layer.SeedSalt, *Layer.MediumBatch, *Layer.NearBatch);
}

void APWGTerrainChunk::PumpGrass(FPWGGrassBudget& Budget)
{
	if (CurrentLOD == INDEX_NONE || !IsChunkVisible()) return;
	for (auto& Layer : GrassLayers)
	{
		if (!Layer.bInRange || (!Layer.bNeedsBuild && !Layer.Build)) continue;
		if (CurrentLOD != DesiredLOD)
		{
			// A reversal can restore the old desired LOD without publishing a replacement.
			Layer.Build.Reset();
			Layer.bNeedsBuild = true;
			continue;
		}
		const auto* D = Layer.Definition.Get();
		if (!IsValid(D) || !IsValid(D->Mesh.Get()))
		{
			Layer.Clear();
			continue;
		}
		if (Layer.bNeedsBuild)
		{
			// Limit both queued snapshots and completed results waiting for upload.
			if (Budget.Outstanding.Num() >= 4 || !Budget.HasTime()) continue;
			auto Surface = GrassSurface.Pin();
			if (!Surface)
			{
				const auto* Section = TerrainMesh->GetProcMeshSection(0);
				if (!Section) continue;
				Surface = MakeShared<FPWGGrassSurface>(*Section);
				GrassSurface = Surface;
			}
			Layer.Build = MakeShared<FPWGGrassBuild>(GenerationParameters, ChunkCoordinate, *D, Layer.SeedSalt,
				Cast<APWGTerrainManager>(GetOwner()), FVector2D(GetActorLocation()));
			Budget.Outstanding.Add(Layer.Build);
			Layer.bNeedsBuild = false;
			Async(EAsyncExecution::ThreadPool, [Build = Layer.Build, Surface = MoveTemp(Surface)]()
			{
				if (!Build.IsUnique()) Build->Generate(*Surface);
			});
		}
		if (!Layer.Build->bReady.Load()) continue;
		UPWGFoliageComponent* Targets[] = {Layer.FarBatch.Get(), Layer.MediumBatch.Get(), Layer.NearBatch.Get()};
		while (Budget.HasTime())
		{
			if (Layer.Build->Submit(*Targets[Layer.Build->BandIndex], D->Mesh.Get(), Budget.Remaining))
			{
				Layer.Build.Reset();
				break;
			}
		}
	}
}

void APWGTerrainChunk::ResetWater()
{
	bHasWater = false;
	WaterMesh->SetVisibility(false);
	WaterMesh->SetMaterial(0, nullptr);
	// Keep the single quad for reuse across assignments.
}

void APWGTerrainChunk::UpdateWater(const FTerrainMeshData& MeshData)
{
	const double Size = GenerationParameters.GetChunkWorldSize();
	const float Level = GenerationParameters.WaterLevel;
	bHasWater = false;
	if (GenerationParameters.DrawType == ENoiseDrawType::Mesh &&
		IsValid(GenerationParameters.WaterSurfaceMaterial.Get()) &&
		FMath::IsFinite(Level) && FMath::IsFinite(Size) && Size > 0.0)
	{
		if (IsValid(TerrainMaterialInstance))
		{
			TerrainMaterialInstance->SetScalarParameterValue(TEXT("WaterLevel"), Level);
			TerrainMaterialInstance->SetScalarParameterValue(TEXT("TerrainBaseZ"), static_cast<float>(GetActorLocation().Z));
		}

		// Check the accepted visual LOD in local space, including its boundary.
		for (const FVector& Vertex : MeshData.GetVertices())
		{
			if (Vertex.Z < Level)
			{
				bHasWater = true;
				break;
			}
		}
	}

	if (bHasWater)
	{
		if (WaterPlaneSize != Size || WaterMesh->GetNumSections() == 0)
		{
			CreatePWGFlatSection(WaterMesh, Size * 0.5);
			WaterPlaneSize = Size;
		}
		WaterMesh->SetRelativeLocation(FVector(0, 0, Level));
		WaterMesh->SetMaterial(0, GenerationParameters.WaterSurfaceMaterial.Get());
	}
	WaterMesh->SetVisibility(bHasWater && IsChunkVisible());
}

static void CreatePWGFlatSection(UProceduralMeshComponent* Target, double HalfSize)
{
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

	Target->CreateMeshSection(
		0,
		Vertices,
		Triangles,
		Normals,
		UVs,
		TArray<FColor>(),
		Tangents,
		false);
}

FBox2D APWGTerrainChunk::GetChunkBounds() const
{
	const FVector2D Center(GetActorLocation().X, GetActorLocation().Y);
	const double HalfSize = GenerationParameters.GetChunkWorldSize() * 0.5;
	const FVector2D Extent(HalfSize, HalfSize);

	return FBox2D(Center - Extent, Center + Extent);
}

double APWGTerrainChunk::GetSquaredDistanceToChunk(const FVector2D& Position) const
{
	return GetChunkBounds().ComputeSquaredDistanceToPoint(Position);
}

void APWGTerrainChunk::SetChunkVisible(bool bVisible)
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
	WaterMesh->SetVisibility(bVisible && bHasWater);
	if (!bVisible)
	{
		ResetAllGrass();
	}

	if (bVisible && NoiseMap.IsValid())
	{
		InitializeMaterials();

		if (GenerationParameters.DrawType != ENoiseDrawType::Mesh && !IsVisualReady())
		{
			GenerateChunk();
		}
	}
}

bool APWGTerrainChunk::IsChunkVisible() const
{
	return TerrainMesh->IsVisible();
}

void APWGTerrainChunk::SetLOD(int32 NewLOD)
{
	StreamingLOD = NewLOD == INDEX_NONE ? INDEX_NONE : FMath::Clamp(NewLOD, 0, 6);
	const int32 ValidLOD = BuildMap().ResolveVisualLOD(StreamingLOD);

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
	if (bHeightRefresh) return;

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

bool APWGTerrainChunk::IsNoiseReady() const
{
	return NoiseMap.IsValid();
}

bool APWGTerrainChunk::IsVisualReady() const
{
	if (!IsValid(TerrainMesh))
	{
		return false;
	}

	return IsNoiseReady() && TerrainMesh->GetNumSections() > 0;
}

bool APWGTerrainChunk::IsCollisionReady() const
{
	if (!IsValid(CollisionMesh))
	{
		return false;
	}

	return bCollisionMeshGenerated && CollisionMesh->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics;
}

bool APWGTerrainChunk::IsReady(ETerrainReadinessType ReadinessType) const
{
	if (bHeightRefresh) return false;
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

bool APWGTerrainChunk::TryWorldToSampleCoordinate(const FVector2D& WorldLocation, FVector2D& OutSampleCoordinate) const
{
	const FVector2D ChunkCenter(GetActorLocation().X, GetActorLocation().Y);

	return FPWGTerrainCoordinateUtility::TryWorldToSampleCoordinate(
		WorldLocation,
		ChunkCenter,
		GenerationParameters.GetScaledCellSize(),
		GenerationParameters.MapChunkSize,
		OutSampleCoordinate);
}

bool APWGTerrainChunk::TrySampleToWorldCoordinate(const FVector2D& SampleCoordinate, FVector2D& OutWorldLocation) const
{
	const FVector2D ChunkCenter(GetActorLocation().X, GetActorLocation().Y);

	return FPWGTerrainCoordinateUtility::TrySampleToWorldCoordinate(
		SampleCoordinate,
		ChunkCenter,
		GenerationParameters.GetScaledCellSize(),
		GenerationParameters.MapChunkSize,
		OutWorldLocation);
}

bool APWGTerrainChunk::TryGetNoiseValueAtLocation(const FVector2D& WorldLocation, float& OutNoiseValue) const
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

bool APWGTerrainChunk::TryGetTerrainHeightAtLocation(const FVector2D& WorldLocation, float& OutHeight) const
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

	if (!FPWGTerrainHeightEvaluator::TrySampleHeight(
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

void APWGTerrainChunk::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkEndPlay);
	PWG_PROFILE_CHUNK_SCOPE(GetTerrainProfiler(), ChunkEndPlay, ChunkCoordinate, CurrentLOD, 0);

	InvalidateGenerationRequests();
	InvalidateGeneratedTextures(CurrentLOD);
	SetRetainedTextureResource(nullptr);

	GenerationScheduler.Reset();

	Super::EndPlay(EndPlayReason);
}

void APWGTerrainChunk::Destroyed()
{
	CancelCollisionCook();
	// Editor-world destruction can happen without EndPlay.
	if (RetainedTextureResource || CachedColoredTexture || CachedGrayscaleTexture)
	{
		InvalidateGeneratedTextures(CurrentLOD);
		SetRetainedTextureResource(nullptr);
	}

	Super::Destroyed();
}

void APWGTerrainChunk::RequestNoiseMap()
{
	if (bNoiseMapRequested)
	{
		return;
	}

	bNoiseMapRequested = QueueGenerationTask(
		ETerrainGenerationTaskType::Noise,
		[](APWGTerrainChunk& Chunk, uint64 RequestID, FPWGTerrainGenerationScheduler::FCompletion Completion, FTerrainProfilingContext ProfilingContext)
		{
			const TWeakObjectPtr<APWGTerrainChunk> WeakThis(&Chunk);

			FPWGTerrainGenerationTask::RequestTrackedNoiseMap(
				Chunk.GenerationParameters.MapChunkSize,
				Chunk.GenerationParameters.MapChunkSize,
				Chunk.GenerationParameters.NoiseGenerationParameters,
				[WeakThis, RequestID, ProfilingContext, Completion = MoveTemp(Completion)](FTerrainTrackedNoiseMapPtr Payload) mutable
				{
					QueueCompletedGenerationResult(
						ETerrainGenerationTaskType::Noise,
						WeakThis,
						RequestID,
						[Payload = MoveTemp(Payload)](APWGTerrainChunk& TargetChunk) mutable -> ETerrainRequestOutcome
						{
							if (TargetChunk.bHeightRefresh)
							{
								TargetChunk.bNoiseMapRequested = false;
								if (!Payload->GetData().IsValid()) return ETerrainRequestOutcome::InvalidGeneratedData;
								TargetChunk.PendingHeights = MoveTemp(Payload);
								TargetChunk.AdvanceHeightRefresh();
								TargetChunk.NotifyEditorRefresh();
								return ETerrainRequestOutcome::Applied;
							}
							const ETerrainRequestOutcome Outcome = TargetChunk.OnNoiseMapReceived(Payload->TakeData());

							Payload.Reset();

							return Outcome;
						},
						MoveTemp(Completion),
						ProfilingContext);
				},
				ProfilingContext, FPWGHeightEdits::Capture(Cast<APWGTerrainManager>(Chunk.GetOwner()), Chunk.GenerationParameters,
					Chunk.GetActorLocation(), FIntPoint::ZeroValue, Chunk.GenerationParameters.MapChunkSize),
				Chunk.bHeightRefresh ? Chunk.NoiseMap.CopySource() : FNoiseMap());
		});
}

ETerrainRequestOutcome APWGTerrainChunk::OnNoiseMapReceived(FNoiseMap InNoiseMap)
{
	bNoiseMapRequested = false;

	if (!InNoiseMap.IsValid())
	{
		return ETerrainRequestOutcome::InvalidGeneratedData;
	}

	InvalidateGeneratedTextures(CurrentLOD);
	SurfaceDataTexture = nullptr;
	SurfaceInstance = nullptr;
	SurfaceGrid = {};
	NoiseMap = MoveTemp(InNoiseMap);
	DesiredLOD = NoiseMap.ResolveVisualLOD(StreamingLOD);

	GenerateChunk();
	
	if (bCollisionRequired)
	{
		RequestCollisionData();
	}

	return ETerrainRequestOutcome::Applied;
}

void APWGTerrainChunk::RequestMeshData()
{
	if (RequestedLOD != INDEX_NONE || DesiredLOD == INDEX_NONE || (!bHeightRefresh && CurrentLOD == DesiredLOD) || !BuildMap().IsValid())
	{
		return;
	}

	RequestedLOD = DesiredLOD;

	const bool bQueued = QueueGenerationTask(
		ETerrainGenerationTaskType::Mesh,
		[](APWGTerrainChunk& Chunk, uint64 RequestID, FPWGTerrainGenerationScheduler::FCompletion Completion, FTerrainProfilingContext ProfilingContext)
		{
			if (Chunk.DesiredLOD == INDEX_NONE || (!Chunk.bHeightRefresh && Chunk.CurrentLOD == Chunk.DesiredLOD))
			{
				Chunk.RequestedLOD = INDEX_NONE;

				ProfilingContext.FinishRequest(ETerrainRequestOutcome::NoLongerRequired);
				Completion();
				return;
			}

			const TWeakObjectPtr<APWGTerrainChunk> WeakThis(&Chunk);

			Chunk.RequestedLOD = Chunk.DesiredLOD;

			ProfilingContext.LOD = Chunk.RequestedLOD;

			TSharedPtr<const FPWGBiomeShading> Shading;
			const auto* Manager = Cast<APWGTerrainManager>(Chunk.GetOwner());
			const bool bBuildGrid = Manager && Manager->SurfaceLibrary && Manager->SurfaceBlend.CellsPerChunk > 0 && (Chunk.bHeightRefresh || Chunk.SurfaceGrid.Cells == 0);
			if (Manager && (Manager->BiomeTintStrength > 0.f || bBuildGrid))
			{
				auto Inputs = MakeShared<FPWGBiomeShading>(FPWGBiomeShading{
					Manager->MakeBiomeSampler(), FVector2D(Chunk.GetActorLocation()),
					Chunk.GenerationParameters.WaterLevel, Manager->BiomeTintStrength});
				if (bBuildGrid)
				{
					Inputs->Surfaces = FPWGSurfacePlan::Capture(Manager->SurfaceLibrary.Get(), Inputs->Sampler.GetRules(), Manager->SurfaceBlend);
					if (Manager->ModifierRegistry)
						Manager->ModifierRegistry->CaptureSurfaceMasks(Inputs->Surfaces,Chunk.GetChunkBounds(),Manager->SurfaceBlend.MaskCellsPerChunk);
				}
				Shading = Inputs;
			}

			FPWGTerrainGenerationTask::RequestTrackedMeshData(
				Chunk.BuildMap(),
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
						[Payload = MoveTemp(Payload)](APWGTerrainChunk& TargetChunk) mutable -> ETerrainRequestOutcome
						{
							if (TargetChunk.bHeightRefresh)
							{
								TargetChunk.PendingLOD = TargetChunk.RequestedLOD;
								TargetChunk.RequestedLOD = INDEX_NONE;
								TargetChunk.PendingVisual = MoveTemp(Payload);
								TargetChunk.NotifyEditorRefresh();
								return ETerrainRequestOutcome::Applied;
							}
							const ETerrainRequestOutcome Outcome = TargetChunk.OnMeshDataReceived(Payload->GetData());

							Payload.Reset();

							return Outcome;
						},
						MoveTemp(Completion),
						ProfilingContext);
				},
				ProfilingContext,
				false, MoveTemp(Shading));
		},
		RequestedLOD);

	if (!bQueued)
	{
		RequestedLOD = INDEX_NONE;
	}
}

ETerrainRequestOutcome APWGTerrainChunk::OnMeshDataReceived(const FTerrainMeshData& MeshData)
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

	CurrentLOD = CompletedLOD;
	if (MeshData.SurfaceGrid.Cells > 0) SurfaceGrid = MeshData.SurfaceGrid;

	// Queue the current texture contents before publishing the new mesh to the renderer.
	if (!ApplySurfaceMaterial()) ApplyColoredTextureToMesh();

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_VisualMeshSectionCreation);
		PWG_PROFILE_CHUNK_SCOPE(GetTerrainProfiler(), VisualMeshSectionCreation, ChunkCoordinate, CompletedLOD, 0);

		TerrainMesh->CreateMeshSection(
			0,
			MeshData.GetVertices(),
			MeshData.GetTriangles(),
			MeshData.GetNormals(),
			MeshData.GetUVs(),
			MeshData.GetBiomeUVs(), MeshData.GetBiomeUVs2(), {},
			MeshData.GetVertexColors(),
			MeshData.GetTangents(),
			false);
	}

	UpdateWater(MeshData);
	RefreshGrass();

	return ETerrainRequestOutcome::Applied;
}

void APWGTerrainChunk::SetCollisionRequired(bool bRequired)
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
		CancelCollisionCook();
		EnableCollisionTiles(ECollisionEnabled::NoCollision);
		return;
	}

	if (bCollisionMeshGenerated)
	{
		EnableCollisionTiles(ECollisionEnabled::QueryAndPhysics);
		return;
	}

	if (!bHeightRefresh) RequestCollisionData();
}

void APWGTerrainChunk::RequestCollisionData()
{
	if (!bCollisionRequired || bCollisionDataRequested || bCookReady || (!bHeightRefresh && bCollisionMeshGenerated) || !BuildMap().IsValid())
	{
		return;
	}

	bCollisionDataRequested = QueueGenerationTask(
		ETerrainGenerationTaskType::Collision,
		[](APWGTerrainChunk& Chunk, uint64 RequestID, FPWGTerrainGenerationScheduler::FCompletion Completion, FTerrainProfilingContext ProfilingContext)
		{
			if (!Chunk.bCollisionRequired)
			{
				Chunk.bCollisionDataRequested = false;

				ProfilingContext.FinishRequest(ETerrainRequestOutcome::NoLongerRequired);
				Completion();
				return;
			}

			const TWeakObjectPtr<APWGTerrainChunk> WeakThis(&Chunk);

			ProfilingContext.LOD = Chunk.BuildMap().UsesDetailedCollision() ? 0 : Chunk.GenerationParameters.CollisionLOD;

			FPWGTerrainGenerationTask::RequestTrackedMeshData(
				Chunk.BuildMap(),
				Chunk.GenerationParameters.GetScaledCellSize(),
				Chunk.GenerationParameters.GetScaledHeightMultiplier(),
				Chunk.GenerationParameters.HeightCurve,
				ProfilingContext.LOD,
				[WeakThis, RequestID, ProfilingContext, Completion = MoveTemp(Completion)](FTerrainTrackedMeshDataPtr Payload) mutable
				{
					QueueCompletedGenerationResult(
						ETerrainGenerationTaskType::Collision,
						WeakThis,
						RequestID,
						[Payload = MoveTemp(Payload)](APWGTerrainChunk& TargetChunk) mutable -> ETerrainRequestOutcome
						{
							if (TargetChunk.GenerationParameters.bAsyncCollisionCooking && TargetChunk.GetWorld()->IsGameWorld() &&
								TargetChunk.bCollisionRequired && !Payload->GetData().GetVertices().IsEmpty() && !Payload->GetData().GetTriangles().IsEmpty())
							{
								TargetChunk.StartCollisionCook(MoveTemp(Payload));
								return ETerrainRequestOutcome::Applied;
							}
							if (TargetChunk.bHeightRefresh)
							{
								TargetChunk.bCollisionDataRequested = false;
								TargetChunk.PendingCollision = MoveTemp(Payload);
								TargetChunk.NotifyEditorRefresh();
								return ETerrainRequestOutcome::Applied;
							}
							const ETerrainRequestOutcome Outcome = TargetChunk.OnCollisionDataReceived(Payload->GetData());

							Payload.Reset();

							return Outcome;
						},
						MoveTemp(Completion),
						ProfilingContext);
				},
				ProfilingContext,
				true, nullptr, Chunk.GenerationParameters.bAsyncCollisionCooking && Chunk.GetWorld()->IsGameWorld()
					? Chunk.GenerationParameters.CollisionTilesPerAxis : 1);
		},
		GenerationParameters.CollisionLOD);
}

ETerrainRequestOutcome APWGTerrainChunk::OnCollisionDataReceived(const FTerrainMeshData& MeshData)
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
		CollisionMesh->SetCanEverAffectNavigation(bNavigationRequired);
	}

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_CollisionCooking);
		PWG_PROFILE_CHUNK_SCOPE(Profiler, CollisionCooking, ChunkCoordinate, GenerationParameters.CollisionLOD, 0);

		ClearExtraCollision();
		LastCollisionTilesCooked = 1;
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

void APWGTerrainChunk::InvalidateGenerationRequests()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ChunkRequestInvalidation);
	PWG_PROFILE_CHUNK_SCOPE(GetTerrainProfiler(), ChunkRequestInvalidation, ChunkCoordinate, CurrentLOD, 0);

	++GenerationID;
	CancelCollisionCook();
	PublicationReadyFrame = MAX_uint64;
	bHeightRefresh = false;
	PendingHeights.Reset();
	PendingVisual.Reset();
	PendingCollision.Reset();
	PendingLOD = INDEX_NONE;

	bNoiseMapRequested = false;
	bCollisionDataRequested = false;

	RequestedLOD = INDEX_NONE;
}

bool APWGTerrainChunk::QueueGenerationTask(ETerrainGenerationTaskType Type, TFunction<void(APWGTerrainChunk&, uint64, FPWGTerrainGenerationScheduler::FCompletion, FTerrainProfilingContext)> StartTask, int32 LOD)
{
	const auto Scheduler = GenerationScheduler.Pin();

	if (!Scheduler.IsValid())
	{
		return false;
	}

	const uint64 RequestID = GenerationID;
	const TWeakObjectPtr<APWGTerrainChunk> WeakThis(this);

	Scheduler->Enqueue(
		Type,
		ChunkCoordinate,
		[WeakThis, RequestID]()
		{
			const APWGTerrainChunk* Chunk = WeakThis.Get();

			return IsValid(Chunk) && Chunk->GenerationID == RequestID;
		},
		[WeakThis, RequestID, StartTask = MoveTemp(StartTask)](FPWGTerrainGenerationScheduler::FCompletion Completion, FTerrainProfilingContext ProfilingContext)
		{
			APWGTerrainChunk* Chunk = WeakThis.Get();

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

void APWGTerrainChunk::QueueCompletedGenerationResult(ETerrainGenerationTaskType Type, TWeakObjectPtr<APWGTerrainChunk> WeakChunk, uint64 RequestID, TFunction<ETerrainRequestOutcome(APWGTerrainChunk&)> ApplyResult, FPWGTerrainGenerationScheduler::FCompletion Completion, const FTerrainProfilingContext& ProfilingContext)
{
	check(IsInGameThread());

	APWGTerrainChunk* Chunk = WeakChunk.Get();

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

	// Keep the scheduler's collision slot until Chaos completes or this generation is cancelled.
	if (Type == ETerrainGenerationTaskType::Collision)
	{
		Completion = [WeakChunk, RequestID, Done = MoveTemp(Completion)]() mutable
		{
			auto* Target = WeakChunk.Get();
			if (Target && Target->GenerationID == RequestID && Target->CookPayload && !Target->bCookReady)
				Target->CookCompletion = MoveTemp(Done);
			else if (Done) Done();
		};
	}

	Scheduler->EnqueueCompletedResult(
		Type,
		Chunk->GetChunkCoordinate(),
		[WeakChunk, RequestID]()
		{
			const APWGTerrainChunk* TargetChunk = WeakChunk.Get();

			return IsValid(TargetChunk) && TargetChunk->GenerationID == RequestID;
		},
		[WeakChunk, RequestID, ApplyResult = MoveTemp(ApplyResult)]() -> ETerrainRequestOutcome
		{
			APWGTerrainChunk* TargetChunk = WeakChunk.Get();

			if (!IsValid(TargetChunk) || TargetChunk->GenerationID != RequestID)
			{
				return ETerrainRequestOutcome::InvalidatedAfterDispatch;
			}

			return ApplyResult ? ApplyResult(*TargetChunk) : ETerrainRequestOutcome::Abandoned;
		},
		MoveTemp(Completion), ProfilingContext);
}

FTerrainMeshMemoryData APWGTerrainChunk::GetProceduralMeshMemory(UProceduralMeshComponent* MeshComponent)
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

void APWGTerrainChunk::CollectTextureMemory(FTerrainChunkMemoryData& OutMemoryData) const
{
	check(IsInGameThread());

	TArray<const UTexture2D*, TInlineAllocator<5>> Textures;

	Textures.AddUnique(SurfaceDataTexture.Get());
	Textures.AddUnique(RetainedTextureResource.Get());
	Textures.AddUnique(CachedColoredTexture.Get());
	Textures.AddUnique(CachedGrayscaleTexture.Get());

	auto CollectMaterialTexture = [&Textures](UMaterialInstanceDynamic* MaterialInstance)
	{
		if (IsValid(MaterialInstance))
		{
			Textures.AddUnique(Cast<UTexture2D>(MaterialInstance->K2_GetTextureParameterValue(TEXT("Texture"))));
		}
	};

	CollectMaterialTexture(TerrainMaterialInstance.Get());
	CollectMaterialTexture(NoiseMapMaterialInstance.Get());

	if (IsValid(TerrainMesh))
	{
		CollectMaterialTexture(Cast<UMaterialInstanceDynamic>(TerrainMesh->GetMaterial(0)));
	}

	for (const UTexture2D* Texture : Textures)
	{
		if (!IsValid(Texture) || !Texture->HasAnyFlags(RF_Transient))
		{
			continue;
		}

		const int32 Width = Texture->GetSizeX();
		const int32 Height = Texture->GetSizeY();

		if (Width <= 0 || Height <= 0)
		{
			continue;
		}

		++OutMemoryData.TextureCount;
		OutMemoryData.EstimatedTextureBytes += static_cast<uint64>(Width) * static_cast<uint64>(Height) * (Texture == SurfaceDataTexture.Get() ? 16ull : 4ull);
	}
}

void APWGTerrainChunk::BuildMemorySnapshot(FTerrainChunkMemoryData& OutMemoryData) const
{
	check(IsInGameThread());

	OutMemoryData = FTerrainChunkMemoryData();

	OutMemoryData.NoiseValuesBytes = NoiseMap.GetValuesAllocatedBytes();

	OutMemoryData.NoiseColorsBytes = NoiseMap.GetColorsAllocatedBytes();

	OutMemoryData.CachedMeshDataBytes = TerrainMeshData.GetAllocatedBytes() + SurfaceGrid.GetAllocatedBytes();

	OutMemoryData.VisualMesh = GetProceduralMeshMemory(TerrainMesh);

	OutMemoryData.CollisionMesh = GetProceduralMeshMemory(CollisionMesh);
	for (auto* Tiles : { &ExtraCollisionTiles, &StagedTiles })
		for (const auto& Tile : *Tiles)
			if (Tile) OutMemoryData.CollisionMesh.Accumulate(GetProceduralMeshMemory(Tile));

	CollectTextureMemory(OutMemoryData);
}

bool APWGTerrainChunk::TryGetTerrainNormalAtLocation(const FVector2D& WorldLocation, FVector& OutNormal) const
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

	return FPWGTerrainHeightEvaluator::TrySampleNormal(
		NoiseMap,
		SampleCoordinate.X,
		SampleCoordinate.Y,
		GenerationParameters.GetScaledCellSize(),
		GenerationParameters.GetScaledHeightMultiplier(),
		GenerationParameters.HeightCurve,
		OutNormal);
}

bool APWGTerrainChunk::TryGetTerrainSlopeAtLocation(const FVector2D& WorldLocation, float& OutSlopeDegrees) const
{
	OutSlopeDegrees = 0.f;

	FVector Normal;

	if (!TryGetTerrainNormalAtLocation(WorldLocation, Normal))
	{
		return false;
	}

	OutSlopeDegrees = FPWGTerrainHeightEvaluator::CalculateSlopeDegrees(Normal);

	return true;
}

bool APWGTerrainChunk::TryGetTerrainSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData) const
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

	if (!FPWGTerrainHeightEvaluator::TrySampleHeight(
		NoiseMap,
		SampleCoordinate.X,
		SampleCoordinate.Y,
		HeightMultiplier,
		HeightCurve,
		LocalHeight))
	{
		return false;
	}

	if (!FPWGTerrainHeightEvaluator::TrySampleNormal(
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

	OutSurfaceData.SlopeDegrees = FPWGTerrainHeightEvaluator::CalculateSlopeDegrees(Normal);
	OutSurfaceData.SlopePercentage = FPWGTerrainHeightEvaluator::CalculateSlopePercentage(Normal);

	if (IsValid(GenerationParameters.TerrainPalette))
	{
		OutSurfaceData.bHasTerrainType = FPWGTerrainTypeEvaluator::TryEvaluateTerrainType(
			NoiseValue,
			GenerationParameters.TerrainPalette->TerrainTypes,
			OutSurfaceData.TerrainType);
	}

	return true;
}

bool APWGTerrainChunk::TryGetTerrainTypeAtLocation(const FVector2D& WorldLocation, FTerrainType& OutTerrainType) const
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

	return FPWGTerrainTypeEvaluator::TryEvaluateTerrainType(
		NoiseValue,
		GenerationParameters.TerrainPalette->TerrainTypes,
		OutTerrainType);
}

void APWGTerrainChunk::SetDebugTint(const FLinearColor& Color, float Strength)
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

void APWGTerrainChunk::ClearDebugTint()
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

FTerrainProfilerPtr APWGTerrainChunk::GetTerrainProfiler() const
{
	check(IsInGameThread());

	const auto Scheduler = GenerationScheduler.Pin();

	return Scheduler.IsValid()
		? Scheduler->GetProfiler()
		: FTerrainProfilerPtr();
}

void APWGTerrainChunk::ApplyEditorTransactionPolicy()
{
#if WITH_EDITOR
	const UWorld* World = GetWorld();

	if (!World || (World->WorldType != EWorldType::Editor && World->WorldType != EWorldType::PIE))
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
