// Developed by Neko Creative Technologies

#include "Debug/PWGTerrainDebugComponent.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "DrawDebugHelpers.h"
#include "SceneManagement.h"
#include "Engine/Engine.h"
#include "Terrain/Actors/PWGTerrainChunk.h"
#include "Components/TextRenderComponent.h"
#include "GameFramework/Actor.h"
#include "Terrain/Surface/PWGTerrainSurfaceData.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "CollisionQueryParams.h"

UPWGTerrainDebugComponent::UPWGTerrainDebugComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickInterval = 0.1f;
}

void UPWGTerrainDebugComponent::BeginPlay()
{
	Super::BeginPlay();

	TerrainManager = Cast<APWGTerrainManager>(GetOwner());

	if (!TerrainManager.IsValid())
	{
		SetComponentTickEnabled(false);
		return;
	}

	AddTickPrerequisiteActor(TerrainManager.Get());

	ApplyDebugSettings();
}

void UPWGTerrainDebugComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SyncModifierView(false);
	SetComponentTickEnabled(false);

	ClearScreenMessages();
	ClearInspectorScreenMessage();
	ClearSurfaceTint();
	ClearChunkLabels();

	if (TerrainManager.IsValid())
	{
		RemoveTickPrerequisiteActor(TerrainManager.Get());
	}

	TerrainManager.Reset();

	DebugSnapshot = FTerrainDebugSnapshot();

	Super::EndPlay(EndPlayReason);
}

void UPWGTerrainDebugComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (ModifierView && TerrainManager.IsValid()) RefreshModifierView();
	if (ModifierView && !DebugSettings.bEnabled) return;
	if (!DebugSettings.bEnabled || !TerrainManager.IsValid())
	{
		ClearChunkLabels();
		ClearSurfaceTint();
		ClearScreenMessages();
		ClearInspectorScreenMessage();

		return;
	}

	RefreshDebugSnapshot();

	UpdateChunkLabels();

	UpdateSurfaceTint();

	DrawDebugInformation();
}

void UPWGTerrainDebugComponent::SetDebugEnabled(bool bEnabled)
{
	DebugSettings.bEnabled = bEnabled;

	ApplyDebugSettings();
}

bool UPWGTerrainDebugComponent::IsDebugEnabled() const
{
	return DebugSettings.bEnabled;
}

void UPWGTerrainDebugComponent::SetDebugSettings(const FTerrainDebugSettings& InSettings)
{
	DebugSettings = InSettings;

	ApplyDebugSettings();
}

FTerrainDebugSettings UPWGTerrainDebugComponent::GetDebugSettings() const
{
	return DebugSettings;
}

const FTerrainDebugSnapshot& UPWGTerrainDebugComponent::GetDebugSnapshot() const
{
	return DebugSnapshot;
}

void UPWGTerrainDebugComponent::ApplyDebugSettings()
{
	DebugSettings.RefreshInterval = FMath::IsFinite(DebugSettings.RefreshInterval)
		? FMath::Max(0.01f, DebugSettings.RefreshInterval)
		: 0.1f;

	DebugSettings.DebugDrawDistance = FMath::IsFinite(DebugSettings.DebugDrawDistance)
		? FMath::Max(0.f, DebugSettings.DebugDrawDistance)
		: 150000.f;

	DebugSettings.LineThickness = FMath::IsFinite(DebugSettings.LineThickness)
		? FMath::Max(0.f, DebugSettings.LineThickness)
		: 5.f;

	DebugSettings.TextScale = FMath::IsFinite(DebugSettings.TextScale)
		? FMath::Max(0.1f, DebugSettings.TextScale)
		: 1.5f;

	DebugSettings.ScreenTextScale = FMath::IsFinite(DebugSettings.ScreenTextScale)
		? FMath::Max(0.1f, DebugSettings.ScreenTextScale)
		: 1.5f;

	DebugSettings.VerticalOffset = FMath::IsFinite(DebugSettings.VerticalOffset)
		? DebugSettings.VerticalOffset
		: 100.f;

	DebugSettings.SurfaceTintStrength = FMath::IsFinite(DebugSettings.SurfaceTintStrength)
		? FMath::Clamp(DebugSettings.SurfaceTintStrength, 0.f, 1.f)
		: 0.65f;

	DebugSettings.CircleSegments = FMath::Clamp(DebugSettings.CircleSegments, 12, 256);

	DebugSettings.InspectionMarkerSize = FMath::IsFinite(DebugSettings.InspectionMarkerSize)
		? FMath::Max(1.f, DebugSettings.InspectionMarkerSize)
		: 200.f;

	DebugSettings.InspectionNormalLength = FMath::IsFinite(DebugSettings.InspectionNormalLength)
		? FMath::Max(1.f, DebugSettings.InspectionNormalLength)
		: 500.f;

	DebugSettings.InspectionTraceDistance = FMath::IsFinite(DebugSettings.InspectionTraceDistance)
		? FMath::Max(1.f, DebugSettings.InspectionTraceDistance)
		: 10000000.f;

	DebugSettings.InspectionPlaneHeight = FMath::IsFinite(DebugSettings.InspectionPlaneHeight)
		? DebugSettings.InspectionPlaneHeight
		: 0.f;

	SetComponentTickInterval(DebugSettings.RefreshInterval);

	const bool bShouldTick = DebugSettings.bEnabled && TerrainManager.IsValid();

	const bool bDrawLabels = DebugSettings.bDrawChunkCoordinates
		|| DebugSettings.bDrawChunkLOD
		|| DebugSettings.bDrawGenerationState
		|| DebugSettings.bDrawCollisionState;

	SyncModifierView(DebugSettings.bShowModifiers && TerrainManager.IsValid());
	SetComponentTickEnabled(bShouldTick || ModifierView.IsValid());

	if (!bShouldTick || !DebugSettings.bShowCurrentChunk)
	{
		ClearScreenMessages();
	}

	if (!bShouldTick || !DebugSettings.bShowSurfaceInspector)
	{
		ClearInspectorScreenMessage();
	}

	if (!bShouldTick || !DebugSettings.bDrawSurfaceTint)
	{
		ClearSurfaceTint();
	}

	if (!bShouldTick || !bDrawLabels)
	{
		ClearChunkLabels();
	}

	if (!bShouldTick)
	{
		DebugSnapshot = FTerrainDebugSnapshot();
	}
}

