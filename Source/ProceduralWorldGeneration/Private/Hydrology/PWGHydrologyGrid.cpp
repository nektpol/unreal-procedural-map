// Developed by Neko Creative Technologies
#include "Hydrology/PWGHydrologyGrid.h"
#include "Hydrology/PWGDrainage.h"
#include "Hydrology/PWGBasins.h"
#include "Hydrology/PWGRiverNetwork.h"
#include "Hydrology/PWGRiverPaths.h"
#include "Hydrology/PWGHydrologyLibrary.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Biomes/PWGBiomeSampler.h"
#include "Async/Async.h"
#include "Misc/Crc.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/NameAsStringProxyArchive.h"

struct FPWGRegionJob
{
	FPWGHydrologyLayout Layout;
	TAtomic<bool> Cancel{false};
	TAtomic<EPWGGridState> State{EPWGGridState::Pending};
	TArray<FPWGHydrologySample> Nodes;
	TArray<FPWGDrainageCell> Flow;
	FPWGDrainageSummary Summary;
	FPWGBasinResult Basins;
	FPWGRiverNetwork Network;
	FPWGRiverPaths Paths;
	int64 Reservation = 0;
	TArray<uint8> Key;
	int32 Clients=0;

	int64 Bytes() const
	{
		if (State.Load()==EPWGGridState::Pending) return Reservation;
		return Nodes.GetAllocatedSize()+Flow.GetAllocatedSize()+Basins.Cells.GetAllocatedSize()+
			Basins.Basins.GetAllocatedSize()+Network.Segments.GetAllocatedSize()+Paths.Pieces.GetAllocatedSize();
	}
};

namespace
{
	// Compare complete value snapshots rather than asset addresses or rounded text.
	// Surface edits, road modifiers, streaming state and cache limits are not sampling inputs.
	TArray<uint8> SnapshotKey(FPWGHydrologyLayout Layout, FIntPoint First, FPWGBiomePreview& Source,
		FNoiseMapGenerationParameters& Noise, FPWGClimateSettings& Climate, FPWGDrainage& Routing,
		FPWGBasinSolver& Solver, FPWGRiverSolver& Rivers, FPWGRiverPaths& Paths, int32 SeedOffset)
	{
		TArray<uint8> Key;
		FMemoryWriter Writer(Key);
		FNameAsStringProxyArchive Names(Writer);
		FArchive& Ar=Names;
		Ar << First << Layout.Cells << Layout.RegionStride << Layout.SpacingCm << SeedOffset;
		Ar << Source.MapSize << Source.CellCm << Source.HeightMultiplier << Source.WaterLevel << Source.bRegional;
		FNoiseMapGenerationParameters::StaticStruct()->SerializeBin(Ar,&Noise);
		FPWGClimateSettings::StaticStruct()->SerializeBin(Ar,&Climate);
		FRichCurve::StaticStruct()->SerializeBin(Ar,&Source.HeightCurve);
		int32 RuleCount=Source.Biomes.GetRules().Num();
		Ar << RuleCount;
		for (auto Rule : Source.Biomes.GetRules()) FPWGBiomeRule::StaticStruct()->SerializeBin(Ar,&Rule);
		Ar << Routing.Enabled << Routing.Diagonals << Routing.RouteFlats << Routing.Influence
			<< Routing.Yield << Routing.Density << Routing.MinArea;
		int32 LakeCount=Solver.Profiles.Num(), RiverCount=Rivers.Profiles.Num();
		Ar << Solver.Enabled << Solver.AllowClosed << Solver.MinArea << Solver.MinDepth << LakeCount;
		for (auto& P : Solver.Profiles) Ar << P.Id << P.Elevation << P.MaxDepth << P.Outlets;
		Ar << Rivers.Enabled << Rivers.MinimumLength << Rivers.FullFlow << RiverCount;
		for (auto& P : Rivers.Profiles) Ar << P.Id << P.Minimum;
		Paths.WriteKey(Ar);
		return Key;
	}

	FPWGHydrologyLayout LayoutFor(const APWGTerrainManager& M)
	{
		auto* G = M.HydrologyLibrary ? M.HydrologyLibrary->Generation.Get() : nullptr;
		if (!G) return {};
		return {G->CellsPerRegion, G->SampleSpacingMeters * 100.0, G->CacheBudgetMiB};
	}
}

