// Developed by Neko Creative Technologies
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Hydrology/PWGPublicationProfile.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"
#include "Hydrology/PWGHydrologyLibrary.h"
#include "Hydrology/PWGWaterQueryIndex.h"
#include "Containers/Ticker.h"
#include "Algo/BinarySearch.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"

CSV_DEFINE_CATEGORY(PWGPublication, true);

namespace
{
	const FName RiverProviderId(TEXT("PWG.River"));

	struct FWaterSection
	{
		const UPWGWaterAppearance* Appearance = nullptr;
		TArray<FVector> Vertices;
		TArray<FVector> Normals;
		TArray<int32> Indices;
		TArray<FVector2D> UVs;
		TArray<FVector2D> VelocityMetersPerSecond;
		TArray<FVector2D> FeatureWeights;

		void AddQuad(int32 A, int32 B, int32 C, int32 D)
		{
			// Unreal front faces wind clockwise from above.
			if (FVector::CrossProduct(Vertices[B]-Vertices[A],Vertices[C]-Vertices[A]).Z > 0)
			{
				Indices.Append({A,C,B,B,C,D});
			}
			else
			{
				Indices.Append({A,B,C,B,D,C});
			}
			// Area-weighted geometric normals carry lighting down the waterfall face.
			for (int32 I=Indices.Num()-6; I<Indices.Num(); I+=3)
			{
				const int32 X=Indices[I], Y=Indices[I+1], Z=Indices[I+2];
				FVector N=FVector::CrossProduct(Vertices[Z]-Vertices[X],Vertices[Y]-Vertices[X]);
				if (N.Z<0.) N=-N;
				Normals[X]+=N;
				Normals[Y]+=N;
				Normals[Z]+=N;
			}
		}

		void AddPoint(FVector2D XY, double Height, FVector2D Velocity = FVector2D::ZeroVector, FVector2D Features = FVector2D::ZeroVector)
		{
			Vertices.Emplace(XY,Height);
			Normals.Add(FVector::ZeroVector);
			UVs.Add(XY/100.);
			VelocityMetersPerSecond.Add(Velocity);
			FeatureWeights.Add(Features);
		}
	};

	bool BuildShoreMasks(const UPWGHydrologyGrid& Grid, const UPWGHydrologyLibrary& Library,
		TArray<FPWGModifierRecord>* Records, FPWGWaterQueryIndex& Queries,int32 FirstRow=0,int32 EndRow=MAX_int32)
	{
		CSV_SCOPED_TIMING_STAT(PWGPublication, StageShores);
		// Adjacent cells with the same environment form one rectangle. Maximum wetness
		// over those rectangles gives distance to their union without internal seams.
		for (int32 Y=FirstRow; Y<FMath::Min(EndRow,Grid.CellsPerRegion); ++Y)
		{
			const UPWGWaterEnvironment* Active = nullptr;
			int32 Start = 0;
			const UPWGWaterDefinition* SpanBody=nullptr;
			double SpanLevel=0;
			int32 SpanStart=0;
			for (int32 X=0; X<=Grid.CellsPerRegion; ++X)
			{
				const UPWGWaterDefinition* Body = nullptr;
				FPWGBasinCell Cell;
				FPWGBasin Basin;
				if (X<Grid.CellsPerRegion && Grid.ReadBasinCell(X,Y,Cell))
				{
					if (Cell.bSeaConnected) Body = Library.Ocean;
					else if (Cell.DepthMeters>0 && Grid.ReadBasin(Cell.BasinIndex,Basin) && !Basin.LakeId.IsNone())
						Body = Library.FindWaterDefinition(Basin.LakeId);
				}
				const double Level=Grid.SeaLevelCm+(Cell.bSeaConnected ? 0. : 100.*Basin.SpillElevationMeters);
				if (Body!=SpanBody || (Body && Level!=SpanLevel))
				{
					if (SpanBody)
					{
						if (Queries.Patches.Num()>=Library.Drainage->MaxWaterQueryPatches) return false;
						FVector2D XY;
						FPWGHydrologySample PositionSample;
						if (!Grid.ReadGridNode(SpanStart,Y,XY,PositionSample)) return false;
						XY-=FVector2D(Grid.SpacingCm*.5,Grid.SpacingCm*.5);
						const FVector O(XY,SpanLevel), DX((X-SpanStart)*Grid.SpacingCm,0.,0.), DY(0.,Grid.SpacingCm,0.);
						Queries.Add(*SpanBody,SpanBody==Library.Ocean.Get() ? EPWGWaterBodyKind::Coast : EPWGWaterBodyKind::Lake,
							O,O+DX,O+DY,O+DX+DY);
					}
					SpanBody=Body; SpanLevel=Level; SpanStart=X;
				}
				const auto* Next = Body ? Body->Environment.Get() : nullptr;
				if (Active == Next) continue;
				if (Records && Active && (Active->MoistureStrength>0 || Active->bSuppressFoliage))
				{
					if (Records->Num()>=Library.Drainage->MaxBankSpans) return false;
					FVector2D Center;
					FPWGHydrologySample Sample;
					if (!Grid.ReadGridNode(Start,Y,Center,Sample)) return false;
					Center.X += .5*(X-Start-1)*Grid.SpacingCm;
					auto& R = Records->AddDefaulted_GetRef();
					R.Request.ModifierId = FGuid::NewDeterministicGuid(FString::Printf(TEXT("PWG.Shore/%lld/%lld"),
						int64(Grid.Region.X)*Grid.RegionStride+Start,int64(Grid.Region.Y)*Grid.RegionStride+Y));
					R.Request.Points.AddDefaulted_GetRef().Position = FVector(Center,0.);
					R.Profile.Shape = EPWGModifierShape::Box;
					R.Profile.Length = (X-Start)*Grid.SpacingCm;
					R.Profile.Width = Grid.SpacingCm;
					R.Profile.BlendDistance = 0;
					Active->ApplyBankSettings(R);
				}
				Active = Next;
				Start = X;
			}
		}
		return true;
	}

}

