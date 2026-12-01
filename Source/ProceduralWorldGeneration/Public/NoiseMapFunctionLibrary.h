// Developed by Neko Creative technologies

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "NoiseMap.h"
#include "NoiseMapFunctionLibrary.generated.h"

UCLASS()
class UNoiseMapFunctionLibrary : public UBlueprintFunctionLibrary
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
};
