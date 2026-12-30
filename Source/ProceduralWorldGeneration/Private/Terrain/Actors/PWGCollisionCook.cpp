// Developed by Neko Creative Technologies
#include "Terrain/Actors/PWGTerrainChunk.h"
#include "Terrain/Actors/PWGCollisionMeshComponent.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "PhysicsEngine/BodySetup.h"
#include "Profiling/PWGTerrainProfilingScope.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

void APWGTerrainChunk::SetNavigationRequired(bool bRequired)
{
	if (bNavigationRequired == bRequired) return;
	bNavigationRequired = bRequired;
	for (int32 Index = 0; Index < GetCollisionTileCount(); ++Index)
	{
		auto& Tile = PublishedTile(Index);
		Tile->SetCanEverAffectNavigation(bRequired && Tile->IsQueryCollisionEnabled());
	}
}

void APWGTerrainChunk::EnableCollisionTiles(ECollisionEnabled::Type Mode)
{
	if (CollisionMesh->GetCollisionEnabled() == Mode) return;
	CollisionMesh->SetCollisionEnabled(Mode);
	CollisionMesh->SetCanEverAffectNavigation(bNavigationRequired && Mode != ECollisionEnabled::NoCollision);
	for (auto& Tile : ExtraCollisionTiles)
	{
		Tile->SetCollisionEnabled(Mode);
		Tile->SetCanEverAffectNavigation(bNavigationRequired && Mode != ECollisionEnabled::NoCollision);
	}
}

void APWGTerrainChunk::ClearExtraCollision()
{
	for (auto& Tile : ExtraCollisionTiles) Tile->DestroyComponent();
	ExtraCollisionTiles.Reset();
	for (auto& Tile : StagedTiles)
		if (Tile) Tile->DestroyComponent();
	StagedTiles.Reset();
	LastCollisionTilesCooked = 0;
}

void APWGTerrainChunk::StartCollisionCook(FTerrainTrackedMeshDataPtr Payload)
{
	check(IsInGameThread() && !CookingBody && !bCookReady);
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_SelectCollisionTiles);
	CookPayload = MoveTemp(Payload);
	const auto& Tiles = CookPayload->GetData().CollisionTiles;
	const int32 Count = FMath::Max(1, Tiles.Num());
	DirtyTiles.Reset();
	CookIndex = 0;
	if (StagedTiles.Num() < Count) StagedTiles.SetNum(Count);
	for (int32 I = 0; I < Count; ++I)
	{
		if (!Tiles.IsEmpty() && Count == GetCollisionTileCount())
		{
			const auto* Section = PublishedTile(I)->GetProcMeshSection(0);
			if (Section && Tiles[I].Matches(*Section)) continue;
		}
		DirtyTiles.Add(I);
	}
	ScheduleNextTile();
}

void APWGTerrainChunk::ScheduleNextTile()
{
	auto* Manager = Cast<APWGTerrainManager>(GetOwner());
	const bool bSchedule = IsValid(Manager) && Manager->bScheduleCollisionReplacements &&
		Manager->GetChunkAtCoordinate(ChunkCoordinate) == this;
	if (CookIndex < DirtyTiles.Num())
	{
		if (bSchedule) Manager->CollisionWork.Add(this, GFrameCounter);
		else CookNextTile();
		return;
	}
	bCollisionDataRequested = false;
	bCookReady = true;
	if (!bHeightRefresh)
	{
		if (bSchedule) Manager->CollisionWork.Add(this, GFrameCounter);
		else PublishCollisionCook();
	}
	ReleaseCookSlot();
}