void UPWGTerrainDebugComponent::RefreshDebugSnapshot()
{
	if (const APWGTerrainManager* Manager = TerrainManager.Get())
	{
		Manager->BuildDebugSnapshot(DebugSnapshot);
	}
}

void UPWGTerrainDebugComponent::DrawDebugInformation() const
{
	if (!DebugSettings.bEnabled || !GetWorld())
	{
		return;
	}

#if ENABLE_DRAW_DEBUG

	DrawChunks();

	DrawStreamingDistances();

	DrawStreamingSources();

#endif

	DrawCurrentChunkInformation();

	DrawSurfaceInspector();
}

bool UPWGTerrainDebugComponent::ShouldDrawChunk(const FTerrainDebugChunkData& ChunkData) const
{
	if (!ChunkData.Bounds.bIsValid)
	{
		return false;
	}

	const FVector2D ViewerPosition(DebugSnapshot.ViewerLocation.X, DebugSnapshot.ViewerLocation.Y);

	const double DistanceSquared = ChunkData.Bounds.ComputeSquaredDistanceToPoint(ViewerPosition);

	const double MaxDistanceSquared = FMath::Square(static_cast<double>(DebugSettings.DebugDrawDistance));

	return DistanceSquared <= MaxDistanceSquared;
}

FColor UPWGTerrainDebugComponent::GetChunkDebugColor(const FTerrainDebugChunkData& ChunkData) const
{
	switch (DebugSettings.ColorMode)
	{
	case ETerrainDebugColorMode::Visibility:
		return GetChunkVisibilityColor(ChunkData);

	case ETerrainDebugColorMode::LOD:
		return GetChunkLODColor(ChunkData);

	case ETerrainDebugColorMode::GenerationState:
		return GetChunkGenerationColor(ChunkData);

	case ETerrainDebugColorMode::CollisionState:
		return GetChunkCollisionColor(ChunkData);

	default:
		return GetChunkVisibilityColor(ChunkData);
	}
}

float UPWGTerrainDebugComponent::GetDebugDrawLifetime() const
{
	return DebugSettings.RefreshInterval + 0.05f;
}

void UPWGTerrainDebugComponent::DrawChunkBounds(const FTerrainDebugChunkData& ChunkData, const FColor& Color, const TSet<FIntPoint>& DrawnCoordinates) const
{
#if ENABLE_DRAW_DEBUG

	const UWorld* World = GetWorld();

	if (!World || !ChunkData.Bounds.bIsValid)
	{
		return;
	}

	const FBox2D& Bounds = ChunkData.Bounds;
	const FIntPoint& Coord = ChunkData.ChunkCoordinate;

	const double Z = ChunkData.WorldLocation.Z + DebugSettings.VerticalOffset;

	const FVector TopLeft(Bounds.Min.X, Bounds.Max.Y, Z);
	const FVector TopRight(Bounds.Max.X, Bounds.Max.Y, Z);
	const FVector BottomLeft(Bounds.Min.X, Bounds.Min.Y, Z);
	const FVector BottomRight(Bounds.Max.X, Bounds.Min.Y, Z);

	const float Lifetime = GetDebugDrawLifetime();
	const float Thickness = DebugSettings.LineThickness;

	const uint8 DepthPriority = DebugSettings.bDrawInForeground ? SDPG_Foreground : SDPG_World;

	// Positive Y boundary.
	DrawDebugLine(World, TopLeft, TopRight, Color, false, Lifetime, DepthPriority, Thickness);

	// Positive X boundary.
	DrawDebugLine(World, TopRight, BottomRight, Color, false, Lifetime, DepthPriority, Thickness);

	// Negative Y boundary.
	if (!DrawnCoordinates.Contains(Coord + FIntPoint(0, -1)))
	{
		DrawDebugLine(World, BottomRight, BottomLeft, Color, false, Lifetime, DepthPriority, Thickness);
	}

	// Negative X boundary.
	if (!DrawnCoordinates.Contains(Coord + FIntPoint(-1, 0)))
	{
		DrawDebugLine(World, BottomLeft, TopLeft, Color, false, Lifetime, DepthPriority, Thickness);
	}

#endif
}

