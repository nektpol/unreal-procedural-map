// Developed by Neko Creative Technologies

#include "Debug/TerrainDebugComponent.h"
#include "Generation/TerrainManager.h"
#include "DrawDebugHelpers.h"
#include "SceneManagement.h"
#include "Engine/Engine.h"
#include "Generation/TerrainChunk.h"
#include "Components/TextRenderComponent.h"
#include "GameFramework/Actor.h"

UTerrainDebugComponent::UTerrainDebugComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickInterval = 0.1f;
}

void UTerrainDebugComponent::BeginPlay()
{
	Super::BeginPlay();

	TerrainManager = Cast<ATerrainManager>(GetOwner());

	if (!TerrainManager.IsValid())
	{
		SetComponentTickEnabled(false);
		return;
	}

	AddTickPrerequisiteActor(TerrainManager.Get());

	ApplyDebugSettings();
}

void UTerrainDebugComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetComponentTickEnabled(false);

	ClearScreenMessages();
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

void UTerrainDebugComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!DebugSettings.bEnabled || !TerrainManager.IsValid())
	{
		ClearChunkLabels();
		ClearSurfaceTint();
		ClearScreenMessages();
		return;
	}

	RefreshDebugSnapshot();

	UpdateChunkLabels();
	UpdateSurfaceTint();

	DrawDebugInformation();
}

void UTerrainDebugComponent::SetDebugEnabled(bool bEnabled)
{
	DebugSettings.bEnabled = bEnabled;

	ApplyDebugSettings();
}

bool UTerrainDebugComponent::IsDebugEnabled() const
{
	return DebugSettings.bEnabled;
}

void UTerrainDebugComponent::SetDebugSettings(const FTerrainDebugSettings& InSettings)
{
	DebugSettings = InSettings;

	ApplyDebugSettings();
}

FTerrainDebugSettings UTerrainDebugComponent::GetDebugSettings() const
{
	return DebugSettings;
}

const FTerrainDebugSnapshot& UTerrainDebugComponent::GetDebugSnapshot() const
{
	return DebugSnapshot;
}

void UTerrainDebugComponent::ApplyDebugSettings()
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

	SetComponentTickInterval(DebugSettings.RefreshInterval);

	const bool bShouldTick = DebugSettings.bEnabled && TerrainManager.IsValid();

	const bool bDrawLabels = DebugSettings.bDrawChunkCoordinates
		|| DebugSettings.bDrawChunkLOD
		|| DebugSettings.bDrawGenerationState;

	SetComponentTickEnabled(bShouldTick);

	if (!bShouldTick || !DebugSettings.bShowCurrentChunk)
	{
		ClearScreenMessages();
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

void UTerrainDebugComponent::RefreshDebugSnapshot()
{
	if (const ATerrainManager* Manager = TerrainManager.Get())
	{
		Manager->BuildDebugSnapshot(DebugSnapshot);
	}
}

void UTerrainDebugComponent::DrawDebugInformation() const
{
	if (!DebugSettings.bEnabled || !GetWorld())
	{
		return;
	}

#if ENABLE_DRAW_DEBUG

	DrawChunks();

#endif

	DrawCurrentChunkInformation();
}

bool UTerrainDebugComponent::ShouldDrawChunk(const FTerrainDebugChunkData& ChunkData) const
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

FColor UTerrainDebugComponent::GetChunkDebugColor(const FTerrainDebugChunkData& ChunkData) const
{
	switch (DebugSettings.ColorMode)
	{
	case ETerrainDebugColorMode::Visibility:
		return GetChunkVisibilityColor(ChunkData);

	case ETerrainDebugColorMode::LOD:
		return GetChunkLODColor(ChunkData);

	case ETerrainDebugColorMode::GenerationState:
		return GetChunkGenerationColor(ChunkData);

	default:
		return GetChunkVisibilityColor(ChunkData);
	}
}

float UTerrainDebugComponent::GetDebugDrawLifetime() const
{
	return DebugSettings.RefreshInterval + 0.05f;
}

void UTerrainDebugComponent::DrawChunkBounds(const FTerrainDebugChunkData& ChunkData, const FColor& Color, const TSet<FIntPoint>& DrawnCoordinates) const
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

void UTerrainDebugComponent::DrawChunks() const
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

ETerrainDebugGenerationState UTerrainDebugComponent::GetChunkGenerationState(const FTerrainDebugChunkData& ChunkData) const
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

FString UTerrainDebugComponent::GetChunkGenerationStateText(const FTerrainDebugChunkData& ChunkData) const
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

FColor UTerrainDebugComponent::GetChunkVisibilityColor(const FTerrainDebugChunkData& ChunkData) const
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

FColor UTerrainDebugComponent::GetChunkLODColor(const FTerrainDebugChunkData& ChunkData) const
{
	const int32 LOD = ChunkData.CurrentLOD;

	if (!DebugSettings.LODColors.IsValidIndex(LOD))
	{
		return DebugSettings.InvalidLODColor;
	}

	return DebugSettings.LODColors[LOD];
}

FColor UTerrainDebugComponent::GetChunkGenerationColor(const FTerrainDebugChunkData& ChunkData) const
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

FString UTerrainDebugComponent::FormatLOD(int32 LOD) const
{
	return LOD == INDEX_NONE ? TEXT("-") : FString::FromInt(LOD);
}

FString UTerrainDebugComponent::BuildChunkDebugLabel(const FTerrainDebugChunkData& ChunkData) const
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

	return FString::Join(Lines, TEXT("\n"));
}