bool FPWGHydrologyLayout::Expand(FIntPoint Center, int32 Rings, FIntPoint& First)
{
	First=FIntPoint::ZeroValue;
	if (Cells<1 || Rings<0 || RegionStride!=0) return false;
	const int64 Width=int64(Cells)*(2LL*Rings+1);
	// Leave room for a one-cell halo and the adjacent region at exits.
	if (Width>MAX_int32 || int64(Center.X)-Rings<=MIN_int32 || int64(Center.Y)-Rings<=MIN_int32 ||
		int64(Center.X)+Rings>=MAX_int32 || int64(Center.Y)+Rings>=MAX_int32) return false;
	FPWGHydrologyLayout Expanded{int32(Width),SpacingCm,BudgetMiB,Cells};
	if (!Expanded.Bytes()) return false;
	First=Center-FIntPoint(Rings,Rings);
	*this=Expanded;
	return true;
}

bool UPWGHydrologyGrid::RegionToGridCell(FIntPoint RegionCoord, FIntPoint LocalCell, FIntPoint& GridCell) const
{
	GridCell=FIntPoint::ZeroValue;
	if (!Job || LocalCell.X<0 || LocalCell.Y<0 || LocalCell.X>=RegionStride || LocalCell.Y>=RegionStride) return false;
	const int64 X=(int64(RegionCoord.X)-Region.X)*RegionStride+LocalCell.X;
	const int64 Y=(int64(RegionCoord.Y)-Region.Y)*RegionStride+LocalCell.Y;
	if (X<0 || Y<0 || X>=CellsPerRegion || Y>=CellsPerRegion) return false;
	GridCell=FIntPoint(int32(X),int32(Y));
	return true;
}

bool UPWGHydrologyGrid::GridToRegionCell(FIntPoint GridCell, FIntPoint& RegionCoord, FIntPoint& LocalCell) const
{
	RegionCoord=LocalCell=FIntPoint::ZeroValue;
	if (!Job || GridCell.X< -1 || GridCell.Y< -1 || GridCell.X>CellsPerRegion || GridCell.Y>CellsPerRegion) return false;
	const FIntPoint Offset(GridCell.X<0 ? -1 : GridCell.X/RegionStride,GridCell.Y<0 ? -1 : GridCell.Y/RegionStride);
	RegionCoord=Region+Offset;
	LocalCell=GridCell-Offset*RegionStride;
	return true;
}

int64 FPWGHydrologyLayout::Bytes() const
{
	if (Cells < 1 || !FMath::IsFinite(SpacingCm) || SpacingCm <= 0 || BudgetMiB < 1) return 0;
	const int64 Side = int64(Cells)+1;
	if (Side*Side > MAX_int32 / int64(sizeof(FPWGHydrologySample))) return 0;
	const int64 Size = Side*Side*int64(sizeof(FPWGHydrologySample));
	return Size <= int64(BudgetMiB)*1024*1024 ? Size : 0;
}

bool FPWGHydrologyLayout::Locate(FVector2D XY, FIntPoint& Out) const
{
	Out = FIntPoint::ZeroValue;
	if (!Bytes() || XY.ContainsNaN()) return false;
	const auto Q = XY / ((RegionStride ? RegionStride : Cells) * SpacingCm);
	if (Q.ContainsNaN() || Q.GetAbsMax() > MAX_int32-1.) return false;
	Out = FIntPoint(FMath::FloorToInt(Q.X), FMath::FloorToInt(Q.Y));
	// Correct roundoff at an exact boundary using the same lattice as Position.
	const int32 Stride=RegionStride ? RegionStride : Cells;
	const auto Lo = Position(Out,0,0), Hi = Position(Out,Stride,Stride);
	Out.X += XY.X < Lo.X ? -1 : (XY.X >= Hi.X ? 1 : 0);
	Out.Y += XY.Y < Lo.Y ? -1 : (XY.Y >= Hi.Y ? 1 : 0);
	return true;
}

FVector2D FPWGHydrologyLayout::Position(FIntPoint Region, int32 X, int32 Y) const
{
	const int32 Stride=RegionStride ? RegionStride : Cells;
	return FVector2D((int64(Region.X)*Stride+X)*SpacingCm, (int64(Region.Y)*Stride+Y)*SpacingCm);
}

