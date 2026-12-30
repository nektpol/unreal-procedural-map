// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "PWGEnvironmentLayers.generated.h"

/** World-wide layer controls. Surface definitions supply the local response. */
UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGEnvironmentLayers : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rock", meta=(ClampMin="0", ClampMax="1"))
	float RockStrength = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Snow", meta=(ClampMin="0", ClampMax="1"))
	float SnowAmount = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Snow", meta=(ClampMin="-10000", ClampMax="10000", Units="m"))
	float SnowlineMetres = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Snow", meta=(ClampMin="0.01", ClampMax="10000", Units="m"))
	float SnowFadeMetres = 9.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Snow", meta=(ClampMin="0", ClampMax="1"))
	float MeltTemperature = 0.62f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Snow", meta=(ClampMin="0.001", ClampMax="1"))
	float MeltRange = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Snow", meta=(ClampMin="0", ClampMax="90"))
	float SlideStartDegrees = 32.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Snow", meta=(ClampMin="0", ClampMax="90"))
	float SlideEndDegrees = 64.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Snow", meta=(ClampMin="0", ClampMax="2"))
	float DriftStrength = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wetness", meta=(ClampMin="0", ClampMax="1"))
	float WetnessStrength = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wetness", meta=(ClampMin="0", ClampMax="1"))
	float RainAmount = 0.16f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wetness", meta=(ClampMin="0.01", ClampMax="1000", Units="m"))
	float BankHeightMetres = 2.4f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wetness", meta=(ClampMin="0", ClampMax="1"))
	float BankStrength = 0.78f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wetness", meta=(ClampMin="0", ClampMax="1"))
	float Darkening = 0.38f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wetness", meta=(ClampMin="0", ClampMax="1"))
	float WetRoughness = 0.26f;
};

/** Value snapshot for foliage workers. No UObjects cross the thread boundary. */
struct PROCEDURALWORLDGENERATION_API FPWGSnowProfile
{
	FLinearColor Climate;
	float Amount = 0;
	TArray<float,TInlineAllocator<8>> Retention;

	explicit FPWGSnowProfile(const UPWGEnvironmentLayers& E)
		: Climate(E.SnowlineMetres,FMath::Max(.01f,E.SnowFadeMetres),E.MeltTemperature,FMath::Max(.001f,E.MeltRange)), Amount(E.SnowAmount) {}

	float Potential(float Metres, float Temperature, float Response) const
	{
		return FMath::Clamp(Amount * Response,0.f,1.f) * FMath::SmoothStep(Climate.R,Climate.R+Climate.G,Metres)
			* (1.f-FMath::SmoothStep(Climate.B-Climate.A,Climate.B,Temperature));
	}
};
