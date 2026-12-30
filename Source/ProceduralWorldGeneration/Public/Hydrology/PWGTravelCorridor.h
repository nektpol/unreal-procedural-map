// Developed by Neko Creative Technologies
#pragma once
#include "Hydrology/PWGHydrologyGrid.h"
#include "Engine/DataAsset.h"
#include "Terrain/Travel/PWGAuthoredTravel.h"
#include "Terrain/Travel/PWGLocalHandoff.h"
#include "PWGTravelCorridor.generated.h"

UENUM(BlueprintType)
enum class EPWGTravelCoverage : uint8 { Unknown, Dry, Wet };

USTRUCT(BlueprintType)
struct FPWGTravelSpan
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	double StartCm = 0;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	double EndCm = 0;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	EPWGTravelCoverage Coverage = EPWGTravelCoverage::Unknown;
};

USTRUCT(BlueprintType)
struct FPWGTravelGround
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	double DistanceCm = 0;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	FVector PositionCm = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	double SlopeDegrees = 0;
};

/** One linear water triangle intersection along the centerline, in world cm. */
USTRUCT(BlueprintType)
struct FPWGTravelWaterSection
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	FVector2D DistanceCm = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	FVector2D WaterLevelCm = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	FName WaterId;
};

/** Manager-wide limits; shared settings can be assigned as a data asset. */
UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGTravelBudgetProfile : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Admission", meta=(ClampMin="1"))
	int32 MaxPendingRequests = 64;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Admission", meta=(ClampMin="1"))
	int32 MaxActiveRegions = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cache", meta=(ClampMin="0"))
	int32 IndexCacheMiB = 64;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Scheduling", meta=(ClampMin="1"))
	int32 MaxStepsPerTick = 8;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Scheduling", meta=(ClampMin="1"))
	int32 RiverLinksPerStep = 128;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Scheduling", meta=(ClampMin="1"))
	int32 ShoreRowsPerStep = 32;
	/** Soft deadline checked between work units. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Scheduling", meta=(ClampMin="0.01"))
	double TickBudgetMs = 2.;
};

USTRUCT(BlueprintType)
struct FPWGTravelStats
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	int32 PendingRequests = 0;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	int32 ActiveRegions = 0;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	int64 CachedIndexBytes = 0;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	int64 RegionalBuilds = 0;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	int64 CachedIndexHits = 0;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	int64 SharedDeliveries = 0;
};

struct FPWGTravelWork;
USTRUCT(BlueprintType)
struct FPWGTravelSettings
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel", meta=(ClampMin="1", Units="cm"))
	double GroundSpacingCm = 1000;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel", meta=(ClampMin="2"))
	int32 MaxGroundSamples = 1024;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel", meta=(ClampMin="2"))
	int32 MaxRoutePoints = 1024;
	/** Maximum independent regional owners for the complete strip. Over-limit routes retain coverage in their canonical endpoint region. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel", meta=(ClampMin="1"))
	int32 MaxRegionalWindows = 8;
	/** Total water patches that may be examined across all route legs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel", meta=(ClampMin="1"))
	int32 MaxCandidatePatches = 65536;
	/** Maximum authored triangles and connections examined across all route legs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel", meta=(ClampMin="1"))
	int32 MaxAuthoredCandidates = 65536;
};

class APWGTerrainManager;
UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGTravelCorridor : public UObject
{
	GENERATED_BODY()
	friend class APWGTerrainManager;
	friend struct FPWGTravelScheduler;
public:
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	EPWGGridState State = EPWGGridState::Pending;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	FString Diagnostic;
	/** Complete partition in horizontal cm from route start. */
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	TArray<FPWGTravelSpan> Centerline;
	/** Wet means water anywhere across the full width of this flat-ended route leg. */
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	TArray<FPWGTravelSpan> Corridor;
	/** Original terrain before authored modifications or regional river carving. */
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	TArray<FPWGTravelGround> NaturalGround;
	/** Piecewise linear water elevations. Distinct overlapping surfaces may share a route interval. */
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	TArray<FPWGTravelWaterSection> WaterSections;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	FPWGAuthoredTravelResult AuthoredTravel;
	UFUNCTION(BlueprintCallable, Category="PWG|Travel")
	void Cancel();
	/** Explicitly acquire local navigation for a point measured from the submitted start. None selects terrain. */
	UFUNCTION(BlueprintCallable, Category="PWG|Travel")
	UPWGLocalHandoff* RequestLocalHandoff(double DistanceCm, FName SurfaceId, const FPWGLocalNavigationSettings& NavigationSettings, AActor* SourceOwner, FString& Error);
	/** Check the live generation inputs as well as edit notifications. */
	UFUNCTION(BlueprintCallable, Category="PWG|Travel")
	bool IsCurrent();
	/** Submit the same caller-oriented path using the current settings. */
	UFUNCTION(BlueprintCallable, Category="PWG|Travel")
	UPWGTravelCorridor* Refresh(FString& Error);
private:
	bool bCallerReversed = false;
	TArray<FVector2D> Path;
	
	FPWGTravelSettings Settings;
	double HalfWidth = 0;
	TSharedPtr<FPWGTravelWork> Work;
	FIntPoint NextOwner() const;
	void AcceptOwner(APWGTerrainManager& Manager,const struct FPWGWaterQueryIndex& Water);
	void ReadOwner(const struct FPWGWaterQueryIndex& Water);
	void MarkStale();
	void Finish(APWGTerrainManager& Manager);
	void Fail(const FString& Reason);
};