bool FPWGHydrologyLayout::Sample(const FPWGBiomePreview& Source, FVector2D XY, FPWGHydrologySample& Out) const
{
	Out = {};
	if (XY.ContainsNaN() || !Source.Terrain.IsValid() || Source.MapSize < 2 ||
		!FMath::IsFinite(Source.CellCm) || Source.CellCm <= 0 ||
		XY.GetAbsMax()/Source.CellCm + Source.MapSize >= MAX_int32-1.) return false;
	const auto S = Source.Sample(XY);
	if (!FMath::IsFinite(S.AltitudeMetres) || !FMath::IsFinite(S.Temperature) ||
		!FMath::IsFinite(S.Precipitation) || !FMath::IsFinite(S.Moisture)) return false;
	Out.AltitudeMeters = S.AltitudeMetres;
	Out.Temperature = S.Temperature;
	Out.Precipitation = S.Precipitation;
	Out.Moisture = S.Moisture;
	return true;
}

bool FPWGHydrologyLayout::Build(const FPWGBiomePreview& Source, FIntPoint Region,
	TArray<FPWGHydrologySample>& Out, const TAtomic<bool>* Cancel) const
{
	Out.Reset();
	if (!Bytes() || (Cancel && Cancel->Load())) return false;
	TArray<FPWGHydrologySample> Data;
	Data.Reserve((Cells+1)*(Cells+1));
	for (int32 Y=0; Y<=Cells; ++Y)
	{
		if (Cancel && Cancel->Load()) return false;
		for (int32 X=0; X<=Cells; ++X)
			if (!Sample(Source,Position(Region,X,Y),Data.AddDefaulted_GetRef())) return false;
	}
	Out = MoveTemp(Data);
	return true;
}

bool APWGTerrainManager::LocateHydrologyRegion(FVector2D XY, FIntPoint& Region) const
{
	return LayoutFor(*this).Locate(XY,Region);
}

bool APWGTerrainManager::SampleNaturalHydrology(FVector2D XY, FPWGHydrologySample& Out) const
{
	Out = {};
	const auto Layout = LayoutFor(*this);
	return Layout.Bytes() && Layout.Sample(MakeBiomePreview(),XY,Out);
}

UPWGHydrologyGrid* APWGTerrainManager::RequestHydrologyGrid(FIntPoint Region, FString& Error)
{
	return RequestHydrologyWindow(Region,0,Error);
}

UPWGHydrologyGrid* APWGTerrainManager::RequestConnectedHydrologyGrid(FIntPoint CenterRegion, FString& Error)
{
	const auto* G=HydrologyLibrary ? HydrologyLibrary->Generation.Get() : nullptr;
	return RequestHydrologyWindow(CenterRegion,G ? G->PrefetchRings : 0,Error);
}

void APWGTerrainManager::ClearHydrologyCache()
{
	check(IsInGameThread());
	HydrologyCache.Reset();
	ClearTravelIndexCache();
}

