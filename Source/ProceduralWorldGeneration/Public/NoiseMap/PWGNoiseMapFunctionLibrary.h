// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "NoiseMap/PWGNoiseMap.h"
#include "PWGNoiseMapFunctionLibrary.generated.h"

class UPWGTerrainPalette;
struct FTerrainProfilingContext;

UCLASS()
class UPWGNoiseMapFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:

	UFUNCTION(BlueprintCallable, Category = "Procedural Generation|Noise")
	static FNoiseMap GenerateNoiseMap(int32 Width, int32 Height, FNoiseMapGenerationParameters GenerationParameters);

	UFUNCTION(BlueprintCallable, Category = "Procedural Generation|Noise")
	static UTexture2D* GenerateNoiseTexture(int32 Width, int32 Height, FNoiseMapGenerationParameters GenerationParameters);

	UFUNCTION(BlueprintCallable, Category = "Procedural Generation|Noise")
	static UTexture2D* GenerateTextureFromNoiseMap(const FNoiseMap& NoiseMap);

	UFUNCTION(BlueprintPure, Category = "Procedural Generation|Noise")
	static float GetNoiseValue(const FNoiseMap& NoiseMap, int32 X, int32 Y);

	UFUNCTION(BlueprintPure, Category = "Procedural Generation|Noise")
	static FColor GetNoiseColor(const FNoiseMap& NoiseMap, int32 X, int32 Y);

	UFUNCTION(BlueprintPure, Category = "Procedural Generation|Noise")
	static bool IsNoiseMapValid(const FNoiseMap& NoiseMap);

	UFUNCTION(BlueprintPure, Category = "Procedural Generation|Noise")
	static void GetNoiseMapDimensions(const FNoiseMap& NoiseMap, int32& Width, int32& Height);
	
	UFUNCTION(BlueprintCallable,Category = "Procedural Generation|Noise")
	static void GenerateTerrainColors(UPARAM(ref) FNoiseMap& NoiseMap,const UPWGTerrainPalette* TerrainPalette);

	UFUNCTION(BlueprintCallable, Category = "Procedural Generation|Noise")
	static UTexture2D* GenerateColoredNoiseTexture(int32 Width, int32 Height, FNoiseMapGenerationParameters GenerationParameters, const UPWGTerrainPalette* TerrainPalette);

	UFUNCTION(BlueprintCallable, Category = "Procedural Generation|Noise")
	static UTexture2D* GenerateColoredTextureFromNoiseMap(const FNoiseMap& NoiseMap, const UPWGTerrainPalette* TerrainPalette);

	// Native-only variant carrying the chunk profiling context.
	static UTexture2D* GenerateColoredTextureFromNoiseMapProfiled(const FNoiseMap& NoiseMap, const UPWGTerrainPalette* TerrainPalette, const FTerrainProfilingContext& ProfilingContext, UTexture2D* ReusableTexture = nullptr, bool bAllowResourceReuse = false);
};
