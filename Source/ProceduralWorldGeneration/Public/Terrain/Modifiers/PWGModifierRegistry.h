// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Terrain/Modifiers/PWGModifierSaveGame.h"
#include "Terrain/Surface/PWGSurfaceBlend.h"
#include "PWGModifierRegistry.generated.h"

class UPWGFoliageDefinition;
class UPWGWaterEnvironment;

UENUM(BlueprintType)
enum class EPWGSiteIssue : uint8
{
	TerrainUnavailable, NoInteriorSamples, InvalidTarget, Slope, HeightRange, Cut, Fill, Underwater,
	InsufficientFall, StationBudget
};

/** Measurements for Flatten operations only. Elevations and distances are world cm.
 * TargetHeight includes HeightOffset. Cut and fill describe the full target plane.
 */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGFoundationPreview
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Foundation")
	int32 SampleCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Foundation")
	double LowestHeight = 0;

	UPROPERTY(BlueprintReadOnly, Category="Foundation")
	double HighestHeight = 0;

	UPROPERTY(BlueprintReadOnly, Category="Foundation")
	double HeightRange = 0;

	UPROPERTY(BlueprintReadOnly, Category="Foundation")
	double MaxSlopeDegrees = 0;

	UPROPERTY(BlueprintReadOnly, Category="Foundation")
	FVector2D SteepestLocation = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Foundation")
	double TargetHeight = 0;

	UPROPERTY(BlueprintReadOnly, Category="Foundation")
	double MaxCut = 0;

	UPROPERTY(BlueprintReadOnly, Category="Foundation")
	double MaxFill = 0;

	UPROPERTY(BlueprintReadOnly, Category="Foundation")
	double WaterLevel = 0;

	UPROPERTY(BlueprintReadOnly, Category="Foundation")
	bool bUnderwater = false;

	UPROPERTY(BlueprintReadOnly, Category="Foundation")
	bool bFullStrength = false;

	UPROPERTY(BlueprintReadOnly, Category="Foundation")
	TArray<EPWGSiteIssue> Issues;
};

/** Longitudinal geometry and optional terrain probes. Positive fall follows authored point order. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGCorridorPreview
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Corridor")
	double LengthXY = 0;

	UPROPERTY(BlueprintReadOnly, Category="Corridor")
	double MaxSlopeDegrees = 0;

	UPROPERTY(BlueprintReadOnly, Category="Corridor")
	int32 SteepestSegment = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="Corridor")
	double MinimumFallPercent = 0;

	UPROPERTY(BlueprintReadOnly, Category="Corridor")
	double MinimumBedFallPercent = 0;

	UPROPERTY(BlueprintReadOnly, Category="Corridor")
	int32 FirstInsufficientFallSegment = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="Corridor")
	int32 Stations = 0;

	UPROPERTY(BlueprintReadOnly, Category="Corridor")
	double MaxCut = 0;

	UPROPERTY(BlueprintReadOnly, Category="Corridor")
	double MaxFill = 0;

	UPROPERTY(BlueprintReadOnly, Category="Corridor")
	double MaxCrossSectionRange = 0;

	UPROPERTY(BlueprintReadOnly, Category="Corridor")
	TArray<EPWGSiteIssue> Issues;
};

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGModifierDecision
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Interaction")
	FGuid ModifierId;

	/** Empty for other operations. Policy also accounts for overlap rules. */
	UPROPERTY(BlueprintReadOnly, Category="Foundation")
	FPWGFoundationPreview Foundation;

	UPROPERTY(BlueprintReadOnly, Category="Corridor")
	FPWGCorridorPreview Corridor;

	UPROPERTY(BlueprintReadOnly, Category="Interaction")
	EPWGModifierOverlap Policy = EPWGModifierOverlap::Reject;

	UPROPERTY(BlueprintReadOnly, Category="Interaction")
	TArray<FGuid> BlockedBy;

	UPROPERTY(BlueprintReadOnly, Category="Interaction")
	TArray<FGuid> ReviewWith;

	/** Contacts inferred conservatively at the tolerance or work limit. */
	UPROPERTY(BlueprintReadOnly, Category="Interaction")
	TArray<FGuid> PossibleContacts;

	UPROPERTY(BlueprintReadOnly, Category="Interaction")
	FString Error;
};

/** Game-thread registry. Successful height edits refresh affected chunks. */
UCLASS(BlueprintType, ClassGroup=(PWG))
class PROCEDURALWORLDGENERATION_API UPWGModifierRegistry : public UActorComponent
{
	GENERATED_BODY()
public:
	/** Check overlaps and Flatten site limits without any edit. For splines pass the prepared Request. */
	UFUNCTION(BlueprintCallable, Category="PWG|Terrain Modifiers")
	FPWGModifierDecision PreviewModifier(const FPWGModifierRequest& Request, bool bUpdate = false) const;

	/** Add only. A successful decision supplies the stable ID. */
	UFUNCTION(BlueprintCallable, Category="PWG|Terrain Modifiers")
	bool RegisterModifier(const FPWGModifierRequest& Request, FPWGModifierDecision& Decision, bool bApproveReview = false);