UPWGHydrologyGrid* APWGTerrainManager::RequestHydrologyWindow(FIntPoint Center, int32 Rings, FString& Error,bool* Retry)
{
	check(IsInGameThread());
	Error.Reset();
	if (Retry) *Retry=false;
	auto Layout=LayoutFor(*this);
	FIntPoint Region;
	const int64 Size=Layout.Expand(Center,Rings,Region) ? Layout.Bytes() : 0;
	if (!Size)
	{
		Error = TEXT("Missing generation settings or invalid grid dimensions, spacing or memory budget.");
		return nullptr;
	}
	FPWGDrainage Routing;
	if (!Routing.Capture(HydrologyLibrary->Drainage))
	{
		Error = TEXT("Invalid runoff or channel settings.");
		return nullptr;
	}
	FPWGBasinSolver Solver;
	if (!Solver.Capture(*HydrologyLibrary))
	{
		Error = TEXT("Invalid basin thresholds or lake definitions.");
		return nullptr;
	}
	FPWGRiverSolver Rivers;
	if (!Rivers.Capture(*HydrologyLibrary))
	{
		Error = TEXT("Invalid river network settings or flow profiles. Include a river at zero flow.");
		return nullptr;
	}
	FPWGRiverPaths Paths;
	if (!Paths.Capture(*HydrologyLibrary,ModifierLibrary.Get(),ChunkGenerationParameters.NoiseGenerationParameters.Seed,Error))
		return nullptr;
	const int64 Required = Size + Routing.ExtraBytes(Layout.Cells) + Solver.ExtraBytes(Layout.Cells) + Rivers.ExtraBytes(Layout.Cells)
		+ (Paths.Enabled ? FPWGRiverPaths::ExtraBytes(Layout.Cells) : 0);
	auto Source=MakeBiomePreview();
	FPWGHydrologySample Probe;
	if (!Layout.Sample(Source,Layout.Position(Region,-1,-1),Probe) ||
		!Layout.Sample(Source,Layout.Position(Region,Layout.Cells,Layout.Cells),Probe))
	{
		Error=TEXT("Invalid natural terrain settings or region outside supported terrain coordinates.");
		return nullptr;
	}
	const auto* Settings=HydrologyLibrary->Generation.Get();
	const int32 Limit=Settings->MaxCachedGrids;
	if (Limit<0 || Settings->MaxConcurrentRegions<1)
	{
		Error=TEXT("Invalid hydrology cache or concurrency limit.");
		return nullptr;
	}
	auto Key=SnapshotKey(Layout,Region,Source,ChunkGenerationParameters.NoiseGenerationParameters,
			Climate,Routing,Solver,Rivers,Paths,Settings->SeedOffset);
	auto Handle=[&](const TSharedPtr<FPWGRegionJob,ESPMode::ThreadSafe>& Work, bool Hit)
	{
		auto* Grid=NewObject<UPWGHydrologyGrid>(GetTransientPackage(),NAME_None,RF_Transient);
		Grid->Region=Region;
		Grid->CellsPerRegion=Layout.Cells;
		Grid->RegionStride=Layout.RegionStride;
		Grid->SpacingCm=Layout.SpacingCm;
		Grid->SeaLevelCm=Source.WaterLevel;
		Grid->bCacheHit=Hit;
		Grid->Job=Work;
		++Work->Clients;
		return Grid;
	};
	HydrologyCache.RemoveAll([](const auto& Entry)
	{
		return Entry->Cancel.Load() || Entry->State.Load()==EPWGGridState::Failed;
	});
	while (HydrologyCache.Num()>Limit) HydrologyCache.RemoveAt(0);
	const int64 Budget=int64(Layout.BudgetMiB)*1024*1024;
	int64 Reserved=0;
	int32 Pending=0;
	for (auto It=HydrologyJobs.CreateIterator(); It; ++It)
	{
		auto Existing=It->Pin();
		if (!Existing) { It.RemoveCurrent(); continue; }
		if (Existing->State.Load()==EPWGGridState::Pending) ++Pending;
		Reserved+=Existing->Bytes();
	}
	if (Reserved<=Budget)
	{
		const int32 Index=HydrologyCache.IndexOfByPredicate([&](const auto& Entry){return Entry->Key==Key;});
		if (Index!=INDEX_NONE)
		{
			auto Match=HydrologyCache[Index];
			HydrologyCache.RemoveAt(Index);
			HydrologyCache.Add(Match);
			return Handle(Match,true);
		}
	}
	if (Pending>=Settings->MaxConcurrentRegions)
	{
		if (Retry) *Retry=true;
		Error=TEXT("Region concurrency limit reached. Retry after a pending job completes.");
		return nullptr;
	}
	// Release only unpinned completed snapshots under memory pressure.
	for (int32 I=0; I<HydrologyCache.Num() && Reserved+Required>Budget; )
	{
		const auto& Entry=HydrologyCache[I];
		if (Entry->Clients || Entry->State.Load()==EPWGGridState::Pending) { ++I; continue; }
		Reserved-=Entry->Bytes();
		HydrologyCache.RemoveAt(I);
	}
	if (Reserved+Required>Budget)
	{
		if (Retry) *Retry=Required<=Budget;
		Error=TEXT("Region sample budget exhausted. Release unused grids, reduce rings or increase the cache budget.");
		return nullptr;
	}
	auto WorkItem=MakeShared<FPWGRegionJob,ESPMode::ThreadSafe>();
	WorkItem->Layout=Layout;
	WorkItem->Paths=MoveTemp(Paths);
	WorkItem->Reservation=Required;
	WorkItem->Key=MoveTemp(Key);
	HydrologyJobs.Add(WorkItem);
	if (Limit>0)
	{
		if (HydrologyCache.Num()==Limit) HydrologyCache.RemoveAt(0);
		HydrologyCache.Add(WorkItem);
	}
	auto* Grid=Handle(WorkItem,false);
	Async(EAsyncExecution::ThreadPool,[Work=Grid->Job, Source=MoveTemp(Source), Region, Routing, Solver=MoveTemp(Solver), Rivers=MoveTemp(Rivers)]()
	{
		const bool Ok = Work->Layout.Build(Source,Region,Work->Nodes,&Work->Cancel) &&
			Routing.Build(Work->Layout,Source,Region,Work->Nodes,Work->Flow,Solver,Work->Basins,Work->Summary,Work->Cancel) &&
			Rivers.Solve(Work->Layout.Cells,Work->Layout.SpacingCm*.01,Work->Basins,Work->Network,Work->Cancel) &&
			Work->Paths.Build(Work->Network,Work->Layout,Region,Work->Cancel);
		Work->State.Store(Ok ? EPWGGridState::Ready : EPWGGridState::Failed);
	});
	return Grid;
}