void UPWGTerrainDebugComponent::DrawChunks() const
{
	if (!DebugSettings.bDrawChunkBounds)
	{
		return;
	}

	TSet<FIntPoint> DrawnCoordinates;

	DrawnCoordinates.Reserve(DebugSnapshot.Chunks.Num());

	for (const FTerrainDebugChunkData& ChunkData : DebugSnapshot.Chunks)
	{
		if (ShouldDrawChunk(ChunkData))
		{
			DrawnCoordinates.Add(ChunkData.ChunkCoordinate);
		}
	}

	for (const FTerrainDebugChunkData& ChunkData : DebugSnapshot.Chunks)
	{
		if (!DrawnCoordinates.Contains(ChunkData.ChunkCoordinate))
		{
			continue;
		}

		DrawChunkBounds(ChunkData, GetChunkDebugColor(ChunkData), DrawnCoordinates);
	}
}

ETerrainDebugGenerationState UPWGTerrainDebugComponent::GetChunkGenerationState(const FTerrainDebugChunkData& ChunkData) const
{
	if (!ChunkData.bNoiseReady)
	{
		return ChunkData.bNoiseRequested
			? ETerrainDebugGenerationState::NoisePending
			: ETerrainDebugGenerationState::Idle;
	}

	if (ChunkData.RequestedLOD != INDEX_NONE)
	{
		return ChunkData.bVisualReady
			? ETerrainDebugGenerationState::LODTransition
			: ETerrainDebugGenerationState::MeshPending;
	}

	if (ChunkData.bVisualReady)
	{
		return ETerrainDebugGenerationState::VisualReady;
	}

	return ETerrainDebugGenerationState::NoiseReady;
}

FString UPWGTerrainDebugComponent::GetChunkGenerationStateText(const FTerrainDebugChunkData& ChunkData) const
{
	switch (GetChunkGenerationState(ChunkData))
	{
	case ETerrainDebugGenerationState::Idle:
		return TEXT("Idle");

	case ETerrainDebugGenerationState::NoisePending:
		return TEXT("Noise Pending");

	case ETerrainDebugGenerationState::NoiseReady:
		return TEXT("Noise Ready");

	case ETerrainDebugGenerationState::MeshPending:
		return TEXT("Mesh Pending");

	case ETerrainDebugGenerationState::LODTransition:
		return TEXT("LOD Transition");

	case ETerrainDebugGenerationState::VisualReady:
		return TEXT("Visual Ready");

	default:
		return TEXT("Unknown");
	}
}

FColor UPWGTerrainDebugComponent::GetChunkVisibilityColor(const FTerrainDebugChunkData& ChunkData) const
{
	if (ChunkData.bRequiredByStreamingSource)
	{
		return DebugSettings.StreamingSourceChunkColor;
	}

	if (ChunkData.bVisible)
	{
		return DebugSettings.VisibleChunkColor;
	}

	return DebugSettings.HiddenChunkColor;
}

FColor UPWGTerrainDebugComponent::GetChunkLODColor(const FTerrainDebugChunkData& ChunkData) const
{
	const int32 LOD = ChunkData.CurrentLOD;

	if (!DebugSettings.LODColors.IsValidIndex(LOD))
	{
		return DebugSettings.InvalidLODColor;
	}

	return DebugSettings.LODColors[LOD];
}

FColor UPWGTerrainDebugComponent::GetChunkGenerationColor(const FTerrainDebugChunkData& ChunkData) const
{
	switch (GetChunkGenerationState(ChunkData))
	{
	case ETerrainDebugGenerationState::Idle:
		return DebugSettings.IdleColor;

	case ETerrainDebugGenerationState::NoisePending:
		return DebugSettings.NoisePendingColor;

	case ETerrainDebugGenerationState::NoiseReady:
		return DebugSettings.NoiseReadyColor;

	case ETerrainDebugGenerationState::MeshPending:
		return DebugSettings.MeshPendingColor;

	case ETerrainDebugGenerationState::LODTransition:
		return DebugSettings.LODTransitionColor;

	case ETerrainDebugGenerationState::VisualReady:
		return DebugSettings.VisualReadyColor;

	default:
		return DebugSettings.IdleColor;
	}
}

FString UPWGTerrainDebugComponent::FormatLOD(int32 LOD) const
{
	return LOD == INDEX_NONE ? TEXT("-") : FString::FromInt(LOD);
}

