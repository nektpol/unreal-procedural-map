// Developed by Neko Creative Technologies

#include "Debug/TerrainDebugComponent.h"
#include "Generation/TerrainManager.h"
#include "DrawDebugHelpers.h"
#include "SceneManagement.h"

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
		return;
	}

	RefreshDebugSnapshot();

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

	DebugSettings.VerticalOffset = FMath::IsFinite(DebugSettings.VerticalOffset)
		? DebugSettings.VerticalOffset
		: 100.f;

	SetComponentTickInterval(DebugSettings.RefreshInterval);

	const bool bShouldTick = DebugSettings.bEnabled && TerrainManager.IsValid();

	SetComponentTickEnabled(bShouldTick);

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
#if ENABLE_DRAW_DEBUG

	if (!DebugSettings.bEnabled || !GetWorld())
	{
		return;
	}

	DrawChunks();

#endif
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

float UTerrainDebugComponent::GetDebugDrawLifetime() const
{
	return DebugSettings.RefreshInterval + 0.05f;
}

void UTerrainDebugComponent::DrawChunkBounds(const FTerrainDebugChunkData& ChunkData, const FColor& Color) const
{
#if ENABLE_DRAW_DEBUG

	const UWorld* World = GetWorld();

	if (!World || !ChunkData.Bounds.bIsValid)
	{
		return;
	}

	const FBox2D& Bounds = ChunkData.Bounds;

	const double Z = ChunkData.WorldLocation.Z + DebugSettings.VerticalOffset;

	const FVector TopLeft(Bounds.Min.X, Bounds.Max.Y, Z);
	const FVector TopRight(Bounds.Max.X, Bounds.Max.Y, Z);
	const FVector BottomLeft(Bounds.Min.X, Bounds.Min.Y, Z);
	const FVector BottomRight(Bounds.Max.X, Bounds.Min.Y, Z);

	const float Lifetime = GetDebugDrawLifetime();

	const uint8 DepthPriority = DebugSettings.bDrawInForeground ? SDPG_Foreground : SDPG_World;

	const float Thickness = DebugSettings.LineThickness;

	DrawDebugLine(World, TopLeft, TopRight, Color, false, Lifetime, DepthPriority, Thickness);
	DrawDebugLine(World, TopRight, BottomRight, Color, false, Lifetime, DepthPriority, Thickness);
	DrawDebugLine(World, BottomRight, BottomLeft, Color, false, Lifetime, DepthPriority, Thickness);
	DrawDebugLine(World, BottomLeft, TopLeft, Color, false, Lifetime, DepthPriority, Thickness);

#endif
}

void UTerrainDebugComponent::DrawChunkCoordinates(const FTerrainDebugChunkData& ChunkData) const
{
#if ENABLE_DRAW_DEBUG

	const UWorld* World = GetWorld();

	if (!World)
	{
		return;
	}

	const FVector TextLocation = ChunkData.WorldLocation + FVector(0.0, 0.0, DebugSettings.VerticalOffset);

	const FString Label = FString::Printf(
		TEXT("[%d, %d]"),
		ChunkData.ChunkCoordinate.X,
		ChunkData.ChunkCoordinate.Y);

	DrawDebugString(
		World,
		TextLocation,
		Label,
		nullptr,
		DebugSettings.TextColor,
		GetDebugDrawLifetime(),
		true,
		DebugSettings.TextScale);

#endif
}
void UTerrainDebugComponent::DrawChunks() const
{
	if (!DebugSettings.bDrawChunkBounds && !DebugSettings.bDrawChunkCoordinates)
	{
		return;
	}

	for (const FTerrainDebugChunkData& ChunkData : DebugSnapshot.Chunks)
	{
		if (!ShouldDrawChunk(ChunkData))
		{
			continue;
		}

		if (DebugSettings.bDrawChunkBounds)
		{
			const FColor Color = GetChunkDebugColor(ChunkData);

			DrawChunkBounds(ChunkData, Color);
		}

		if (DebugSettings.bDrawChunkCoordinates)
		{
			DrawChunkCoordinates(ChunkData);
		}
	}
}