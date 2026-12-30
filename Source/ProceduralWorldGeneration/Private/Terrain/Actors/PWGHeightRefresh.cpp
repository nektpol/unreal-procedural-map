// Developed by Neko Creative Technologies
#include "Terrain/Actors/PWGTerrainChunk.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"
#include "Generation/PWGCollisionSchedule.h"

void APWGTerrainChunk::BeginHeightRefresh(bool bSurfaceOnly)
{
	bKeepCollision = bSurfaceOnly && (!bHeightRefresh || bKeepCollision) && NoiseMap.IsValid();
	InvalidateGenerationRequests();
	bHeightRefresh = true;
	RequestNoiseMap();
}

void APWGTerrainChunk::AdvanceHeightRefresh()
{
	if (!PendingHeights)
	{
		RequestNoiseMap();
		return;
	}
	DesiredLOD = BuildMap().ResolveVisualLOD(StreamingLOD);
	if (PendingLOD != DesiredLOD) PendingVisual.Reset();
	if (GenerationParameters.DrawType == ENoiseDrawType::Mesh && DesiredLOD != INDEX_NONE && !PendingVisual)
		RequestMeshData();
	if (bCollisionRequired && !bCollisionMeshGenerated) bKeepCollision = false;
	if (bCollisionRequired && !bKeepCollision && !PendingCollision && !bCookReady) RequestCollisionData();
}

bool APWGTerrainChunk::CanPublishHeightRefresh() const
{
	if (!PendingHeights || RequestedLOD != INDEX_NONE || bCollisionDataRequested) return false;
	auto Valid = [](const FTerrainTrackedMeshDataPtr& Data)
	{
		return Data && !Data->GetData().GetVertices().IsEmpty() && !Data->GetData().GetTriangles().IsEmpty();
	};
	if (bCollisionRequired && !bKeepCollision && !bCookReady && !Valid(PendingCollision)) return false;
	return GenerationParameters.DrawType != ENoiseDrawType::Mesh || DesiredLOD == INDEX_NONE ||
		(PendingLOD == DesiredLOD && Valid(PendingVisual));
}

void APWGTerrainChunk::NotifyEditorRefresh()
{
	if (GetWorld() && !GetWorld()->IsGameWorld())
		if (auto* Manager = Cast<APWGTerrainManager>(GetOwner())) Manager->PublishHeightGroups();
}

void APWGTerrainChunk::PublishHeightRefresh()
{
	check(CanPublishHeightRefresh());
	PublicationReadyFrame = MAX_uint64;
	auto Visual = MoveTemp(PendingVisual);
	auto Collision = MoveTemp(PendingCollision);
	NoiseMap = PendingHeights->TakeData();
	PendingHeights.Reset();
	bHeightRefresh = false;
	InvalidateGeneratedTextures(CurrentLOD);
	SurfaceGrid = {};
	SurfaceInstance = nullptr;
	SurfaceDataTexture = nullptr;
	CurrentLOD = INDEX_NONE;
	if (bKeepCollision)
	{
		bKeepCollision = false;
	}
	else if (bCollisionRequired)
	{
		// Only switch collision once the whole connected group can publish.
		if (bCookReady) PublishCollisionCook();
		else OnCollisionDataReceived(Collision->GetData());
	}
	else
	{
		bCollisionMeshGenerated = false;
		CollisionMesh->ClearAllMeshSections();
		ClearExtraCollision();
	}
	if (Visual && DesiredLOD != INDEX_NONE)
	{
		InitializeMaterials();
		RequestedLOD = PendingLOD;
		OnMeshDataReceived(Visual->GetData());
	}
	else
	{
		TerrainMesh->ClearAllMeshSections();
		ResetWater();
		if (IsChunkVisible()) GenerateChunk();
	}
	PendingLOD = INDEX_NONE;
}