FString UPWGTerrainDebugComponent::BuildChunkDebugLabel(const FTerrainDebugChunkData& ChunkData) const
{
	TArray<FString, TInlineAllocator<4>> Lines;

	if (DebugSettings.bDrawChunkCoordinates)
	{
		Lines.Add(FString::Printf(TEXT("[%d, %d]"), ChunkData.ChunkCoordinate.X, ChunkData.ChunkCoordinate.Y));
	}

	if (DebugSettings.bDrawChunkLOD)
	{
		Lines.Add(FString::Printf(TEXT("LOD: %s | %s | %s"),
			*FormatLOD(ChunkData.CurrentLOD),
			*FormatLOD(ChunkData.DesiredLOD),
			*FormatLOD(ChunkData.RequestedLOD)));
	}

	if (DebugSettings.bDrawGenerationState)
	{
		Lines.Add(GetChunkGenerationStateText(ChunkData));
	}

	if (DebugSettings.bDrawCollisionState)
	{
		Lines.Add(FString::Printf(TEXT("Collision: %s"), *GetChunkCollisionStateText(ChunkData)));
	}

	return FString::Join(Lines, TEXT("\n"));
}

const FTerrainDebugChunkData* UPWGTerrainDebugComponent::FindViewerChunk() const
{
	const APWGTerrainManager* Manager = TerrainManager.Get();

	if (!IsValid(Manager))
	{
		return nullptr;
	}

	const FIntPoint ViewerChunkCoordinate = Manager->GetChunkCoordinate(DebugSnapshot.ViewerLocation);

	return DebugSnapshot.Chunks.FindByPredicate(
		[ViewerChunkCoordinate](const FTerrainDebugChunkData& ChunkData)
		{
			return ChunkData.ChunkCoordinate == ViewerChunkCoordinate;
		});
}

uint64 UPWGTerrainDebugComponent::GetScreenMessageKey(uint32 MessageIndex) const
{
	return (static_cast<uint64>(GetUniqueID()) << 32) | MessageIndex;
}

void UPWGTerrainDebugComponent::DrawCurrentChunkInformation() const
{
#if !UE_BUILD_SHIPPING

	if (!GEngine || !DebugSettings.bShowCurrentChunk)
	{
		return;
	}

	FString Message = TEXT("PROCEDURAL WORLD GENERATION\n");

	const FTerrainDebugChunkData* ChunkData = FindViewerChunk();

	if (ChunkData)
	{
		Message += FString::Printf(
			TEXT("Current Chunk: [%d, %d]\n"),
			ChunkData->ChunkCoordinate.X,
			ChunkData->ChunkCoordinate.Y);

		Message += FString::Printf(
			TEXT("LOD: %s | Desired: %s | Requested: %s\n"),
			*FormatLOD(ChunkData->CurrentLOD),
			*FormatLOD(ChunkData->DesiredLOD),
			*FormatLOD(ChunkData->RequestedLOD));

		Message += FString::Printf(
			TEXT("Generation: %s\n"),
			*GetChunkGenerationStateText(*ChunkData));

		Message += FString::Printf(
			TEXT("Noise: %s | Visual: %s\n"),
			ChunkData->bNoiseReady ? TEXT("Ready") : TEXT("Not Ready"),
			ChunkData->bVisualReady ? TEXT("Ready") : TEXT("Not Ready"));

		Message += FString::Printf(
			TEXT("Collision: %s\n"),
			*GetChunkCollisionStateText(*ChunkData));

		Message += FString::Printf(
			TEXT("Visible: %s | Streaming Source: %s"),
			ChunkData->bVisible ? TEXT("Yes") : TEXT("No"),
			ChunkData->bRequiredByStreamingSource ? TEXT("Yes") : TEXT("No"));
	}
	else
	{
		Message += TEXT("Current Chunk: Not Loaded");
	}

	GEngine->AddOnScreenDebugMessage(
		GetScreenMessageKey(0),
		FMath::Max(10.f, DebugSettings.RefreshInterval * 2.f),
		DebugSettings.TextColor,
		Message,
		false,
		FVector2D(DebugSettings.ScreenTextScale, DebugSettings.ScreenTextScale));

#endif
}

void UPWGTerrainDebugComponent::ClearScreenMessages() const
{
#if !UE_BUILD_SHIPPING

	if (GEngine)
	{
		GEngine->RemoveOnScreenDebugMessage(GetScreenMessageKey(0));
	}

#endif
}