const FTerrainDebugChunkData* UTerrainDebugComponent::FindViewerChunk() const
{
	const ATerrainManager* Manager = TerrainManager.Get();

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

uint64 UTerrainDebugComponent::GetScreenMessageKey(uint32 MessageIndex) const
{
	return (static_cast<uint64>(GetUniqueID()) << 32) | MessageIndex;
}

void UTerrainDebugComponent::DrawCurrentChunkInformation() const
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
			TEXT("Noise: %s | Visual: %s | Collision: %s\n"),
			ChunkData->bNoiseReady ? TEXT("Ready") : TEXT("Not Ready"),
			ChunkData->bVisualReady ? TEXT("Ready") : TEXT("Not Ready"),
			ChunkData->bCollisionReady ? TEXT("Ready") : TEXT("Not Ready"));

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

void UTerrainDebugComponent::ClearScreenMessages() const
{
#if !UE_BUILD_SHIPPING

	if (GEngine)
	{
		GEngine->RemoveOnScreenDebugMessage(GetScreenMessageKey(0));
	}

#endif
}

void UTerrainDebugComponent::UpdateSurfaceTint()
{
	if (!DebugSettings.bDrawSurfaceTint || !TerrainManager.IsValid())
	{
		ClearSurfaceTint();
		return;
	}

	TSet<TWeakObjectPtr<ATerrainChunk>> UpdatedChunks;

	for (const FTerrainDebugChunkData& ChunkData : DebugSnapshot.Chunks)
	{
		if (!ChunkData.bVisible || !ChunkData.bVisualReady || !ShouldDrawChunk(ChunkData))
		{
			continue;
		}

		ATerrainChunk* Chunk = TerrainManager->GetChunkAtCoordinate(ChunkData.ChunkCoordinate);

		if (!IsValid(Chunk))
		{
			continue;
		}

		const FLinearColor Color(GetChunkDebugColor(ChunkData));

		Chunk->SetDebugTint(Color, DebugSettings.SurfaceTintStrength);

		UpdatedChunks.Add(TWeakObjectPtr<ATerrainChunk>(Chunk));
	}

	for (const TWeakObjectPtr<ATerrainChunk>& WeakChunk : TintedChunks)
	{
		if (!UpdatedChunks.Contains(WeakChunk))
		{
			if (ATerrainChunk* Chunk = WeakChunk.Get())
			{
				Chunk->ClearDebugTint();
			}
		}
	}

	TintedChunks = MoveTemp(UpdatedChunks);
}

void UTerrainDebugComponent::ClearSurfaceTint()
{
	for (const TWeakObjectPtr<ATerrainChunk>& WeakChunk : TintedChunks)
	{
		if (ATerrainChunk* Chunk = WeakChunk.Get())
		{
			Chunk->ClearDebugTint();
		}
	}

	TintedChunks.Reset();
}
void UTerrainDebugComponent::UpdateChunkLabel(const FTerrainDebugChunkData& ChunkData)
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

void UTerrainDebugComponent::UpdateChunkLabels()
{
	const bool bDrawLabels = DebugSettings.bDrawChunkCoordinates
		|| DebugSettings.bDrawChunkLOD
		|| DebugSettings.bDrawGenerationState;

	if (!bDrawLabels)
	{
		ClearChunkLabels();
		return;
	}

	TSet<FIntPoint> UpdatedCoordinates;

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

void UTerrainDebugComponent::ClearChunkLabels()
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
