// Developed by Neko Creative Technologies
#pragma once
#include "CoreMinimal.h"
#include "PWGHydrologyGrid.generated.h"

struct FPWGBiomePreview;
struct FPWGRegionJob;

UENUM(BlueprintType)
enum class EPWGGridState : uint8 { Pending, Ready, Failed, Cancelled, Stale };

/** Natural terrain before modifiers. Altitude is relative to the global sea reference. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGHydrologySample
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	float AltitudeMeters = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	float Temperature = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	float Precipitation = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	float Moisture = 0;
};

UENUM(BlueprintType)
enum class EPWGFlowPath : uint8 { Internal, RegionExit, Sink };

/** Cell address is the lower XY sample. Catchment and runoff include the cell itself. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGDrainageCell
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FIntPoint DownstreamStep = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FIntPoint WatershedOutlet = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	EPWGFlowPath Path = EPWGFlowPath::Sink;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	float DownhillGrade = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 ContributingCells = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double CatchmentKm2 = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double RunoffKm2 = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	bool bPotentialChannel = false;
};

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGDrainageSummary
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 SinkCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 ExitCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 PotentialChannelCells = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double GeneratedRunoffKm2 = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double ExitRunoffKm2 = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double SinkRunoffKm2 = 0;
};

/** Connected depression at its natural overflow elevation. Coordinates are local cell indices. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGBasin
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FIntPoint SpillFrom = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FIntPoint SpillTo = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FIntPoint DeepestCell = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	float SpillElevationMeters = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	float MaxDepthMeters = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double AreaM2 = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double CapacityM3 = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FName LakeId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	bool bClosed = false;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	bool bTouchesBoundary = false;
};

/** Sea-connected cells and dry cells have no basin index. Flow follows the filled surface. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGBasinCell
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 BasinIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	float SurfaceElevationMeters = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	float DepthMeters = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	bool bSeaConnected = false;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FPWGDrainageCell Flow;
};

UENUM(BlueprintType)
enum class EPWGRiverEnd : uint8 { ContinueDownstream, Lake, Sea, RegionExit };

/** One directed channel step. Pair FromCell with the region for a stable spatial key. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGRiverSegment
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FIntPoint FromCell = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FIntPoint ToCell = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 DownstreamIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 UpstreamCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 OutletBasinIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 MouthBasinIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	EPWGRiverEnd EndType = EPWGRiverEnd::ContinueDownstream;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FName RiverId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	float NormalizedFlow = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double RunoffKm2 = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double DistanceToMouthMeters = 0;
};

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGRiverNetworkSummary
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 SegmentCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 SourceCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 ConfluenceCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 LakeOutletCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 LakeMouthCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 SeaMouthCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 RegionExitCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double TotalLengthMeters = 0;
};

/** Plan view only. XY is world cm. Dimensions are meters. Positive lateral offsets follow Right. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGRiverSection
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FVector2D CenterCm = FVector2D::ZeroVector;

	/** World-space Z shared by water rendering and crossing queries. */
	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double WaterLevelCm = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	float RapidIntensity = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	float WaterfallIntensity = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	float ConfluenceIntensity = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FVector2D Tangent = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FVector2D Right = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FVector2D LeftEdgeCm = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FVector2D RightEdgeCm = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FVector2D LeftBankCm = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FVector2D RightBankCm = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double WidthMeters = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double DepthMeters = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double BankWidthMeters = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double SpeedMetersPerSecond = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FName RiverId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FName ChannelModifierId = NAME_None;
};

/** Value-only grid geometry. Region axes follow positive world X and Y. */
struct PROCEDURALWORLDGENERATION_API FPWGHydrologyLayout
{
	int32 Cells = 0;
	double SpacingCm = 0;
	int32 BudgetMiB = 0;
	int32 RegionStride = 0;

	bool Expand(FIntPoint Center, int32 Rings, FIntPoint& First);