void APWGTerrainManager::PublishHeightGroups()
{
	check(IsInGameThread());
	const bool bGame = GetWorld()->IsGameWorld();
	const bool bSchedule = bGame && bScheduleCollisionReplacements;
	const uint64 Frame = GFrameCounter;
	if (CollisionBudgetFrame != Frame)
	{
		CollisionBudgetFrame = Frame;
		CollisionSpentMs = 0;
		CollisionTileStartsThisFrame = CollisionPublicationsThisFrame = 0;
	}
	DeferredCollisionWork = 0;
	if (CollisionWork.IsEmpty() && PendingHeightChunks.IsEmpty()) return;

	struct FWork
	{
		FPWGCollisionRank Rank;
		TWeakObjectPtr<APWGTerrainChunk> Chunk;
		TArray<FIntPoint> Group;
	};
	TArray<FWork> Starts, Publications;
	for (auto It = CollisionWork.CreateIterator(); It; ++It)
	{
		auto* C = It.Key().Get();
		if (!C || !C->CookPayload || !C->bCollisionRequired || C->CookingBody ||
			GetChunkAtCoordinate(C->ChunkCoordinate) != C)
		{
			It.RemoveCurrent();
			continue;
		}
		auto& Work = (C->bCookReady ? Publications : Starts).AddDefaulted_GetRef();
		Work.Chunk = C;
		Work.Rank = {CalculateGenerationPriority(C->ChunkCoordinate, ETerrainGenerationTaskType::Collision),
			It.Value(), C->ChunkCoordinate};
	}
	auto Earlier = [&](const FWork& A, const FWork& B)
	{
		return A.Rank.Before(B.Rank, Frame, CollisionPromotionFrames);
	};
	Starts.Sort(Earlier);
	for (const auto& Work : Starts)
	{
		if (bSchedule && !FPWGCollisionRank::CanRun(CollisionTileStartsThisFrame, MaxCollisionTileStartsPerFrame,
			CollisionSpentMs, CollisionSchedulingBudgetMs)) break;
		auto* C = Work.Chunk.Get();
		if (!C || !CollisionWork.Remove(Work.Chunk)) continue;
		const double Begin = FPlatformTime::Seconds();
		C->CookNextTile();
		CollisionSpentMs += (FPlatformTime::Seconds()-Begin)*1000.;
		++CollisionTileStartsThisFrame;
	}

	for (auto It = PendingHeightChunks.CreateIterator(); It; ++It)
	{
		auto* Chunk = GetChunkAtCoordinate(*It);
		if (!IsValid(Chunk) || !Chunk->IsHeightRefreshPending()) It.RemoveCurrent();
		else Chunk->AdvanceHeightRefresh();
	}

	// Never expose half a seam. Connected edits publish together, unrelated groups can finish independently.
	TSet<FIntPoint> Remaining = PendingHeightChunks;
	int32 Budget = bGame && !bSchedule ? FMath::Max(1,MaxSubmissionsPerFrame) : MAX_int32;
	while (Remaining.Num() && Budget > 0)
	{
		TArray<FIntPoint> Group;
		Group.Add(*Remaining.CreateConstIterator());
		Remaining.Remove(Group[0]);
		bool bReady = true;
		for (int32 I=0; I<Group.Num(); ++I)
		{
			const FIntPoint Coord = Group[I];
			bReady &= GetChunkAtCoordinate(Coord)->CanPublishHeightRefresh();
			for (int32 Y=-1; Y<=1; ++Y)
				for (int32 X=-1; X<=1; ++X)
				{
					const FIntPoint Neighbor = Coord + FIntPoint(X,Y);
					if (Remaining.Remove(Neighbor)) Group.Add(Neighbor);
				}
		}
		if (!bReady) continue;
		auto& Work = Publications.AddDefaulted_GetRef();
		Work.Group = MoveTemp(Group);
		Budget -= Work.Group.Num();
		if (!bSchedule) continue;
		Work.Rank.Queued = Frame;
		for (const FIntPoint& Coord : Work.Group)
		{
			auto* C = GetChunkAtCoordinate(Coord);
			C->PublicationReadyFrame = FMath::Min(C->PublicationReadyFrame, Frame);
			Work.Rank.Queued = FMath::Min(Work.Rank.Queued, C->PublicationReadyFrame);
			const auto Source = CalculateGenerationPriority(Coord, C->bCollisionRequired ?
				ETerrainGenerationTaskType::Collision : ETerrainGenerationTaskType::Mesh);
			if (Coord == Work.Group[0] || Source.IsHigherPriorityThan(Work.Rank.Source) ||
				(!Work.Rank.Source.IsHigherPriorityThan(Source) &&
				(Coord.X < Work.Rank.Coord.X || (Coord.X == Work.Rank.Coord.X && Coord.Y < Work.Rank.Coord.Y))))
			{
				Work.Rank.Source = Source;
				Work.Rank.Coord = Coord;
			}
		}
	}
	if (bSchedule) Publications.Sort(Earlier);
	for (const auto& Work : Publications)
	{
		if (bSchedule && !FPWGCollisionRank::CanRun(CollisionPublicationsThisFrame, MaxCollisionPublicationsPerFrame,
			CollisionSpentMs, CollisionSchedulingBudgetMs))
		{
			if (!Work.Group.IsEmpty()) ++DeferredCollisionWork;
			continue;
		}
		const double Begin = FPlatformTime::Seconds();
		if (Work.Group.IsEmpty())
		{
			auto* C = Work.Chunk.Get();
			if (!C || !CollisionWork.Remove(Work.Chunk)) continue;
			C->PublishCollisionCook();
		}
		else
		{
			for (const FIntPoint& Coord : Work.Group)
			{
				PendingHeightChunks.Remove(Coord);
				GetChunkAtCoordinate(Coord)->PublishHeightRefresh();
			}
		}
		CollisionSpentMs += (FPlatformTime::Seconds()-Begin)*1000.;
		++CollisionPublicationsThisFrame;
	}
	DeferredCollisionWork += CollisionWork.Num();
}