bool FPWGWaterQueryIndex::AddLakeAndCoast(const UPWGHydrologyGrid& Grid, const UPWGHydrologyLibrary& Library,int32 FirstRow,int32 EndRow)
{
	return BuildShoreMasks(Grid,Library,nullptr,*this,FirstRow,EndRow);
}

int32 APWGTerrainManager::GetRiverCarvingCount() const
{
	int32 Count=0;
	if (ModifierRegistry)
		for (const auto& Pair : ModifierRegistry->Entries)
			if (Pair.Value.Record.ProviderId==RiverProviderId) ++Count;
	return Count;
}

void APWGTerrainManager::CancelRiverRequest()
{
	if (CarvingGrid) CarvingGrid->CancelGrid();
	CarvingGrid=nullptr;
	bRiverCarvingPending=false;
}

void APWGTerrainManager::ClearRiverCarving()
{
	auto Cleared=MakeHydrologyState();
	if (CommittedHydrology) Cleared.Settings.ExcludedRiverLinks=CommittedHydrology->Settings.ExcludedRiverLinks;
	CommittedHydrology=MoveTemp(Cleared);
	WaterQueryIndex.Reset();
	CancelRiverRequest();
	RiverCarvingError.Reset();
	if (RiverWaterMesh)
	{
		RiverWaterMesh->ClearAllMeshSections();
		RiverWaterMesh->EmptyOverrideMaterials();
	}
	if (ModifierRegistry)
	{
		ModifierRegistry->ReplaceProceduralCarves(RiverProviderId,{},0,false,RiverCarvingError);
		ModifierRegistry->ReplaceShoreMasks({});
	}
}

void APWGTerrainManager::RebuildRiverCarving()
{
	RequestRiverCarving(false);
}

void APWGTerrainManager::RequestRiverCarving(bool bApproveReviews)
{
	if (!bEnableHydrology)
	{
		RiverCarvingError=TEXT("Enable Hydrology before requesting river carving.");
		return;
	}
	auto State=MakeHydrologyState();
	if (CommittedHydrology) State.Settings.ExcludedRiverLinks=CommittedHydrology->Settings.ExcludedRiverLinks;
	State.bPublished=true;
	SubmitHydrologyState(MoveTemp(State),false,bApproveReviews);
}

