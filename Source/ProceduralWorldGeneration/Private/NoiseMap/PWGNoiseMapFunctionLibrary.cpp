// Developed by Neko Creative Technologies

#include "NoiseMap/PWGNoiseMapFunctionLibrary.h"

#include "Terrain/Surface/PWGTerrainPalette.h"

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

void UNoiseMapFunctionLibrary::GenerateTerrainColors(FNoiseMap& NoiseMap, const UTerrainPalette* TerrainPalette)
{
	if (!TerrainPalette)
	{
		return;
	}

	NoiseMap.GenerateColors(TerrainPalette->TerrainTypes);
}

UTexture2D* UNoiseMapFunctionLibrary::GenerateColoredNoiseTexture(int32 Width,int32 Height,FNoiseMapGenerationParameters GenerationParameters,const UTerrainPalette* TerrainPalette)
{
	if (!IsValid(TerrainPalette) || TerrainPalette->TerrainTypes.IsEmpty())
	{
		return nullptr;
	}

	FNoiseMap NoiseMap = FNoiseMap::GenerateNoiseMap(Width,Height,GenerationParameters);

	NoiseMap.GenerateColors(TerrainPalette->TerrainTypes);

	return NoiseMap.GenerateTexture(true);
}

UTexture2D* UNoiseMapFunctionLibrary::GenerateColoredTextureFromNoiseMap(const FNoiseMap& NoiseMap,const UTerrainPalette* TerrainPalette)
{
	if (!NoiseMap.IsValid() || !IsValid(TerrainPalette) || TerrainPalette->TerrainTypes.IsEmpty())
	{
		return nullptr;
	}

	FNoiseMap ColoredNoiseMap = NoiseMap;

	ColoredNoiseMap.GenerateColors(TerrainPalette->TerrainTypes);

	return ColoredNoiseMap.GenerateTexture(true);
}