// Developed by Neko Creative Technologies
#pragma once
#include "CoreMinimal.h"
#include "Terrain/Streaming/PWGTerrainStreamingPriority.h"
#include "Engine/EngineTypes.h"
#include "PWGLocalHandoff.generated.h"

class UPWGTravelCorridor;
class APWGTerrainManager;

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGLocalNavigationSettings
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Navigation", meta=(ClampMin="0"))
	float StreamingRadiusCm = 1500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Navigation")
	ETerrainStreamingPriority Priority = ETerrainStreamingPriority::High;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Navigation")
	float AgentRadiusCm = 34.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Navigation")
	float AgentHeightCm = 160.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Navigation")
	float SupportToleranceCm = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Navigation")
	float NavHeightToleranceCm = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Navigation")
	float MaxSlopeDegrees = 45.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Navigation")
	TEnumAsByte<ECollisionChannel> CollisionChannel = ECC_Pawn;
};

UENUM(BlueprintType)
enum class EPWGLocalHandoffState : uint8
{
	WaitingTerrain, WaitingSupport, WaitingNavigation, Blocked, Ready, Stale, Released
};

UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGLocalHandoff : public UObject
{
	GENERATED_BODY()
	friend class UPWGTravelCorridor;
public:
	/** Recheck immediately before placement. Feet is valid only on Ready. */
	UFUNCTION(BlueprintCallable, Category="PWG|Travel")
	EPWGLocalHandoffState CheckResume(FVector& Feet);
	/** Keep the lease until the local consumer has taken over streaming. */
	UFUNCTION(BlueprintCallable, Category="PWG|Travel")
	void Release();
	virtual void BeginDestroy() override;
private:
	UPROPERTY(Transient)
	TObjectPtr<UPWGTravelCorridor> Route;
	TWeakObjectPtr<APWGTerrainManager> Manager;
	TWeakObjectPtr<AActor> SourceOwner;
	FGuid Lease;
	FName SurfaceId;
	FVector Target = FVector::ZeroVector;
	FPWGLocalNavigationSettings Settings;
	bool bTerrainSupported = false;
	bool bStale = false;
};