void UPWGTerrainDebugComponent::UpdateSurfaceTint()
{
	if (!DebugSettings.bDrawSurfaceTint || !TerrainManager.IsValid())
	{
		ClearSurfaceTint();
		return;
	}

	TSet<TWeakObjectPtr<APWGTerrainChunk>> UpdatedChunks;

	for (const FTerrainDebugChunkData& ChunkData : DebugSnapshot.Chunks)
	{
		if (!ChunkData.bVisible || !ChunkData.bVisualReady || !ShouldDrawChunk(ChunkData))
		{
			continue;
		}

		APWGTerrainChunk* Chunk = TerrainManager->GetChunkAtCoordinate(ChunkData.ChunkCoordinate);

		if (!IsValid(Chunk))
		{
			continue;
		}

		const FLinearColor Color(GetChunkDebugColor(ChunkData));

		Chunk->SetDebugTint(Color, DebugSettings.SurfaceTintStrength);

		UpdatedChunks.Add(TWeakObjectPtr<APWGTerrainChunk>(Chunk));
	}

	for (const TWeakObjectPtr<APWGTerrainChunk>& WeakChunk : TintedChunks)
	{
		if (!UpdatedChunks.Contains(WeakChunk))
		{
			if (APWGTerrainChunk* Chunk = WeakChunk.Get())
			{
				Chunk->ClearDebugTint();
			}
		}
	}

	TintedChunks = MoveTemp(UpdatedChunks);
}

void UPWGTerrainDebugComponent::ClearSurfaceTint()
{
	for (const TWeakObjectPtr<APWGTerrainChunk>& WeakChunk : TintedChunks)
	{
		if (APWGTerrainChunk* Chunk = WeakChunk.Get())
		{
			Chunk->ClearDebugTint();
		}
	}

	TintedChunks.Reset();
}
void UPWGTerrainDebugComponent::UpdateChunkLabel(const FTerrainDebugChunkData& ChunkData)
{
	const FString Label = BuildChunkDebugLabel(ChunkData);

	if (Label.IsEmpty() || !GetOwner())
	{
		return;
	}

	TObjectPtr<UTextRenderComponent>& TextComponent = ChunkLabels.FindOrAdd(ChunkData.ChunkCoordinate);

	if (!IsValid(TextComponent))
	{
		TextComponent = NewObject<UTextRenderComponent>(GetOwner(), NAME_None, RF_Transient);

		TextComponent->SetMobility(EComponentMobility::Movable);
		TextComponent->SetupAttachment(GetOwner()->GetRootComponent());

		TextComponent->SetHorizontalAlignment(EHTA_Center);
		TextComponent->SetVerticalAlignment(EVRTA_TextCenter);

		TextComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		TextComponent->SetCastShadow(false);
		TextComponent->SetCanEverAffectNavigation(false);

		TextComponent->RegisterComponent();
	}

	TextComponent->SetText(FText::FromString(Label));

	TextComponent->SetTextRenderColor(DebugSettings.TextColor);

	TextComponent->SetWorldSize(DebugSettings.TextScale * 100.f);

	TextComponent->SetWorldLocation(
		ChunkData.WorldLocation + FVector(0.0, 0.0, DebugSettings.VerticalOffset));

	TextComponent->SetWorldRotation(FRotator(90.0, 180.0, 0.0));

	TextComponent->SetVisibility(true);
}

void UPWGTerrainDebugComponent::UpdateChunkLabels()
{
	const bool bDrawLabels = DebugSettings.bDrawChunkCoordinates
		|| DebugSettings.bDrawChunkLOD
		|| DebugSettings.bDrawGenerationState
		|| DebugSettings.bDrawCollisionState;

	if (!bDrawLabels)
	{
		ClearChunkLabels();
		return;
	}

	TSet<FIntPoint> UpdatedCoordinates;

	UpdatedCoordinates.Reserve(DebugSnapshot.Chunks.Num());

	for (const FTerrainDebugChunkData& ChunkData : DebugSnapshot.Chunks)
	{
		if (!ShouldDrawChunk(ChunkData))
		{
			continue;
		}

		UpdateChunkLabel(ChunkData);

		UpdatedCoordinates.Add(ChunkData.ChunkCoordinate);
	}

	for (auto It = ChunkLabels.CreateIterator(); It; ++It)
	{
		if (UpdatedCoordinates.Contains(It.Key()))
		{
			continue;
		}

		if (IsValid(It.Value()))
		{
			It.Value()->DestroyComponent();
		}

		It.RemoveCurrent();
	}
}

void UPWGTerrainDebugComponent::ClearChunkLabels()
{
	for (auto& Pair : ChunkLabels)
	{
		if (IsValid(Pair.Value))
		{
			Pair.Value->DestroyComponent();
		}
	}

	ChunkLabels.Empty();
}

void UPWGTerrainDebugComponent::DrawRadius(const FVector& Center, double Radius, const FColor& Color) const
{
#if ENABLE_DRAW_DEBUG

	const UWorld* World = GetWorld();

	if (!World || Center.ContainsNaN() || !FMath::IsFinite(Radius) || Radius <= 0.0)
	{
		return;
	}

	const FVector DrawCenter = Center + FVector(0.0, 0.0, DebugSettings.VerticalOffset);

	const uint8 DepthPriority = DebugSettings.bDrawInForeground ? SDPG_Foreground : SDPG_World;

	const int32 Segments = FMath::Clamp(DebugSettings.CircleSegments, 12, 256);

	DrawDebugCircle(
		World,
		DrawCenter,
		Radius,
		Segments,
		Color,
		false,
		GetDebugDrawLifetime(),
		DepthPriority,
		DebugSettings.LineThickness,
		FVector::ForwardVector,
		FVector::RightVector,
		false);

#endif
}

