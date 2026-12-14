// Developed by Neko Creative Technologies

#include "NoiseMap/PWGNoiseMapFunctionLibrary.h"

#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Profiling/PWGTerrainProfilingContext.h"
#include "Profiling/PWGTerrainProfilingScope.h"

#include "Terrain/Surface/PWGTerrainPalette.h"

FNoiseMap UPWGNoiseMapFunctionLibrary::GenerateNoiseMap(int32 Width, int32 Height, FNoiseMapGenerationParameters GenerationParameters)
{
	return FNoiseMap::GenerateNoiseMap(Width, Height, GenerationParameters);
}

UTexture2D* UPWGNoiseMapFunctionLibrary::GenerateNoiseTexture(int32 Width, int32 Height, FNoiseMapGenerationParameters GenerationParameters)
{
	return FNoiseMap::GenerateNoiseTexture(Width, Height, GenerationParameters);
}

UTexture2D* UPWGNoiseMapFunctionLibrary::GenerateTextureFromNoiseMap(const FNoiseMap& NoiseMap)
{
	return NoiseMap.GenerateTexture();
}

float UPWGNoiseMapFunctionLibrary::GetNoiseValue(const FNoiseMap& NoiseMap, int32 X, int32 Y)
{
	return NoiseMap.Value(X, Y);
}

FColor UPWGNoiseMapFunctionLibrary::GetNoiseColor(const FNoiseMap& NoiseMap, int32 X, int32 Y)
{
	return NoiseMap.GetColor(X, Y);
}

bool UPWGNoiseMapFunctionLibrary::IsNoiseMapValid(const FNoiseMap& NoiseMap)
{
	return NoiseMap.IsValid();
}

void UPWGNoiseMapFunctionLibrary::GetNoiseMapDimensions(const FNoiseMap& NoiseMap, int32& Width, int32& Height)
{
	Width = NoiseMap.GetWidth();
	Height = NoiseMap.GetHeight();
}

void UPWGNoiseMapFunctionLibrary::GenerateTerrainColors(FNoiseMap& NoiseMap, const UPWGTerrainPalette* TerrainPalette)
{
	if (!TerrainPalette)
	{
		return;
	}

	NoiseMap.GenerateColors(TerrainPalette->TerrainTypes);
}

UTexture2D* UPWGNoiseMapFunctionLibrary::GenerateColoredNoiseTexture(int32 Width,int32 Height,FNoiseMapGenerationParameters GenerationParameters,const UPWGTerrainPalette* TerrainPalette)
{
	if (!IsValid(TerrainPalette) || TerrainPalette->TerrainTypes.IsEmpty())
	{
		return nullptr;
	}

	FNoiseMap NoiseMap = FNoiseMap::GenerateNoiseMap(Width,Height,GenerationParameters);

	NoiseMap.GenerateColors(TerrainPalette->TerrainTypes);

	return NoiseMap.GenerateTexture(true);
}

UTexture2D* UPWGNoiseMapFunctionLibrary::GenerateColoredTextureFromNoiseMap(const FNoiseMap& NoiseMap,const UPWGTerrainPalette* TerrainPalette)
{
	return GenerateColoredTextureFromNoiseMapProfiled(NoiseMap, TerrainPalette, FTerrainProfilingContext());
}

UTexture2D* UPWGNoiseMapFunctionLibrary::GenerateColoredTextureFromNoiseMapProfiled(const FNoiseMap& NoiseMap, const UPWGTerrainPalette* TerrainPalette, const FTerrainProfilingContext& ProfilingContext, UTexture2D* ReusableTexture, bool bAllowResourceReuse)
{
	if (!NoiseMap.IsValid() || !IsValid(TerrainPalette) || TerrainPalette->TerrainTypes.IsEmpty())
	{
		return nullptr;
	}

	FNoiseMap ColoredNoiseMap = [&NoiseMap, &ProfilingContext]()
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureNoiseMapCopy);
		PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TextureNoiseMapCopy, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);

		return FNoiseMap(NoiseMap);
	}();

	ColoredNoiseMap.GenerateColors(TerrainPalette->TerrainTypes, ProfilingContext);

	return bAllowResourceReuse
		? ColoredNoiseMap.GenerateOrUpdateTexture(true, ProfilingContext, ReusableTexture)
		: ColoredNoiseMap.GenerateTexture(true, ProfilingContext);
}