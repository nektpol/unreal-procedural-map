// Developed by Neko Creative Technologies
#pragma once
#include "CoreMinimal.h"
#include "PWGModifierDebugSettings.generated.h"

/** Diagnostic rendering only. All world distances in cm. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGModifierDebugSettings
{
	GENERATED_BODY()

	/** Leave blank to inspect every registered definition. Preview is always shown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Filter")
	FName DefinitionFilter;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Filter")
	FGuid OwnerFilter;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Filter")
	bool bShowRegistered = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Layers")
	bool bFootprint = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Layers")
	bool bHeightBlend = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Layers")
	bool bFoliage = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Layers")
	bool bSurface = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Layers")
	bool bWetness = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Layers")
	bool bPathDirection = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Layers")
	bool bLabels = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Layers")
	bool bLegend = true;

	/** Target spacing for distance contours. The work limit can reduce resolution. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drawing", meta=(ClampMin="1", Units="cm"))
	float ContourSpacing = 25.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drawing", meta=(ClampMin="1", ClampMax="128"))
	int32 MaxModifiers = 24;

	/** Approximate signed distance work per refresh, counting each point in each sample. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drawing", meta=(ClampMin="1024", ClampMax="8000000"))
	int32 WorkBudget = 500000;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drawing", meta=(ClampMin="1", ClampMax="12"))
	float StrokePixels = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drawing", meta=(ClampMin="0", Units="cm"))
	float Lift = 15.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drawing")
	FVector2D LegendPosition = FVector2D(24,92);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Colors")
	FColor FootprintColor = FColor(243,249,255);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Colors")
	FColor HeightColor = FColor(255,173,54);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Colors")
	FColor FoliageColor = FColor(145,239,83);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Colors")
	FColor SurfaceColor = FColor(237,126,255);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Colors")
	FColor WetnessColor = FColor(49,185,255);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Colors")
	FColor DirectionColor = FColor(48,237,226);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Colors")
	FColor AllowColor = FColor(29,237,155);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Colors")
	FColor ReviewColor = FColor(255,211,45);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Colors")
	FColor RejectColor = FColor(255,77,82);
};