void UPWGTerrainDebugComponent::DrawStreamingDistances() const
{
	const FVector& Center = DebugSnapshot.ViewerLocation;

	if (DebugSettings.bDrawViewDistance)
	{
		DrawRadius(Center, DebugSnapshot.MaxViewDistance, DebugSettings.ViewDistanceColor);
	}

	if (DebugSettings.bDrawRetentionDistance)
	{
		DrawRadius(Center, DebugSnapshot.RetentionDistance, DebugSettings.RetentionDistanceColor);
	}

	if (DebugSettings.bDrawCollisionDistance)
	{
		DrawRadius(Center, DebugSnapshot.CollisionDistance, DebugSettings.CollisionDistanceColor);
	}
}

FColor UPWGTerrainDebugComponent::GetStreamingPriorityColor(ETerrainStreamingPriority Priority) const
{
	switch (Priority)
	{
	case ETerrainStreamingPriority::Low:
		return DebugSettings.LowPriorityColor;

	case ETerrainStreamingPriority::Normal:
		return DebugSettings.NormalPriorityColor;

	case ETerrainStreamingPriority::High:
		return DebugSettings.HighPriorityColor;

	case ETerrainStreamingPriority::Critical:
		return DebugSettings.CriticalPriorityColor;

	default:
		return DebugSettings.NormalPriorityColor;
	}
}

void UPWGTerrainDebugComponent::DrawStreamingSources() const
{
#if ENABLE_DRAW_DEBUG

	if (!DebugSettings.bDrawStreamingSources)
	{
		return;
	}

	const UWorld* World = GetWorld();

	if (!World)
	{
		return;
	}

	const uint8 DepthPriority = DebugSettings.bDrawInForeground ? SDPG_Foreground : SDPG_World;

	for (const FTerrainDebugStreamingSourceData& SourceData : DebugSnapshot.StreamingSources)
	{
		const FTerrainStreamingSource& Source = SourceData.Source;

		if (Source.WorldLocation.ContainsNaN())
		{
			continue;
		}

		const FColor Color = GetStreamingPriorityColor(Source.Priority);

		const FVector Center = Source.WorldLocation + FVector(0.0, 0.0, DebugSettings.VerticalOffset);

		const float MarkerSize = FMath::Max(100.f, DebugSettings.LineThickness * 4.f);

		DrawDebugPoint(World, Center, MarkerSize, Color, false, GetDebugDrawLifetime(), DepthPriority);

		if (Source.Radius > 0.f)
		{
			DrawRadius(Source.WorldLocation, Source.Radius, Color);
		}
	}

#endif
}

ETerrainDebugCollisionState UPWGTerrainDebugComponent::GetChunkCollisionState(const FTerrainDebugChunkData& ChunkData) const
{
	if (!ChunkData.bCollisionRequired)
	{
		return ETerrainDebugCollisionState::NotRequired;
	}

	if (ChunkData.bCollisionReady)
	{
		return ETerrainDebugCollisionState::Ready;
	}

	if (ChunkData.bCollisionRequested)
	{
		return ETerrainDebugCollisionState::Pending;
	}

	return ETerrainDebugCollisionState::Missing;
}

FColor UPWGTerrainDebugComponent::GetChunkCollisionColor(const FTerrainDebugChunkData& ChunkData) const
{
	switch (GetChunkCollisionState(ChunkData))
	{
	case ETerrainDebugCollisionState::Ready:
		return DebugSettings.CollisionReadyColor;

	case ETerrainDebugCollisionState::Pending:
		return DebugSettings.CollisionPendingColor;

	case ETerrainDebugCollisionState::Missing:
		return DebugSettings.CollisionMissingColor;

	case ETerrainDebugCollisionState::NotRequired:
	default:
		return DebugSettings.CollisionNotRequiredColor;
	}
}

FString UPWGTerrainDebugComponent::GetChunkCollisionStateText(const FTerrainDebugChunkData& ChunkData) const
{
	switch (GetChunkCollisionState(ChunkData))
	{
	case ETerrainDebugCollisionState::Ready:
		return TEXT("Ready");

	case ETerrainDebugCollisionState::Pending:
		return TEXT("Pending");

	case ETerrainDebugCollisionState::Missing:
		return TEXT("Missing");

	case ETerrainDebugCollisionState::NotRequired:
		return TEXT("Not Required");

	default:
		return TEXT("Unknown");
	}
}