bool APWGTerrainManager::IsCurrentCarvingGrid(const UPWGHydrologyGrid& Grid,FIntPoint Center) const
{
	return Grid.Job && Grid.Job->Key==HydrologyWindowKey(Center);
}

TArray<uint8> APWGTerrainManager::HydrologyWindowKey(FIntPoint Center) const
{
	if (!HydrologyLibrary || !HydrologyLibrary->Generation || !HydrologyLibrary->Drainage) return {};
	const auto* G=HydrologyLibrary->Generation.Get();
	auto Layout=LayoutFor(*this);
	FIntPoint Region;
	FPWGDrainage Routing;
	FPWGBasinSolver Solver;
	FPWGRiverSolver Rivers;
	FPWGRiverPaths Paths;
	FString Error;
	auto Noise=ChunkGenerationParameters.NoiseGenerationParameters;
	auto ClimateCopy=Climate;
	if (!Layout.Expand(Center,G->PrefetchRings,Region) ||
		!Routing.Capture(HydrologyLibrary->Drainage) || !Solver.Capture(*HydrologyLibrary) ||
		!Rivers.Capture(*HydrologyLibrary) || !Paths.Capture(*HydrologyLibrary,ModifierLibrary.Get(),Noise.Seed,Error) ||
		!Paths.Enabled) return {};
	auto Source=MakeBiomePreview();
	return SnapshotKey(Layout,Region,Source,Noise,ClimateCopy,Routing,Solver,Rivers,Paths,G->SeedOffset);
}

int64 UPWGHydrologyGrid::GridSignature() const
{
	return Job ? int64(FCrc::MemCrc32(Job->Key.GetData(),Job->Key.Num())) : 0;
}

FGuid UPWGHydrologyGrid::GetRiverLinkId(int32 Index) const
{
	FPWGRiverSegment Edge;
	if (!ReadRiverSegment(Index,Edge)) return {};
	const int64 X=int64(Region.X)*RegionStride+Edge.FromCell.X;
	const int64 Y=int64(Region.Y)*RegionStride+Edge.FromCell.Y;
	return FGuid::NewDeterministicGuid(FString::Printf(TEXT("PWG.River/%lld/%lld"),X,Y));
}

EPWGGridState UPWGHydrologyGrid::GetGridState() const
{
	return Job ? Job->State.Load() : EPWGGridState::Cancelled;
}

bool UPWGHydrologyGrid::ReadDrainageCell(int32 X, int32 Y, FPWGDrainageCell& Cell) const
{
	Cell = {};
	if (GetGridState()!=EPWGGridState::Ready || Job->Flow.IsEmpty() ||
		X<0 || Y<0 || X>=CellsPerRegion || Y>=CellsPerRegion) return false;
	Cell = Job->Flow[Y*CellsPerRegion+X];
	return true;
}

bool UPWGHydrologyGrid::GetDrainageSummary(FPWGDrainageSummary& Summary) const
{
	Summary = {};
	if (GetGridState()!=EPWGGridState::Ready || Job->Flow.IsEmpty()) return false;
	Summary = Job->Summary;
	return true;
}

bool UPWGHydrologyGrid::ReadBasinCell(int32 X, int32 Y, FPWGBasinCell& Cell) const
{
	Cell = {};
	if (GetGridState()!=EPWGGridState::Ready || Job->Basins.Cells.IsEmpty() ||
		X<0 || Y<0 || X>=CellsPerRegion || Y>=CellsPerRegion) return false;
	Cell = Job->Basins.Cells[Y*CellsPerRegion+X];
	return true;
}

