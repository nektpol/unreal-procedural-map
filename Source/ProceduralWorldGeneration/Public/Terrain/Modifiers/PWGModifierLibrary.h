// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Curves/CurveFloat.h"
#include "GameplayTagContainer.h"
#include "PWGModifierLibrary.generated.h"

class USplineComponent;

UENUM(BlueprintType)
enum class EPWGModifierShape : uint8 { ClosedPolygon, OpenCorridor, Circle, Box };

UENUM(BlueprintType)
enum class EPWGHeightOperation : uint8 { None, Flatten, Raise, Lower, Smooth, Grade, Carve };

UENUM(BlueprintType)
enum class EPWGHeightTarget : uint8 { BalancedCutFill, Average, Lowest, Highest, Explicit, PathElevation, ExistingGround };

UENUM(BlueprintType)
enum class EPWGModifierLayer : uint8 { Hydrology, Terrain, Infrastructure, Foundation };

UENUM(BlueprintType)
enum class EPWGModifierOverlap : uint8 { Reject, Allow, RequireReview };

/** Optional placement limits. Disabled limits leave natural features unconstrained. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGModifierLimits
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Placement")
	bool bCheckSlope = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Placement", meta=(EditCondition="bCheckSlope", ClampMin="0", ClampMax="90", Units="deg"))
	float MaxSlopeDegrees = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Placement")
	bool bCheckEarthwork = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Placement", meta=(EditCondition="bCheckEarthwork", ClampMin="0", Units="cm"))
	float MaxHeightRange = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Placement", meta=(EditCondition="bCheckEarthwork", ClampMin="0", Units="cm"))
	float MaxCut = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Placement", meta=(EditCondition="bCheckEarthwork", ClampMin="0", Units="cm"))
	float MaxFill = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Placement")
	bool bAllowUnderwater = false;
};

/** Shape of a graded surface or cut channel. Elevations use the supplied path order. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGCorridorProfile
{
	GENERATED_BODY()

	/** Fraction of each half width kept at full depth or centre height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cross Section", meta=(ClampMin="0", ClampMax="0.99"))
	float FlatCoreFraction = 0.f;

	/** Grade only. Drop from the centre to each edge in cm. Negative creates a shallow trough. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cross Section", meta=(Units="cm"))
	float CrownHeight = 0.f;

	/** Independent height transition beyond the offset corridor. Disable to inherit Blend Distance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shoulders")
	bool bOverrideHeightBlend = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shoulders", meta=(EditCondition="bOverrideHeightBlend", ClampMin="0", Units="cm"))
	float HeightBlendDistance = 0.f;

	/** Carve with Path Elevation only. Check both the reference line and the designed bed in point order. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Longitudinal")
	bool bRequireDownhill = false;

	/** Zero permits level segments. One means one cm of drop per metre of horizontal run. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Longitudinal", meta=(EditCondition="bRequireDownhill",ClampMin="0"))
	float MinimumFallPercent = 0.f;
};

/** Value settings shared by editable definitions and resolved records. All distances are cm. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGModifierProfile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry")
	EPWGModifierShape Shape = EPWGModifierShape::ClosedPolygon;

	/** Full corridor width, circle diameter or box width. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry", meta=(ClampMin="0.01", Units="cm"))
	float Width = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry", meta=(ClampMin="0.01", Units="cm", EditCondition="Shape == EPWGModifierShape::Box", EditConditionHides))
	float Length = 400.f;

	/** Signed expansion of the outline. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry", meta=(Units="cm"))
	float BoundaryOffset = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Height")
	EPWGHeightOperation Operation = EPWGHeightOperation::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Height")
	EPWGHeightTarget Target = EPWGHeightTarget::BalancedCutFill;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Height", meta=(Units="cm"))
	float HeightOffset = 0.f;

	/** Positive magnitude for raising, lowering or carving. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Height", meta=(ClampMin="0", Units="cm"))
	float Depth = 0.f;

	/** Use all height samples for collision on affected chunks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Height")
	bool bFullResolutionCollision = true;

	/** Coarsest visible mesh allowed on affected chunks. 0 keeps full detail, 6 leaves normal streaming in control. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Height", meta=(ClampMin="0", ClampMax="6"))
	int32 MaxVisualLOD = 6;

	/** Half-span of the baseline smoothing kernel in terrain cells. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Height", meta=(ClampMin="1", ClampMax="64", EditCondition="Operation == EPWGHeightOperation::Smooth", EditConditionHides))
	int32 SmoothRadiusCells = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Blending", meta=(ClampMin="0", Units="cm"))
	float BlendDistance = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Blending", meta=(ClampMin="0", ClampMax="1"))
	float Strength = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Validation")
	FPWGModifierLimits Limits;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Height", meta=(EditCondition="Shape == EPWGModifierShape::OpenCorridor", EditConditionHides))
	FPWGCorridorProfile Corridor;

	bool IsProfiledCorridor() const
	{
		return Shape == EPWGModifierShape::OpenCorridor &&
			(Operation == EPWGHeightOperation::Grade || Operation == EPWGHeightOperation::Carve);
	}

	float HeightReach() const
	{
		return IsProfiledCorridor() && Corridor.bOverrideHeightBlend ? Corridor.HeightBlendDistance : BlendDistance;
	}

	/** Optional key in the active surface library. None preserves the underlying ground. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Surface")
	FName SurfaceId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Surface", meta=(ClampMin="0", ClampMax="1"))
	float SurfaceCoverage = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Environment", meta=(ClampMin="0", ClampMax="1"))
	float Wetness = 0.f;

	/** Fade wetness beyond the offset footprint in cm. Zero inherits Blend Distance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Environment", meta=(ClampMin="0", Units="cm"))
	float WetnessReach = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Environment", meta=(ClampMin="0", ClampMax="1"))
	float SnowSuppression = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Environment", meta=(ClampMin="0", ClampMax="1"))
	float RockSuppression = 0.f;

	bool HasSurfaceMask() const
	{
		return (!SurfaceId.IsNone() && SurfaceCoverage > 0) || Wetness > 0 || SnowSuppression > 0 || RockSuppression > 0;
	}
	double MaskReach() const { return FMath::Max(BlendDistance,Wetness > 0 ? WetnessReach : 0.f); }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Foliage")
	bool bSuppressFoliage = false;

	/** Additional keep-clear distance beyond the offset footprint. Independent of height blending. */

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Foliage", meta=(EditCondition="bSuppressFoliage", ClampMin="0", Units="cm"))
	float Clearance = 0.f;

	/** Empty selects all decorative layers. Otherwise match any listed tag or a more specific child. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Foliage", meta=(EditCondition="bSuppressFoliage"))
	FGameplayTagContainer FoliageTags;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Composition")
	EPWGModifierLayer Layer = EPWGModifierLayer::Terrain;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Composition")
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Composition")
	EPWGModifierOverlap Overlap = EPWGModifierOverlap::RequireReview;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Composition")
	FGameplayTagContainer Tags;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Composition")
	FGameplayTagContainer BlockedTags;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Persistence")
	bool bPersistent = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Persistence")
	bool bRemoveWithOwner = true;
};

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGModifierPoint
{
	GENERATED_BODY()

	/** Absolute position in cm. Z supplies elevation for graded paths. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="Point")
	FVector Position = FVector::ZeroVector;

	/** Per-point multiplier for varying corridor width. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="Point", meta=(ClampMin="0.01"))
	float WidthScale = 1.f;

	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="Point", meta=(ClampMin="0"))
	float DepthScale = 1.f;
};

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGModifierRequest
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="Modifier")
	FName DefinitionId;

	/** Leave invalid for a new ID. Pass the original ID to prepare a replacement. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="Modifier")
	FGuid ModifierId;

	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="Modifier")
	FGuid OwnerId;

	/** Ordered samples. Omit the repeated closing vertex. Circles and boxes take one centre. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="Modifier")
	TArray<FPWGModifierPoint> Points;

	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="Modifier", meta=(Units="deg"))
	float YawDegrees = 0.f;

	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="Modifier", meta=(Units="cm"))
	double ExplicitHeight = 0.;
};

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGModifierSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sampling", meta=(ClampMin="0.01", Units="cm"))
	float SplineTolerance = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sampling", meta=(ClampMin="0.01", Units="cm"))
	float MaxSegmentLength = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sampling", meta=(ClampMin="3"))
	int32 MaxPoints = 8192;

	/** Interior grid resolution for Flatten preview and commit, plus up to four edge probes per division. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sampling", meta=(ClampMin="2",ClampMax="64"))
	int32 HeightSamplesPerAxis = 16;

	/** Horizontal spacing for optional corridor earthwork probes. Every control point is included. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sampling", meta=(ClampMin="1", Units="cm"))
	float CorridorSampleSpacing = 200.f;

	/** Number of terrain probes per side, in addition to the centreline. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sampling", meta=(ClampMin="1",ClampMax="16"))
	int32 SamplesPerSide = 2;

	/** Fail validation instead of silently skipping stations on an oversized request. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sampling", meta=(ClampMin="2",ClampMax="8192"))
	int32 MaxCorridorStations = 512;

	/** Use control point scale Y for width and Z for depth. Off preserves preset dimensions. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sampling")
	bool bUseSplinePointScale = false;
};

/** Unordered definition pair. Explicit rules override profile defaults, never blocked tags. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGModifierInteraction
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
	FName First;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
	FName Second;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
	EPWGModifierOverlap Policy = EPWGModifierOverlap::RequireReview;
};

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGRegistrySettings
{
	GENERATED_BODY()

	/** Keep identical procedural records indexed and refresh only changed footprints on publication. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Publication")
	bool bReuseUnchangedProceduralRecords = true;

	/** World-space grid independent of loaded chunks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Index", meta=(ClampMin="1", Units="cm"))
	float CellSize = 3200.f;

	/** Larger bounds use a shared overflow list. Large queries scan the registry once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Index", meta=(ClampMin="1", ClampMax="65536"))
	int32 MaxCells = 1024;

	/** Conservative contact tolerance for the footprint search. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction", meta=(ClampMin="0.01", Units="cm"))
	float ContactTolerance = 1.f;

	/** Limit subdivision work per pair. Unresolved pairs are treated as possible contact. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction", meta=(ClampMin="1", ClampMax="65536"))
	int32 MaxContactSamples = 2048;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
	TArray<FPWGModifierInteraction> Interactions;
};

/** Prepared values, independent of editor assets. No terrain sampling or application yet. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGModifierRecord
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Modifier")
	int32 SchemaVersion = 1;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Modifier")
	int32 DefinitionRevision = 0;

	/** Resolved on registration for flatten operations, in world cm before offset. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Modifier")
	double FoundationHeight = 0.;

	/** Runtime ownership is assigned only by the procedural corridor provider. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Modifier")
	FName ProviderId = NAME_None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Modifier", meta=(Units="cm"))
	double ProviderCutLimit = 0.;

	/** Negative for conventional modifier wetness falloff. */
	double BankWetCoreCm = -1.;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Modifier")
	FPWGModifierRequest Request;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Modifier")
	FPWGModifierProfile Profile;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Modifier")
	FPWGModifierSettings Settings;

	UPROPERTY()
	FRichCurve EdgeFalloff;

	UPROPERTY()
	FRichCurve CrossSection;
};

UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGModifierDefinition : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Modifier", meta=(ClampMin="1"))
	int32 Revision = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Modifier")
	FPWGModifierProfile Profile;

	/** Weight from outline (0) to outer blend limit (1). Leave unset for default falloff. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Curves")
	TObjectPtr<UCurveFloat> EdgeFalloff;

	/** Weight from the end of the flat core (0) to edge (1), applied to crown or depth. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Curves")
	TObjectPtr<UCurveFloat> CrossSection;

	bool ValidateDefinition(FString& Error) const;
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};

UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGModifierLibrary : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Modifiers")
	FPWGModifierSettings Settings;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Registry")
	FPWGRegistrySettings Registry;

	/** Bump when world generation or interaction rules change incompatibly with existing saves. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Persistence", meta=(ClampMin="1"))
	int32 WorldRevision = 1;

	bool ValidateRegistry(FString& Error) const;

	/** Stable keys for external callers. No implicit fallback for a missing key. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Modifiers")
	TMap<FName, TObjectPtr<UPWGModifierDefinition>> Definitions;

	/** Check inputs and copy a preset on the game thread. Does not evaluate placement or edit the world. */
	UFUNCTION(BlueprintCallable, Category="PWG|Terrain Modifiers")
	bool PrepareModifier(const FPWGModifierRequest& Request, FPWGModifierRecord& Record, FString& Error) const;

	/** Sample a closed footprint or open path in world space. Replaces Request.Points in the copy only. */
	UFUNCTION(BlueprintCallable, Category="PWG|Terrain Modifiers")
	bool PrepareSplineModifier(const USplineComponent* Spline, const FPWGModifierRequest& Request,
		FPWGModifierRecord& Record, FString& Error) const;

	UFUNCTION(BlueprintPure, Category="PWG|Terrain Modifiers")
	UPWGModifierDefinition* ResolveModifier(FName DefinitionId) const;
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
