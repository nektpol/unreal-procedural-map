// Developed by Neko Creative Technologies

#pragma once
#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Engine/DataAsset.h"
#include "PWGAuthoredTravel.generated.h"



/** Left and right edges of one cross section in world cm. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGTravelStation
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	FVector Left = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	FVector Right = FVector::ZeroVector;
};

/** Ordered cross sections form a triangulated ribbon. Vertically stacked ribbons retain separate IDs. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGTravelRibbon
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	FName SurfaceId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	FGameplayTagContainer Tags;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	TArray<FPWGTravelStation> Stations;
	/** Use PWG terrain collision for this ribbon. Otherwise tag each physical support component with SurfaceId. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	bool bTerrainSupported = false;
};

/** A surface station midpoint, or a caller-supplied world point when Surface ID is None. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGTravelAnchor
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	FName SurfaceId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	int32 StationIndex = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	FVector WorldPointCm = FVector::ZeroVector;
};

/** An explicit transition between anchors. Direction is always From to To. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGTravelConnection
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	FName ConnectionId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	FPWGTravelAnchor From;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	FPWGTravelAnchor To;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	bool bBidirectional = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	FGameplayTagContainer Tags;
};

/** Batch of persistent identities and author-supplied geometry. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGTravelNetwork
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	TArray<FPWGTravelRibbon> Surfaces;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	TArray<FPWGTravelConnection> Connections;
};

UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGTravelNetworkPreset : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Travel")
	FPWGTravelNetwork Network;
};

/** Projected horizontal distance along the submitted route, with the original surface identity. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGAuthoredSpan
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	FName SurfaceId;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	FGameplayTagContainer Tags;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	FVector2D DistanceCm = FVector2D::ZeroVector;
};

/** Linearly interpolated world Z at the two ends of the centerline interval. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGAuthoredSection : public FPWGAuthoredSpan
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	FVector2D ElevationCm = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	bool bTerrainSupported = false;
};

/** An explicit connection touching the corridor. Anchor positions are in world cm. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGTravelConnectionHit
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	FPWGTravelConnection Connection;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	FVector FromCm = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	FVector ToCm = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	FVector2D DistanceCm = FVector2D::ZeroVector;
};

/** All intersecting surfaces are returned, including stacked surfaces. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGAuthoredTravelResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	TArray<FPWGAuthoredSection> CenterSections;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	TArray<FPWGAuthoredSpan> CorridorSpans;
	UPROPERTY(BlueprintReadOnly, Category="Travel")
	TArray<FPWGTravelConnectionHit> Connections;
};