void APWGTerrainChunk::CookNextTile()
{
	// One active Chaos cook per scheduler slot, including time queued between tiles.
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_StageCollisionCook);
	PWG_PROFILE_CHUNK_SCOPE(GetTerrainProfiler(), CollisionCooking, ChunkCoordinate, GenerationParameters.CollisionLOD, 0);
	const int32 Index = DirtyTiles[CookIndex];
	const auto& Data = CookPayload->GetData();
	auto& StagedCollisionMesh = StagedTiles[Index];
	if (!StagedCollisionMesh)
	{
		auto* Spare = NewObject<UPWGCollisionMeshComponent>(this, NAME_None, RF_Transient);
		Spare->SetupAttachment(TerrainMesh);
		Spare->SetVisibility(false);
		Spare->SetHiddenInGame(true);
		Spare->SetCastShadow(false);
		Spare->SetVisibleInRayTracing(false);
		Spare->SetCollisionProfileName(TEXT("BlockAll"));
		Spare->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Spare->SetGenerateOverlapEvents(false);
		Spare->SetCanEverAffectNavigation(false);
		Spare->bUseAsyncCooking = false;
		Spare->bUseComplexAsSimpleCollision = true;
		Spare->RegisterComponent();
		StagedCollisionMesh = Spare;
	}

	// Populate the triangle provider without triggering the component's automatic triangle cook.
	const FPWGCollisionTile* Tile = Data.CollisionTiles.IsEmpty() ? nullptr : &Data.CollisionTiles[Index];
	StagedCollisionMesh->CreateMeshSection(0, Tile ? Tile->Vertices : Data.GetVertices(),
		Tile ? Tile->Indices : Data.GetTriangles(), {}, {}, {}, {}, false);
	StagedCollisionMesh->GetProcMeshSection(0)->bEnableCollision = true;
	CookingBody = NewObject<UBodySetup>(StagedCollisionMesh, NAME_None, RF_Transient);
	CookingBody->BodySetupGuid = FGuid::NewGuid();
	CookingBody->bGenerateMirroredCollision = false;
	CookingBody->bDoubleSidedGeometry = true;
	CookingBody->CollisionTraceFlag = CTF_UseComplexAsSimple;
	CookingBody->CreatePhysicsMeshesAsync(FOnAsyncPhysicsCookFinished::CreateUObject(
		this,&APWGTerrainChunk::FinishCollisionCook,GenerationID,CookingBody.Get()));
}

void APWGTerrainChunk::FinishCollisionCook(bool bSuccess, uint64 RequestID, UBodySetup* Body)
{
	check(IsInGameThread());
	if (GenerationID != RequestID || Body != CookingBody.Get()) return;
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_FinishCollisionCook);
	CookingBody = nullptr;
	auto& StagedCollisionMesh = StagedTiles[DirtyTiles[CookIndex]];
	if (bSuccess && !Body->TriMeshGeometries.IsEmpty())
	{
		StagedCollisionMesh->ProcMeshBodySetup = Body;
	}
	else
	{
		// Use a synchronous retry on the inactive component only.
		UE_LOG(LogTemp,Warning,TEXT("PWG collision cook failed at %s. Retrying synchronously."),*ChunkCoordinate.ToString());
		const FProcMeshSection Copy = *StagedCollisionMesh->GetProcMeshSection(0);
		StagedCollisionMesh->SetProcMeshSection(0,Copy);
		if (StagedCollisionMesh->GetBodySetup()->TriMeshGeometries.IsEmpty())
		{
			CancelCollisionCook();
			return;
		}
	}
	++CookIndex;
	ScheduleNextTile();
}

void APWGTerrainChunk::PublishCollisionCook()
{
	check(IsInGameThread() && bCollisionRequired && bCookReady);
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_PublishCollisionCook);
	PWG_PROFILE_CHUNK_SCOPE(GetTerrainProfiler(), ChunkCollisionStateUpdate, ChunkCoordinate, GenerationParameters.CollisionLOD, 0);
	const int32 Count = FMath::Max(1, CookPayload->GetData().CollisionTiles.Num());
	for (int32 I = Count; I <= ExtraCollisionTiles.Num(); ++I)
		PublishedTile(I)->DestroyComponent();
	ExtraCollisionTiles.SetNum(Count-1);
	for (int32 I : DirtyTiles)
	{
		auto& Next = StagedTiles[I];
		auto& Old = PublishedTile(I);
		Next->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Next->RecreatePhysicsState();
		Next->SetCanEverAffectNavigation(bNavigationRequired);
		if (Old)
		{
			Old->SetCanEverAffectNavigation(false);
			Old->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Old->ClearAllMeshSections();
		}
		Swap(Next, Old);
	}
	for (int32 I = Count; I < StagedTiles.Num(); ++I)
		if (StagedTiles[I]) StagedTiles[I]->DestroyComponent();
	StagedTiles.SetNum(Count);
	LastCollisionTilesCooked = DirtyTiles.Num();
	DirtyTiles.Reset();
	CookPayload.Reset();
	bCookReady = false;
	bCollisionMeshGenerated = true;
}

void APWGTerrainChunk::ReleaseCookSlot()
{
	auto Done = MoveTemp(CookCompletion);
	if (Done) Done();
}

void APWGTerrainChunk::CancelCollisionCook()
{
	if (!CookPayload) return;
	if (auto* Manager = Cast<APWGTerrainManager>(GetOwner())) Manager->CollisionWork.Remove(this);
	if (CookingBody) CookingBody->AbortPhysicsMeshAsyncCreation();
	CookingBody = nullptr;
	bCookReady = false;
	bCollisionDataRequested = false;
	for (int32 I : DirtyTiles)
		if (IsValid(StagedTiles[I])) StagedTiles[I]->ClearAllMeshSections();
	DirtyTiles.Reset();
	CookPayload.Reset();
	ReleaseCookSlot();
}