bool UPWGHydrologyGrid::ReadBasin(int32 Index, FPWGBasin& Basin) const
{
	Basin = {};
	if (GetGridState()!=EPWGGridState::Ready || !Job->Basins.Basins.IsValidIndex(Index)) return false;
	Basin = Job->Basins.Basins[Index];
	return true;
}

bool UPWGHydrologyGrid::GetBasinSummary(int32& BasinCount, int32& LakeCount, FPWGDrainageSummary& ResolvedFlow) const
{
	BasinCount = LakeCount = 0;
	ResolvedFlow = {};
	if (GetGridState()!=EPWGGridState::Ready || Job->Basins.Cells.IsEmpty()) return false;
	BasinCount = Job->Basins.Basins.Num();
	LakeCount = Job->Basins.Lakes;
	ResolvedFlow = Job->Basins.Summary;
	return true;
}

bool UPWGHydrologyGrid::GetRiverNetworkSummary(FPWGRiverNetworkSummary& Summary) const
{
	Summary={};
	if (GetGridState()!=EPWGGridState::Ready || !Job->Network.Available) return false;
	Summary=Job->Network.Summary;
	return true;
}

bool UPWGHydrologyGrid::ReadRiverSegment(int32 Index, FPWGRiverSegment& Segment) const
{
	Segment={};
	if (GetGridState()!=EPWGGridState::Ready || !Job->Network.Segments.IsValidIndex(Index)) return false;
	Segment=Job->Network.Segments[Index];
	return true;
}

int32 UPWGHydrologyGrid::FindRiverSegment(int32 X, int32 Y) const
{
	if (GetGridState()!=EPWGGridState::Ready || X<0 || Y<0 || X>=CellsPerRegion || Y>=CellsPerRegion) return INDEX_NONE;
	const auto& Segments=Job->Network.Segments;
	int32 First=0, Last=Segments.Num();
	while (First<Last)
	{
		const int32 Mid=First+(Last-First)/2;
		const auto& P=Segments[Mid].FromCell;
		if (P.Y<Y || (P.Y==Y && P.X<X)) First=Mid+1;
		else Last=Mid;
	}
	return Segments.IsValidIndex(First) && Segments[First].FromCell==FIntPoint(X,Y) ? First : INDEX_NONE;
}

bool UPWGHydrologyGrid::GetRiverPathInfo(int32 Index,double& LengthMeters,int32& Intervals) const
{
	LengthMeters=0;
	Intervals=0;
	if (GetGridState()!=EPWGGridState::Ready || !Job->Paths.Pieces.IsValidIndex(Index)) return false;
	const auto& P=Job->Paths.Pieces[Index];
	LengthMeters=P.Length;
	Intervals=P.Intervals;
	return true;
}

bool UPWGHydrologyGrid::SampleRiverSection(int32 Index,double T,FPWGRiverSection& Section) const
{
	Section={};
	FPWGRiverSegment Edge;
	FPWGBasinCell From,To;
	if (!ReadRiverSegment(Index,Edge) || !ReadBasinCell(Edge.FromCell.X,Edge.FromCell.Y,From) ||
		!Job->Paths.Sample(Index,T,Section)) return false;
	if (!ReadBasinCell(Edge.ToCell.X,Edge.ToCell.Y,To)) To=From;
	const auto& Paths=Job->Paths;
	const auto& Piece=Paths.Pieces[Index];
	const double Drop=From.SurfaceElevationMeters-To.SurfaceElevationMeters;
	const double Grade=Drop/Piece.Length;
	double LevelT=T;
	Section.RapidIntensity=FMath::Clamp((Grade-Paths.RapidStart)/(Paths.RapidFull-Paths.RapidStart),0.,1.);
	if (Paths.AllowFalls && Drop>=Paths.FallDrop && Grade>=Paths.FallGrade)
	{
		// Put the lip and toe on rendered sections. Preserve both endpoint datums.
		const int32 N=Piece.Intervals;
		const int32 LipIndex=N/2;
		const double Lip=double(LipIndex)/N;
		const int32 FaceSteps=FMath::Clamp(FMath::CeilToInt(FMath::Min(1.,Paths.FaceMeters/Piece.Length)*N),1,N-LipIndex);
		const double Toe=double(LipIndex+FaceSteps)/N;
		if (T>Lip) LevelT=FMath::Lerp(Lip,1.,FMath::Clamp((T-Lip)/(Toe-Lip),0.,1.));
		const double FaceDistance=FMath::Max3(Lip-T,T-Toe,0.);
		Section.WaterfallIntensity=FMath::Clamp(1.-FaceDistance*N,0.,1.);
	}
	if (Paths.MixMeters>0)
	{
		const bool StartsAtJoin=Edge.UpstreamCount>1;
		const bool EndsAtJoin=Piece.Next!=INDEX_NONE && Job->Network.Segments[Piece.Next].UpstreamCount>1;
		const double StartMix=StartsAtJoin ? 1.-T*Piece.Length/Paths.MixMeters : 0.;
		const double EndMix=EndsAtJoin ? 1.-(1.-T)*Piece.Length/Paths.MixMeters : 0.;
		Section.ConfluenceIntensity=FMath::Clamp(FMath::Max(StartMix,EndMix),0.,1.);
	}
	Section.WaterLevelCm=SeaLevelCm+100.*FMath::Lerp(double(From.SurfaceElevationMeters),
		double(To.SurfaceElevationMeters),LevelT);
	return true;
}

