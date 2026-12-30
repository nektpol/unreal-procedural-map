// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Terrain/Modifiers/PWGModifierLibrary.h"
#include "PWGModifierGeometry.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGModifierSample
{
	GENERATED_BODY()

	/** Negative inside, positive outside, measured in cm from the offset boundary. */
	UPROPERTY(BlueprintReadOnly, Category="Geometry")
	double SignedDistance = 0.;

	UPROPERTY(BlueprintReadOnly, Category="Geometry")
	bool bInside = false;

	/** Interior 1, outer blend limit 0, before profile strength. */
	UPROPERTY(BlueprintReadOnly, Category="Geometry")
	float Falloff = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Geometry")
	float Influence = 0.f;

	/** Corridor only. Nearest centreline point including interpolated Z. */
	UPROPERTY(BlueprintReadOnly, Category="Path")
	FVector PathPosition = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Path")
	double DistanceAlongPath = 0.;

	/** Unit XY tangent in authored order. */
	UPROPERTY(BlueprintReadOnly, Category="Path")
	FVector2D PathDirection = FVector2D::ZeroVector;

	/** Signed change in authored path Z per 100 cm horizontal run. */
	UPROPERTY(BlueprintReadOnly, Category="Path")
	double GradePercent = 0.;

	/** Signed displacement relative to the grade datum, including crown but excluding height offset. */
	UPROPERTY(BlueprintReadOnly, Category="Path")
	double CrownOffset = 0.;

	UPROPERTY(BlueprintReadOnly, Category="Path")
	double HalfWidth = 0.;

	/** Unsigned normalised lateral distance, clamped to 1 at and beyond the bank. */
	UPROPERTY(BlueprintReadOnly, Category="Path")
	float Across = 0.f;

	/** Independent bank fade, before the wetness amount is applied. */
	UPROPERTY(BlueprintReadOnly, Category="Environment")
	float WetnessFalloff = 0.f;

	/** Interpolated depth times cross-section, before influence. */
	UPROPERTY(BlueprintReadOnly, Category="Path")
	double SectionDepth = 0.;
};

UCLASS()
class PROCEDURALWORLDGENERATION_API UPWGModifierGeometry : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	/** Query a prepared record in world XY without loading chunks or modifying terrain. */
	UFUNCTION(BlueprintPure, Category="PWG|Terrain Modifiers")
	static bool SampleModifier(const FPWGModifierRecord& Record, FVector2D WorldXY, FPWGModifierSample& Sample);

	/** Evaluate a prepared grade or carve at one XY, against a supplied world ground elevation. */
	UFUNCTION(BlueprintPure, Category="PWG|Terrain Modifiers")
	static bool EvaluateCorridorHeight(const FPWGModifierRecord& Record, FVector2D WorldXY,
		double GroundHeight, double& ResultHeight, FPWGModifierSample& Sample);

	static double ProfileTarget(const FPWGModifierRecord& Record, const FPWGModifierSample& Sample, double GroundHeight);

	static bool IsSimplePolygon(const TArray<FPWGModifierPoint>& Points);
};