FPWGHydrologyState APWGTerrainManager::MakeHydrologyState() const
{
	FPWGHydrologyState State;
	State.SchemaVersion=1;
	State.WorldSeed=ChunkGenerationParameters.NoiseGenerationParameters.Seed;
	State.WorldRevision=ModifierLibrary ? ModifierLibrary->WorldRevision : 0;
	State.HydrologyRevision=HydrologyLibrary ? HydrologyLibrary->SaveRevision : 0;
	State.HydrologyLibraryPath=GetPathNameSafe(HydrologyLibrary.Get());
	State.ModifierLibraryPath=GetPathNameSafe(ModifierLibrary.Get());
	State.Settings.CenterRegion=CarvingCenterRegion;
	State.Settings.bEnableHydrology=bEnableHydrology;
	return State;
}

FPWGHydrologyState APWGTerrainManager::CaptureHydrologyState() const
{
	return CommittedHydrology ? CommittedHydrology.GetValue() : MakeHydrologyState();
}

bool APWGTerrainManager::RestoreHydrologyState(const FPWGHydrologyState& State,bool bApproveReviews)
{
	return SubmitHydrologyState(State,true,bApproveReviews);
}

bool APWGTerrainManager::ApplyHydrologyRuntimeSettings(const FPWGHydrologyRuntimeSettings& Settings,bool bApproveReviews)
{
	auto State=MakeHydrologyState();
	State.Settings=Settings;
	State.bPublished=Settings.bEnableHydrology;
	return SubmitHydrologyState(MoveTemp(State),false,bApproveReviews);
}

namespace
{
	bool SameWorld(const FPWGHydrologyState& A,const FPWGHydrologyState& B)
	{
		return A.SchemaVersion==B.SchemaVersion && A.WorldSeed==B.WorldSeed && A.WorldRevision==B.WorldRevision &&
			A.HydrologyRevision==B.HydrologyRevision && A.HydrologyLibraryPath==B.HydrologyLibraryPath &&
			A.ModifierLibraryPath==B.ModifierLibraryPath;
	}
}

bool APWGTerrainManager::SubmitHydrologyState(FPWGHydrologyState State,bool CheckSignature,bool ApproveReviews)
{
	auto Fail=[this](const TCHAR* Message){RiverCarvingError=Message; return false;};
	const auto Original=MakeHydrologyState();
	if (!SameWorld(State,Original)) return Fail(TEXT("Hydrology schema, seed, library or content revision mismatch."));
	if ((State.bPublished && !State.Settings.bEnableHydrology) || (!State.bPublished && State.GridSignature!=0) ||
		State.GridSignature<0 || State.GridSignature>MAX_uint32)
		return Fail(TEXT("Invalid hydrology publication state."));
	auto& Links=State.Settings.ExcludedRiverLinks;
	if (Links.Num()>(HydrologyLibrary ? HydrologyLibrary->MaxExcludedRiverLinks : 0))
		return Fail(TEXT("Hydrology link override budget exceeded."));
	Links.Sort();
	for (int32 I=0; I<Links.Num(); ++I)
		if (!Links[I].IsValid() || (I && Links[I]==Links[I-1]))
			return Fail(TEXT("Hydrology exclusions require unique valid river link IDs."));
	if (!State.bPublished)
	{
		ClearRiverCarving();
		bEnableHydrology=State.Settings.bEnableHydrology;
		CarvingCenterRegion=State.Settings.CenterRegion;
		if (CaptureHydrologyState().Settings.ExcludedRiverLinks!=State.Settings.ExcludedRiverLinks) InvalidateTravelData();
		CommittedHydrology=MoveTemp(State);
		RefreshOceanAppearance();
		return true;
	}
	if (!ModifierRegistry || !ModifierLibrary || !HydrologyLibrary || !HydrologyLibrary->Drainage ||
		!HydrologyLibrary->Drainage->bRefineRiverPaths)
		return Fail(TEXT("Assign a modifier library and enable refined hydrology paths."));
	CancelRiverRequest();
	RiverCarvingError.Reset();
	CarvingGrid=RequestConnectedHydrologyGrid(State.Settings.CenterRegion,RiverCarvingError);
	if (!CarvingGrid) return false;
	bRiverCarvingPending=true;
	TWeakObjectPtr<APWGTerrainManager> WeakManager(this);
	TWeakObjectPtr<UPWGHydrologyGrid> Expected(CarvingGrid.Get());
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
		[WeakManager,Expected,Original,State=MoveTemp(State),CheckSignature,ApproveReviews](float) mutable
	{
		auto* Manager=WeakManager.Get();
		auto* Grid=Expected.Get();
		if (!Manager || !Grid || Manager->CarvingGrid.Get()!=Grid) return false;
		if (Grid->GetGridState()==EPWGGridState::Pending) return true;
		const auto Current=Manager->MakeHydrologyState();
		if (!SameWorld(Original,Current) || Original.Settings.CenterRegion!=Current.Settings.CenterRegion ||
			Original.Settings.bEnableHydrology!=Current.Settings.bEnableHydrology)
			Manager->RiverCarvingError=TEXT("Hydrology inputs changed during generation.");
		else if (CheckSignature && Grid->GridSignature()!=State.GridSignature)
			Manager->RiverCarvingError=TEXT("Saved hydrology grid does not match the current generation settings.");
		else if (Manager->PublishRiverCarving(ApproveReviews,State))
		{
			Manager->RiverCarvingError.Reset();
			State.GridSignature=Grid->GridSignature();
			Manager->CarvingCenterRegion=State.Settings.CenterRegion;
			Manager->bEnableHydrology=State.Settings.bEnableHydrology;
			if (Manager->CaptureHydrologyState().Settings.ExcludedRiverLinks!=State.Settings.ExcludedRiverLinks) Manager->InvalidateTravelData();
			Manager->CommittedHydrology=MoveTemp(State);
			Manager->RefreshOceanAppearance();
		}
		Manager->CancelRiverRequest();
		return false;
	}));
	return true;
}

