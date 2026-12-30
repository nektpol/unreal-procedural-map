// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "PWGBiomeSettings.generated.h"

UENUM(BlueprintType)
enum class EPWGClimateMode : uint8
{
	Noise,
	LatitudeWithNoise
};

/** Regional climate controls. All distances use metres, independent of chunk size. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGClimateSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climate")
	EPWGClimateMode Mode = EPWGClimateMode::Noise;

	/** Approximate regional noise wavelength, not a hard boundary. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climate", meta=(ClampMin="10", Units="m"))
	float RegionSize = 2000.f;

	/** Approximate blend width. Local gradients affect the physical width. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climate", meta=(ClampMin="1", Units="m"))
	float TransitionWidth = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climate")
	int32 SeedOffset = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climate", meta=(ClampMin="-1", ClampMax="1"))
	float TemperatureOffset = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climate", meta=(ClampMin="-1", ClampMax="1"))
	float PrecipitationOffset = 0.f;

	/** Temperature loss per 100 m above the water datum. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climate", meta=(ClampMin="0", ClampMax="2"))
	float AltitudeCooling = 0.65f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climate", meta=(EditCondition="Mode == EPWGClimateMode::LatitudeWithNoise", Units="m"))
	float EquatorY = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climate", meta=(EditCondition="Mode == EPWGClimateMode::LatitudeWithNoise", ClampMin="1", Units="m"))
	float EquatorToPole = 10000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climate", meta=(EditCondition="Mode == EPWGClimateMode::LatitudeWithNoise", ClampMin="0", ClampMax="1"))
	float LatitudeInfluence = 0.75f;
};

/** One climate preference. Temperature and moisture are normalized to [0,1]. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGBiomeRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biome")
	FName Id;

	/** Optional library key. None uses the biome Id. Several biomes can share a surface. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biome")
	FName SurfaceId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biome")
	FColor DebugColor = FColor::Green;

	/** Foliage and legacy vertex tint. Edit the surface definition for universal terrain colour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biome", meta=(HideAlphaChannel))
	FLinearColor GroundTint = FLinearColor::White;

	/** Legacy terrain and foliage only. Universal terrain uses Surface Id. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Legacy", AdvancedDisplay)
	bool bDesertSurface = false;

	/** Legacy snow mask. Universal terrain uses Environment Layers and surface retention. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Legacy", AdvancedDisplay)
	bool bSnowSurface = false;

	/** Legacy terrain and foliage only. Universal terrain uses Surface Id. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Legacy", AdvancedDisplay)
	bool bTundraSurface = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biome", meta=(ClampMin="0", ClampMax="1"))
	float Temperature = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biome", meta=(ClampMin="0", ClampMax="1"))
	float Moisture = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biome", meta=(ClampMin="0.01", ClampMax="1"))
	float TemperatureTolerance = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biome", meta=(ClampMin="0.01", ClampMax="1"))
	float MoistureTolerance = 0.25f;

	/** Minimum elevation relative to water. A gradual fade starts at this height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biome", meta=(Units="m"))
	float MinimumAltitude = -10000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Biome", meta=(ClampMin="0", ClampMax="10"))
	float Weight = 1.f;
};

/** Duplicate a palette to customize the built-in regional biomes. */
UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGBiomePalette : public UDataAsset
{
	GENERATED_BODY()

public:
	UPWGBiomePalette();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Biomes", meta=(TitleProperty="Id"))
	TArray<FPWGBiomeRule> Biomes;

	static TArray<FPWGBiomeRule> Defaults();
};