	int64 Bytes() const;
	bool Locate(FVector2D XY, FIntPoint& Out) const;
	FVector2D Position(FIntPoint Region, int32 X, int32 Y) const;
	bool Sample(const FPWGBiomePreview& Source, FVector2D XY, FPWGHydrologySample& Out) const;
	bool Build(const FPWGBiomePreview& Source, FIntPoint Region, TArray<FPWGHydrologySample>& Out,
		const TAtomic<bool>* Cancel = nullptr) const;
};

/** Keep this handle while sampling. Each request captures the manager's settings at dispatch. */
UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGHydrologyGrid : public UObject
{
	GENERATED_BODY()
	friend class APWGTerrainManager;
	int64 GridSignature() const;
	TSharedPtr<FPWGRegionJob, ESPMode::ThreadSafe> Job;
public:
	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FIntPoint Region = FIntPoint::ZeroValue;

	/** Number of cells per original region. Region is the lower corner of the returned grid. */
	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 RegionStride = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	bool bCacheHit = false;

	/** Convert owned region-local coordinates into indices for all grid reads. */
	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	bool RegionToGridCell(FIntPoint RegionCoord, FIntPoint LocalCell, FIntPoint& GridCell) const;

	/** Also accepts the single step outside the grid at a provisional exit. */
	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	bool GridToRegionCell(FIntPoint GridCell, FIntPoint& RegionCoord, FIntPoint& LocalCell) const;

	/** Total grid width including all connected regions. */

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	int32 CellsPerRegion = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double SpacingCm = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	float SeaLevelCm = 0;

	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	EPWGGridState GetGridState() const;

	UFUNCTION(BlueprintCallable, Category="PWG|Hydrology")
	void CancelGrid();

	/** Local sample indices include the shared far edge at CellsPerRegion. */
	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	bool ReadGridNode(int32 X, int32 Y, FVector2D& WorldCm, FPWGHydrologySample& Sample) const;

	/** Bilinear estimate inside this region, including its shared edges. */
	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	bool SampleGrid(FVector2D WorldCm, FPWGHydrologySample& Sample) const;

	/** Read one owned cell. The watershed and accumulation span the entire requested window. */
	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	bool ReadDrainageCell(int32 X, int32 Y, FPWGDrainageCell& Cell) const;

	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	bool GetDrainageSummary(FPWGDrainageSummary& Summary) const;

	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	bool ReadBasinCell(int32 X, int32 Y, FPWGBasinCell& Cell) const;

	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	bool ReadBasin(int32 Index, FPWGBasin& Basin) const;

	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	bool GetBasinSummary(int32& BasinCount, int32& LakeCount, FPWGDrainageSummary& ResolvedFlow) const;

	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	bool GetRiverNetworkSummary(FPWGRiverNetworkSummary& Summary) const;

	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	bool ReadRiverSegment(int32 Index, FPWGRiverSegment& Segment) const;

	/** Returns -1 for cells without an outgoing channel or unavailable results. */
	/** Stable global identity for runtime overrides. Invalid GUID for an unavailable segment. */
	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	FGuid GetRiverLinkId(int32 Index) const;

	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	int32 FindRiverSegment(int32 X, int32 Y) const;

	/** Read a refined segment's approximate arc length and recommended interval count. */
	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	bool GetRiverPathInfo(int32 Index, double& LengthMeters, int32& Intervals) const;

	/** T in [0,1] follows the cubic, from upstream to downstream. */
	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	bool SampleRiverSection(int32 Index, double T, FPWGRiverSection& Section) const;

	/** Relative bed depth and bank influence at a signed offset from the center. */
	UFUNCTION(BlueprintPure, Category="PWG|Hydrology")
	bool SampleRiverOffset(int32 Index, double T, double OffsetMeters, FVector2D& WorldCm,
		double& BedDepthMeters, double& BankWeight) const;

	virtual void BeginDestroy() override;
};