bool APWGTerrainManager::PublishRiverCarving(bool ApproveReviews,const FPWGHydrologyState& State)
{
	CSV_SCOPED_TIMING_STAT(PWGPublication, Publish);
	auto Fail=[this](const TCHAR* Message){RiverCarvingError=Message;return false;};
	auto& Grid=*CarvingGrid;
	FPWGRiverNetworkSummary Network;
	if (!Grid.GetRiverNetworkSummary(Network))
		return Fail(TEXT("No usable river network. Check grid, drainage, basin and profile settings."));
	if (!ModifierLibrary || !ModifierRegistry || !IsCurrentCarvingGrid(Grid,State.Settings.CenterRegion))
		return Fail(TEXT("Hydrology inputs changed or refinement unavailable. Rebuild to use current settings."));
	const auto& Settings=*HydrologyLibrary->Drainage;
	if (Settings.MaxCarvingSegments<1 || Network.SegmentCount>Settings.MaxCarvingSegments || Settings.MaxCarvingPoints<2)
		return Fail(TEXT("Check the configured carving segment and point budgets."));
	TArray<FPWGModifierRequest> Requests;
	Requests.Reserve(Network.SegmentCount);
	auto Queries=MakeShared<FPWGWaterQueryIndex>();
	FVector2D Origin;
	FPWGHydrologySample OriginSample;
	if (!Grid.ReadGridNode(0,0,Origin,OriginSample)) return Fail(TEXT("Missing hydrology window origin."));
	const double Half=Grid.SpacingCm*.5;
	const FVector2D Lower=Origin-FVector2D(Half,Half);
	Queries->Window=FBox2D(Lower,Lower+FVector2D(1.,1.)*(Grid.CellsPerRegion*Grid.SpacingCm));
	Queries->Freeboard=100.*Settings.RoadFreeboardMeters;
	Queries->MaxPoints=Settings.MaxRoadQueryPoints;
	Queries->MaxCandidates=Settings.MaxRoadQueryCandidates;
	if (!FMath::IsFinite(Queries->Freeboard) || Queries->Freeboard<0 || Queries->MaxPoints<2 ||
		Queries->MaxCandidates<1 || Settings.MaxWaterQueryPatches<1) return Fail(TEXT("Invalid water query settings."));
	TArray<FWaterSection> Water;
	TMap<FGuid,const UPWGWaterEnvironment*> RiverBanks;
	auto SectionFor=[&Water](const UPWGWaterDefinition& Definition) -> FWaterSection&
	{
		for (auto& Existing : Water)
			if (Existing.Appearance==Definition.Appearance.Get()) return Existing;
		auto& Added=Water.AddDefaulted_GetRef();
		Added.Appearance=Definition.Appearance.Get();
		return Added;
	};
	int64 VertexCount=0;
	int64 Total=0;
	{
		CSV_SCOPED_TIMING_STAT(PWGPublication, StageRivers);
		for (int32 I=0; I<Network.SegmentCount; ++I)
		{
			const FGuid LinkId=Grid.GetRiverLinkId(I);
			if (Algo::BinarySearch(State.Settings.ExcludedRiverLinks,LinkId)!=INDEX_NONE) continue;
			FPWGRiverSegment Edge;
			double Length;
			int32 Intervals;
			if (!Grid.ReadRiverSegment(I,Edge) || !Grid.GetRiverPathInfo(I,Length,Intervals))
				return Fail(TEXT("Missing refined river data."));
			Total+=int64(Intervals)+1;
			if (Total>Settings.MaxCarvingPoints || Intervals>=ModifierLibrary->Settings.MaxPoints)
				return Fail(TEXT("River samples exceed the total carving budget or per-corridor point limit."));
			const auto* River=HydrologyLibrary->SelectRiver(Edge.NormalizedFlow);
			const auto* Def=River ? ModifierLibrary->ResolveModifier(River->ChannelModifierId) : nullptr;
			if (!Def || Def->Profile.Width<=0 || Def->Profile.Depth<=0)
				return Fail(TEXT("Missing or invalid channel modifier dimensions."));
			FWaterSection* Ribbon=Settings.bGenerateWaterGeometry ? &SectionFor(*River) : nullptr;
			VertexCount+=Ribbon ? 2*(int64(Intervals)+1) : 0;
			if (VertexCount>Settings.MaxWaterVertices) return Fail(TEXT("Water geometry exceeds the vertex budget."));
			auto& Request=Requests.AddDefaulted_GetRef();
			Request.ModifierId=LinkId;
			Request.DefinitionId=River->ChannelModifierId;
			RiverBanks.Add(Request.ModifierId,River->Environment);
			Request.Points.Reserve(Intervals+1);
			FPWGRiverSection Previous;
			for (int32 K=0; K<=Intervals; ++K)
			{
				const double T=double(K)/Intervals;
				FPWGRiverSection Section;
				if (!Grid.SampleRiverSection(I,T,Section)) return Fail(TEXT("Could not sample river section."));
				if (K>0)
				{
					if (Queries->Patches.Num()>=Settings.MaxWaterQueryPatches) return Fail(TEXT("Water query patch budget exceeded."));
					Queries->Add(*River,EPWGWaterBodyKind::River,FVector(Previous.LeftEdgeCm,Previous.WaterLevelCm),
						FVector(Previous.RightEdgeCm,Previous.WaterLevelCm),FVector(Section.LeftEdgeCm,Section.WaterLevelCm),
						FVector(Section.RightEdgeCm,Section.WaterLevelCm),Previous.Tangent*Previous.SpeedMetersPerSecond,
						Section.Tangent*Section.SpeedMetersPerSecond);
				}
				Previous=Section;
				if (Ribbon)
				{
					const int32 N=Ribbon->Vertices.Num();
					const double Level=Section.WaterLevelCm;
					const FVector2D Velocity = Section.Tangent * Section.SpeedMetersPerSecond;
					const FVector2D Features(FMath::Max(Section.RapidIntensity,Section.WaterfallIntensity),Section.ConfluenceIntensity);
					Ribbon->AddPoint(Section.LeftEdgeCm,Level,Velocity,Features);
					Ribbon->AddPoint(Section.RightEdgeCm,Level,Velocity,Features);
					if (K>0) Ribbon->AddQuad(N-2,N-1,N,N+1);
				}
				auto& P=Request.Points.AddDefaulted_GetRef();
				P.Position=FVector(Section.CenterCm,Section.WaterLevelCm);
				P.WidthScale=float(100.*Section.WidthMeters/Def->Profile.Width);
				P.DepthScale=float(100.*Section.DepthMeters/Def->Profile.Depth);
			}
		}
	}
	if (Settings.bGenerateWaterGeometry)
	{
		CSV_SCOPED_TIMING_STAT(PWGPublication, StageLakes);
		for (int32 Y=0; Y<Grid.CellsPerRegion; ++Y)
		for (int32 X=0; X<Grid.CellsPerRegion; ++X)
		{
			FPWGBasinCell Cell;
			FPWGBasin Basin;
			if (!Grid.ReadBasinCell(X,Y,Cell) || Cell.BasinIndex==INDEX_NONE || Cell.DepthMeters<=0 ||
				!Grid.ReadBasin(Cell.BasinIndex,Basin) || Basin.LakeId.IsNone()) continue;
			const auto* Lake=HydrologyLibrary->FindWaterDefinition(Basin.LakeId);
			if (!Lake) return Fail(TEXT("Unresolved lake definition."));
			VertexCount+=4;
			if (VertexCount>Settings.MaxWaterVertices) return Fail(TEXT("Water geometry exceeds the vertex budget."));
			FVector2D XY;
			FPWGHydrologySample Sample;
			if (!Grid.ReadGridNode(X,Y,XY,Sample)) return Fail(TEXT("Missing lake grid node."));
			// The basin membership sample lies at the center of its footprint.
			XY-=FVector2D(Grid.SpacingCm*.5,Grid.SpacingCm*.5);
			auto& Mesh=SectionFor(*Lake);
			const int32 N=Mesh.Vertices.Num();
			const double Level=Grid.SeaLevelCm+100.*Basin.SpillElevationMeters;
			Mesh.AddPoint(XY,Level);
			Mesh.AddPoint(XY+FVector2D(Grid.SpacingCm,0),Level);
			Mesh.AddPoint(XY+FVector2D(0,Grid.SpacingCm),Level);
			Mesh.AddPoint(XY+FVector2D(Grid.SpacingCm,Grid.SpacingCm),Level);
			Mesh.AddQuad(N,N+1,N+2,N+3);
		}
	}
	TArray<FPWGModifierRecord> Shores;
	if (!BuildShoreMasks(Grid,*HydrologyLibrary,&Shores,*Queries))
		return Fail(TEXT("Could not stage shore masks within the configured bank span budget or water query patch budget."));
	if (!ModifierRegistry->ReplaceProceduralCarves(RiverProviderId,Requests,
		100.*Settings.MaximumCarveMeters,ApproveReviews,RiverCarvingError,&RiverBanks)) return false;
	Queries->Build();
	WaterQueryIndex=MoveTemp(Queries);
	ModifierRegistry->ReplaceShoreMasks(MoveTemp(Shores));
	if (!RiverWaterMesh && !Water.IsEmpty())
	{
		RiverWaterMesh=NewObject<UProceduralMeshComponent>(this,NAME_None,RF_Transient);
		RiverWaterMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		RiverWaterMesh->SetCanEverAffectNavigation(false);
		RiverWaterMesh->SetCastShadow(false);
		RiverWaterMesh->RegisterComponent();
	}
	if (RiverWaterMesh)
	{
		CSV_SCOPED_TIMING_STAT(PWGPublication, WaterMesh);
		RiverWaterMesh->ClearAllMeshSections();
		RiverWaterMesh->EmptyOverrideMaterials();
		for (int32 I=0; I<Water.Num(); ++I)
		{
			auto& Mesh=Water[I];
			for (auto& N : Mesh.Normals) N=N.GetSafeNormal(UE_DOUBLE_SMALL_NUMBER,FVector::UpVector);
			RiverWaterMesh->CreateMeshSection(I,Mesh.Vertices,Mesh.Indices,Mesh.Normals,Mesh.UVs,Mesh.VelocityMetersPerSecond,Mesh.FeatureWeights,{},{},{},false);
			RiverWaterMesh->SetMaterial(I, Mesh.Appearance ? Mesh.Appearance->CreateSurfaceMaterial(RiverWaterMesh) : nullptr);
		}
	}
	return true;
}
