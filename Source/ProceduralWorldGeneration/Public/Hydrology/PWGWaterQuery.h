// Developed by Neko Creative Technologies
#pragma once
#include "CoreMinimal.h"
#include "PWGWaterQuery.generated.h"

UENUM(BlueprintType)
enum class EPWGWaterBodyKind : uint8 { River, Lake, Coast };

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGWaterSample
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	bool bHasWaterSurface = false;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FName WaterId;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FName WaterType;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	EPWGWaterBodyKind Kind = EPWGWaterBodyKind::River;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double WaterLevelCm = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double TerrainHeightCm = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double DepthCm = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FVector2D VelocityMetersPerSecond = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double FloodMarginCm = 0;
};

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGRoadWaterCrossing
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FName WaterId;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	EPWGWaterBodyKind Kind = EPWGWaterBodyKind::River;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FVector RoadEntryCm = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	FVector RoadExitCm = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double StartDistanceCm = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double EndDistanceCm = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double MinimumClearanceCm = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	double RequiredClearanceCm = 0;

	UPROPERTY(BlueprintReadOnly, Category="Hydrology")
	bool bMeetsClearance = false;
};