bool UPWGTerrainDebugComponent::TryGetMouseInspectionLocation(FVector2D& OutLocation, FString& OutSelectionMethod) const
{
	OutLocation = FVector2D::ZeroVector;
	OutSelectionMethod.Reset();

	UWorld* World = GetWorld();

	if (!World || !TerrainManager.IsValid())
	{
		return false;
	}

	const APlayerController* PlayerController = World->GetFirstPlayerController();

	if (!IsValid(PlayerController))
	{
		return false;
	}

	FVector RayOrigin;
	FVector RayDirection;

	if (!PlayerController->DeprojectMousePositionToWorld(RayOrigin, RayDirection))
	{
		return false;
	}

	if (RayOrigin.ContainsNaN() || RayDirection.ContainsNaN())
	{
		return false;
	}

	const double TraceDistance = FMath::Max(1.0, static_cast<double>(DebugSettings.InspectionTraceDistance));

	const FVector TraceEnd = RayOrigin + RayDirection * TraceDistance;

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(PWGSurfaceInspector), true);

	if (const APawn* Pawn = PlayerController->GetPawn())
	{
		QueryParams.AddIgnoredActor(Pawn);
	}

	FHitResult HitResult;

	if (World->LineTraceSingleByChannel(HitResult, RayOrigin, TraceEnd, ECC_Visibility, QueryParams))
	{
		const APWGTerrainChunk* Chunk = Cast<APWGTerrainChunk>(HitResult.GetActor());

		if (IsValid(Chunk) && Chunk->GetOwner() == TerrainManager.Get())
		{
			OutLocation = FVector2D(HitResult.ImpactPoint.X, HitResult.ImpactPoint.Y);
			OutSelectionMethod = TEXT("Mouse - Terrain Collision");

			return true;
		}
	}

	if (FMath::IsNearlyZero(RayDirection.Z))
	{
		return false;
	}

	const double Distance = (DebugSettings.InspectionPlaneHeight - RayOrigin.Z) / RayDirection.Z;

	if (!FMath::IsFinite(Distance) || Distance < 0.0 || Distance > TraceDistance)
	{
		return false;
	}

	const FVector PlaneIntersection = RayOrigin + RayDirection * Distance;

	if (PlaneIntersection.ContainsNaN())
	{
		return false;
	}

	OutLocation = FVector2D(PlaneIntersection.X, PlaneIntersection.Y);
	OutSelectionMethod = TEXT("Mouse - Reference Plane (Approximate)");

	return true;
}

bool UPWGTerrainDebugComponent::TryGetInspectionLocation(FVector2D& OutLocation, FString& OutSelectionMethod) const
{
	OutLocation = FVector2D::ZeroVector;
	OutSelectionMethod.Reset();

	switch (DebugSettings.InspectionMode)
	{
	case ETerrainDebugInspectionMode::Mouse:
		return TryGetMouseInspectionLocation(OutLocation, OutSelectionMethod);

	case ETerrainDebugInspectionMode::Viewer:
		OutLocation = FVector2D(DebugSnapshot.ViewerLocation.X, DebugSnapshot.ViewerLocation.Y);
		OutSelectionMethod = TEXT("Viewer");

		return !OutLocation.ContainsNaN();

	case ETerrainDebugInspectionMode::Fixed:
		OutLocation = DebugSettings.InspectionLocation;
		OutSelectionMethod = TEXT("Fixed");

		return !OutLocation.ContainsNaN();

	default:
		return false;
	}
}

bool UPWGTerrainDebugComponent::TryGetInspectionSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData, bool& bOutProcedural) const
{
	OutSurfaceData = FTerrainSurfaceData();
	bOutProcedural = false;

	const APWGTerrainManager* Manager = TerrainManager.Get();

	if (!IsValid(Manager))
	{
		return false;
	}

	if (Manager->TryGetTerrainSurfaceData(WorldLocation, OutSurfaceData))
	{
		return true;
	}

	if (!DebugSettings.bAllowProceduralInspection)
	{
		return false;
	}

	if (Manager->TryEvaluateProceduralSurfaceData(WorldLocation, OutSurfaceData))
	{
		bOutProcedural = true;

		return true;
	}

	return false;
}

void UPWGTerrainDebugComponent::DrawInspectionGeometry(const FTerrainSurfaceData& SurfaceData) const
{
#if ENABLE_DRAW_DEBUG

	const UWorld* World = GetWorld();

	if (!World)
	{
		return;
	}

	const FVector Location = SurfaceData.WorldLocation + FVector(0.0, 0.0, 20.0);

	const float Lifetime = GetDebugDrawLifetime();
	const float Thickness = DebugSettings.InspectionLineThickness;

	const float MarkerSize = FMath::Max(1.f, DebugSettings.InspectionMarkerSize);
	const float NormalLength = FMath::Max(1.f, DebugSettings.InspectionNormalLength);

	const uint8 DepthPriority = DebugSettings.bDrawInForeground ? SDPG_Foreground : SDPG_World;

	if (DebugSettings.bDrawInspectionMarker)
	{
		const FVector OffsetX(MarkerSize, 0.0, 0.0);
		const FVector OffsetY(0.0, MarkerSize, 0.0);

		DrawDebugLine(World, Location - OffsetX, Location + OffsetX, DebugSettings.InspectionMarkerColor, false, Lifetime, DepthPriority, Thickness);

		DrawDebugLine(World, Location - OffsetY, Location + OffsetY, DebugSettings.InspectionMarkerColor, false, Lifetime, DepthPriority, Thickness);
	}

	if (DebugSettings.bDrawSurfaceNormal)
	{
		const FVector NormalEnd = Location + SurfaceData.Normal * NormalLength;

		DrawDebugDirectionalArrow(World, Location, NormalEnd, NormalLength * 0.2f, DebugSettings.InspectionNormalColor, false, Lifetime, DepthPriority, Thickness);
	}

	if (DebugSettings.bDrawDownhillDirection)
	{
		const FVector GravityDirection(0.0, 0.0, -1.0);

		const FVector Downhill = FVector::VectorPlaneProject(GravityDirection, SurfaceData.Normal).GetSafeNormal();

		if (!Downhill.IsNearlyZero())
		{
			const FVector DownhillEnd = Location + Downhill * NormalLength;

			DrawDebugDirectionalArrow(World, Location, DownhillEnd, NormalLength * 0.2f, DebugSettings.InspectionDownhillColor, false, Lifetime, DepthPriority, Thickness);
		}
	}

#endif
}

