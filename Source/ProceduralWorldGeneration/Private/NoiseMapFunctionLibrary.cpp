// Developed by Neko Creative technologies

#include "NoiseMapFunctionLibrary.h"

FNoiseMap UNoiseMapFunctionLibrary::GenerateNoiseMap(int32 Width, int32 Height, FNoiseMapGenerationParameters GenerationParameters)
{
	return FNoiseMap::GenerateNoiseMap(Width, Height, GenerationParameters);
}

UTexture2D* UNoiseMapFunctionLibrary::GenerateNoiseTexture(int32 Width, int32 Height, FNoiseMapGenerationParameters GenerationParameters)
{
	return FNoiseMap::GenerateNoiseTexture(Width, Height, GenerationParameters);
}

UTexture2D* UNoiseMapFunctionLibrary::GenerateTextureFromNoiseMap(const FNoiseMap& NoiseMap)
{
	return NoiseMap.GenerateTexture();
}

float UNoiseMapFunctionLibrary::GetNoiseValue(const FNoiseMap& NoiseMap, int32 X, int32 Y)
{
	return NoiseMap.Value(X, Y);
}

FColor UNoiseMapFunctionLibrary::GetNoiseColor(const FNoiseMap& NoiseMap, int32 X, int32 Y)
{
	return NoiseMap.GetColor(X, Y);
}

bool UNoiseMapFunctionLibrary::IsNoiseMapValid(const FNoiseMap& NoiseMap)
{
	return NoiseMap.IsValid();
}

void UNoiseMapFunctionLibrary::GetNoiseMapDimensions(const FNoiseMap& NoiseMap, int32& Width, int32& Height)
{
	Width = NoiseMap.GetWidth();
	Height = NoiseMap.GetHeight();
}