	/** Replace by ID. Failed replacements leave the old entry and spatial membership intact. */
	UFUNCTION(BlueprintCallable, Category="PWG|Terrain Modifiers")
	bool UpdateModifier(const FPWGModifierRequest& Request, FPWGModifierDecision& Decision, bool bApproveReview = false);

	UFUNCTION(BlueprintCallable, Category="PWG|Terrain Modifiers")
	bool RemoveModifier(FGuid ModifierId);

	/** Persistent entries only, in stable ID order. Requires a configured manager and library. */
	UFUNCTION(BlueprintCallable, Category="PWG|Terrain Modifiers|Persistence")
	FPWGModifierState CaptureModifierState() const;

	/** Replace saved edits atomically. Retained transient contacts may need explicit review. */
	UFUNCTION(BlueprintCallable, Category="PWG|Terrain Modifiers|Persistence")
	FPWGModifierRestoreResult RestoreModifierState(const FPWGModifierState& State,
		bool bKeepTransient = true, bool bApproveTransientReviews = false);

	/** Remove a group in one revision, even outside loaded terrain. */
	UFUNCTION(BlueprintCallable, Category="PWG|Terrain Modifiers|Persistence")
	int32 ClearModifiers(EPWGModifierScope Scope = EPWGModifierScope::Persistent);

	/** Exact committed influences, independent of streamed meshes and future water simulation. */
	UFUNCTION(BlueprintPure, Category="PWG|Terrain Modifiers")
	FPWGEnvironmentMask SampleEnvironmentMask(FVector2D WorldXY) const;

	void CaptureSurfaceMasks(FPWGSurfacePlan& Plan, const FBox2D& Area, int32 Resolution) const;

	/** Test a world-space clump centre against all active footprints, even outside loaded terrain. */
	UFUNCTION(BlueprintPure, Category="PWG|Terrain Modifiers")
	bool IsFoliageSuppressed(FVector2D WorldXY, const UPWGFoliageDefinition* Definition) const;

	/** Remove only entries configured to follow this owner. Invalid owner IDs never match. */
	UFUNCTION(BlueprintCallable, Category="PWG|Terrain Modifiers")
	int32 RemoveModifiersForOwner(FGuid OwnerId);

	UFUNCTION(BlueprintPure, Category="PWG|Terrain Modifiers")
	bool GetModifier(FGuid ModifierId, FPWGModifierRecord& Record) const;

	/** Conservative bounds including blend and foliage margins. Results ordered by layer, priority and ID. */
	UFUNCTION(BlueprintPure, Category="PWG|Terrain Modifiers")
	TArray<FGuid> GetModifiersInArea(FVector2D MinXY, FVector2D MaxXY) const;

	/** Exact point test. IncludeMargins extends the search by the larger of blend and active clearance. */
	UFUNCTION(BlueprintPure, Category="PWG|Terrain Modifiers")
	TArray<FGuid> GetModifiersAtPoint(FVector2D WorldXY, bool bIncludeMargins = false) const;

	UFUNCTION(BlueprintPure, Category="PWG|Terrain Modifiers")
	int32 GetModifierCount() const { return Entries.Num(); }

	UFUNCTION(BlueprintPure, Category="PWG|Terrain Modifiers")
	int64 GetModifierRevision() const { return Revision; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend struct FPWGHeightEdits;
	friend class APWGTerrainManager;
	friend class FPWGProviderTest;
	friend class FPWGFoliageMaskTest;
	bool ReplaceProceduralCarves(FName Provider, TConstArrayView<FPWGModifierRequest> Requests,
		double CutLimitCm, bool ApproveReviews, FString& Error,
		const TMap<FGuid,const UPWGWaterEnvironment*>* RiverBanks = nullptr);
	// A separate spatial index keeps environmental lake and coast footprints out of road contact policy.
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UPWGModifierRegistry> ShoreMasks;
	void ReplaceShoreMasks(TArray<FPWGModifierRecord>&& Records);
	friend struct FPWGFoliageMask;
	struct FEntry
	{
		FPWGModifierRecord Record;
		FBox2D Core;
		FBox2D Bounds;
	};
	const UPWGModifierLibrary* Library() const;
	bool PrepareEntry(const FPWGModifierRequest& Request, FEntry& Entry, FString& Error) const;
	void ApplyBatch(const TArray<FGuid>& RemoveIds, TMap<FGuid,FEntry>&& Additions, bool bReuseUnchanged = false);
	FPWGModifierDecision Evaluate(const FPWGModifierRequest& Request, bool bUpdate, FEntry& Candidate) const;
	bool Commit(const FPWGModifierRequest& Request, bool bUpdate, bool bApprove, FPWGModifierDecision& Decision);
	bool CellsFor(const FBox2D& Box, FIntPoint& Lo, FIntPoint& Hi) const;
	void Index(const FEntry& Entry, bool bAdd);
	void RefreshIndex(const FPWGRegistrySettings& Settings);

	TMap<FGuid,FEntry> Entries;
	TMap<FIntPoint,TSet<FGuid>> Cells;
	TSet<FGuid> Overflow;
	double CellSize = 1.;
	int32 MaxCells = 1;
	int64 Revision = 0;
};