void UPWGTerrainDebugComponent::ShowInspectionMessage(const FString& Message) const
{
#if !UE_BUILD_SHIPPING

	if (!GEngine)
	{
		return;
	}

	GEngine->AddOnScreenDebugMessage(
		GetScreenMessageKey(100),
		FMath::Max(10.f, DebugSettings.RefreshInterval * 2.f),
		DebugSettings.TextColor,
		Message,
		false,
		FVector2D(DebugSettings.ScreenTextScale, DebugSettings.ScreenTextScale));

#endif
}

void UPWGTerrainDebugComponent::DrawInspectionInformation(const FTerrainSurfaceData& SurfaceData, bool bProcedural, const FString& SelectionMethod) const
{
	FString Message = TEXT("TERRAIN SURFACE INSPECTOR\n");

	Message += FString::Printf(TEXT("Selection: %s\n"), *SelectionMethod);

	Message += FString::Printf(TEXT("Data: %s\n"), bProcedural ? TEXT("Procedural") : TEXT("Generated"));

	Message += FString::Printf(
		TEXT("Chunk: [%d, %d]\n"),
		SurfaceData.ChunkCoordinate.X,
		SurfaceData.ChunkCoordinate.Y);

	Message += FString::Printf(
		TEXT("Sample: %.2f, %.2f\n"),
		SurfaceData.SampleCoordinate.X,
		SurfaceData.SampleCoordinate.Y);

	Message += FString::Printf(
		TEXT("World: %.2f, %.2f, %.2f\n"),
		SurfaceData.WorldLocation.X,
		SurfaceData.WorldLocation.Y,
		SurfaceData.WorldLocation.Z);

	Message += FString::Printf(TEXT("Noise: %.4f\n"), SurfaceData.NoiseValue);

	Message += FString::Printf(TEXT("Elevation: %.2f cm\n"), SurfaceData.Height);

	Message += FString::Printf(
		TEXT("Normal: (%.3f, %.3f, %.3f)\n"),
		SurfaceData.Normal.X,
		SurfaceData.Normal.Y,
		SurfaceData.Normal.Z);

	Message += FString::Printf(
		TEXT("Slope: %.2f deg | Grade: %.2f%%\n"),
		SurfaceData.SlopeDegrees,
		SurfaceData.SlopePercentage);

	if (SurfaceData.bHasTerrainType)
	{
		Message += FString::Printf(TEXT("Terrain: %s"), *SurfaceData.TerrainType.Name);
	}
	else
	{
		Message += TEXT("Terrain: Unclassified");
	}

	ShowInspectionMessage(Message);
}

void UPWGTerrainDebugComponent::ClearInspectorScreenMessage() const
{
#if !UE_BUILD_SHIPPING

	if (GEngine)
	{
		GEngine->RemoveOnScreenDebugMessage(GetScreenMessageKey(100));
	}

#endif
}

void UPWGTerrainDebugComponent::DrawSurfaceInspector() const
{
	if (!DebugSettings.bShowSurfaceInspector)
	{
		return;
	}

	FVector2D InspectionLocation;
	FString SelectionMethod;

	if (!TryGetInspectionLocation(InspectionLocation, SelectionMethod))
	{
		ShowInspectionMessage(TEXT("TERRAIN SURFACE INSPECTOR\nNo valid inspection location"));

		return;
	}

	FTerrainSurfaceData SurfaceData;

	bool bProcedural = false;

	if (!TryGetInspectionSurfaceData(InspectionLocation, SurfaceData, bProcedural))
	{
		const FString Message = FString::Printf(
			TEXT("TERRAIN SURFACE INSPECTOR\nSelection: %s\nLocation: %.2f, %.2f\nTerrain data unavailable"),
			*SelectionMethod,
			InspectionLocation.X,
			InspectionLocation.Y);

		ShowInspectionMessage(Message);

		return;
	}

	DrawInspectionGeometry(SurfaceData);

	DrawInspectionInformation(SurfaceData, bProcedural, SelectionMethod);
}