bool UPWGHydrologyGrid::SampleRiverOffset(int32 Index,double T,double OffsetMeters,FVector2D& WorldCm,
	double& BedDepthMeters,double& BankWeight) const
{
	WorldCm=FVector2D::ZeroVector;
	BedDepthMeters=BankWeight=0;
	return GetGridState()==EPWGGridState::Ready &&
		Job->Paths.Offset(Index,T,OffsetMeters,WorldCm,BedDepthMeters,BankWeight);
}

void UPWGHydrologyGrid::CancelGrid()
{
	if (Job && --Job->Clients==0 && Job->State.Load()==EPWGGridState::Pending) Job->Cancel.Store(true);
	Job.Reset();
}

void UPWGHydrologyGrid::BeginDestroy()
{
	CancelGrid();
	Super::BeginDestroy();
}

bool UPWGHydrologyGrid::ReadGridNode(int32 X, int32 Y, FVector2D& WorldCm, FPWGHydrologySample& Out) const
{
	WorldCm = FVector2D::ZeroVector;
	Out = {};
	if (GetGridState()!=EPWGGridState::Ready || X<0 || Y<0 || X>CellsPerRegion || Y>CellsPerRegion) return false;
	WorldCm = Job->Layout.Position(Region,X,Y);
	Out = Job->Nodes[Y*(CellsPerRegion+1)+X];
	return true;
}

bool UPWGHydrologyGrid::SampleGrid(FVector2D XY, FPWGHydrologySample& Out) const
{
	Out = {};
	if (GetGridState()!=EPWGGridState::Ready || XY.ContainsNaN()) return false;
	const auto Lo = Job->Layout.Position(Region,0,0);
	const auto Hi = Job->Layout.Position(Region,CellsPerRegion,CellsPerRegion);
	if (XY.X < Lo.X || XY.Y < Lo.Y || XY.X > Hi.X || XY.Y > Hi.Y) return false;
	const auto Local = (XY-Lo)/SpacingCm;
	const int32 X = FMath::Min(FMath::FloorToInt(Local.X),CellsPerRegion-1);
	const int32 Y = FMath::Min(FMath::FloorToInt(Local.Y),CellsPerRegion-1);
	const int32 Pitch = CellsPerRegion+1;
	const auto* N = Job->Nodes.GetData()+Y*Pitch+X;
	auto Blend = [&](float FPWGHydrologySample::* Field)
	{
		return FMath::BiLerp(N[0].*Field,N[1].*Field,N[Pitch].*Field,N[Pitch+1].*Field,
			FMath::Clamp(float(Local.X-X),0.f,1.f), FMath::Clamp(float(Local.Y-Y),0.f,1.f));
	};
	Out.AltitudeMeters = Blend(&FPWGHydrologySample::AltitudeMeters);
	Out.Temperature = Blend(&FPWGHydrologySample::Temperature);
	Out.Precipitation = Blend(&FPWGHydrologySample::Precipitation);
	Out.Moisture = Blend(&FPWGHydrologySample::Moisture);
	return true;
}
