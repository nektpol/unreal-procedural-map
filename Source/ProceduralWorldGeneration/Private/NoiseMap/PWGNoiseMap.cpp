// Developed by Neko Creative Technologies

#include "NoiseMap/PWGNoiseMap.h"

#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Profiling/PWGTerrainProfilingContext.h"
#include "Profiling/PWGTerrainProfilingScope.h"

#include "Terrain/Surface/PWGTerrainTypeEvaluator.h"
#include "PWGLogCategories.h"
#include "Engine/Texture2D.h"
#include "Math/RandomStream.h"
#include "NoiseMap/PWGTerrainNoiseSampler.h"

FNoiseMap::FNoiseMap(const int32 InWidth, const int32 InHeight, FNoiseMapGenerationParameters InGenerationParameters)
{
	const int64 Num = static_cast<int64>(InWidth) * InHeight;
	const int64 PaddedWidth = static_cast<int64>(InWidth) + Padding * 2;
	const int64 PaddedHeight = static_cast<int64>(InHeight) + Padding * 2;

	if (InWidth <= 0 || InHeight <= 0 || Num > MAX_int32 || PaddedWidth > MAX_int32 || PaddedHeight > MAX_int32)
	{
		return;
	}

	const int64 PaddedNum = PaddedWidth * PaddedHeight;

	if (PaddedNum > MAX_int32)
	{
		return;
	}

	Width = InWidth;
	Height = InHeight;

	InGenerationParameters.Validate();
	GenerationParameters = InGenerationParameters;

	Values.Init(0.0f, static_cast<int32>(PaddedNum));
	Colors.Init(FColor::Black, static_cast<int32>(Num));
}

bool FNoiseMap::IsValidCoordinate(const int32 X, const int32 Y) const
{
	return X >= 0 && X < Width && Y >= 0 && Y < Height;
}

float FNoiseMap::Value(const int32 X, const int32 Y) const
{
	if (!IsValidPaddedCoordinate(X, Y))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::Value - Invalid coordinate: (%d, %d)"), X, Y);
		return 0.0f;
	}

	return Values[GetPaddedIndex(X, Y)];
}

float FNoiseMap::ColorValue(const int32 X, const int32 Y) const
{
	if (!IsValidCoordinate(X, Y))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::ColorValue - Invalid coordinate: (%d, %d)"), X, Y);
		return 0.0f;
	}

	return Colors[GetIndex(X, Y)].R / 255.0f;
}

FColor FNoiseMap::GetColor(const int32 X, const int32 Y) const
{
	if (!IsValidCoordinate(X, Y))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::GetColor - Invalid coordinate: (%d, %d)"), X, Y);
		return FColor::Black;
	}

	return Colors[GetIndex(X, Y)];
}

FNoiseMap FNoiseMap::GenerateNoiseMap(int32 MapWidth, int32 MapHeight, const FNoiseMapGenerationParameters& InGenerationParameters, ENoiseNormalizeMode InNormalizeMode)
{
	FNoiseMap NoiseMap(MapWidth, MapHeight, InGenerationParameters);

	if (!NoiseMap.IsValid())
	{
		return FNoiseMap();
	}

	const FPWGTerrainNoiseSampler Sampler(NoiseMap.GenerationParameters);

	if (!Sampler.IsValid())
	{
		return FNoiseMap();
	}

	const bool bGlobalNormalization = InNormalizeMode == ENoiseNormalizeMode::Global;

	for (int32 Y = -Padding; Y < MapHeight + Padding; Y++)
	{
		for (int32 X = -Padding; X < MapWidth + Padding; X++)
		{
			const float NoiseValue = bGlobalNormalization
				? Sampler.SampleNormalized(X, Y, MapWidth, MapHeight)
				: Sampler.SampleRaw(X, Y, MapWidth, MapHeight);

			NoiseMap.SetValue(X, Y, NoiseValue);
		}
	}

	if (bGlobalNormalization)
	{
		NoiseMap.GenerateColors();
	}
	else
	{
		NoiseMap.Normalize(InNormalizeMode);
	}

	return NoiseMap;
}

UTexture2D* FNoiseMap::GenerateTexture(bool bSRGB) const
{
	return GenerateTexture(bSRGB, FTerrainProfilingContext());
}

UTexture2D* FNoiseMap::GenerateTexture(bool bSRGB, const FTerrainProfilingContext& ProfilingContext) const
{
	if (!IsValid() || !IsInGameThread())
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::GenerateTexture - Invalid noise map or not in game thread"));
		return nullptr;
	}

	const TConstArrayView64<uint8> ImageData(reinterpret_cast<const uint8*>(Colors.GetData()),static_cast<int64>(Colors.Num()) * sizeof(FColor));

	UTexture2D* Texture = nullptr;

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureCreateTransient);
		PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TextureCreateTransient, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);

		Texture = UTexture2D::CreateTransient(Width,Height,PF_B8G8R8A8,NAME_None,ImageData);
	}

	if (!Texture)
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::GenerateTexture - Failed to create texture"));
		return nullptr;
	}

	Texture->SRGB = bSRGB;
	Texture->Filter = TF_Nearest;

	Texture->AddressX = TA_Clamp;
	Texture->AddressY = TA_Clamp;

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureResourceUpdate);
		PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TextureResourceUpdate, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);

		Texture->UpdateResource();
	}

	return Texture;
}

UTexture2D* FNoiseMap::GenerateNoiseTexture(const int32 MapWidth, const int32 MapHeight, const FNoiseMapGenerationParameters& InGenerationParameters)
{
	const FNoiseMap NoiseMap = GenerateNoiseMap(MapWidth, MapHeight, InGenerationParameters);

	return NoiseMap.GenerateTexture();
}

FNoiseMap FNoiseMap::GenerateSamplingWindow(int32 MapWidth, int32 MapHeight, const FIntPoint& StartSample, const FNoiseMapGenerationParameters& InGenerationParameters)
{
	if (MapWidth < 2 || MapHeight < 2)
	{
		return FNoiseMap();
	}

	if (StartSample.X < 0 || StartSample.Y < 0 || StartSample.X >= MapWidth - 1 || StartSample.Y >= MapHeight - 1)
	{
		return FNoiseMap();
	}

	constexpr int32 WindowSize = 2;

	FNoiseMap NoiseMap(WindowSize, WindowSize, InGenerationParameters);

	if (!NoiseMap.IsValid())
	{
		return FNoiseMap();
	}

	const FPWGTerrainNoiseSampler Sampler(NoiseMap.GenerationParameters);

	if (!Sampler.IsValid())
	{
		return FNoiseMap();
	}

	for (int32 Y = -Padding; Y < WindowSize + Padding; Y++)
	{
		for (int32 X = -Padding; X < WindowSize + Padding; X++)
		{
			const int32 SourceX = StartSample.X + X;
			const int32 SourceY = StartSample.Y + Y;

			const float NoiseValue = Sampler.SampleNormalized(SourceX, SourceY, MapWidth, MapHeight);

			NoiseMap.SetValue(X, Y, NoiseValue);
		}
	}

	NoiseMap.GenerateColors();

	return NoiseMap;
}

void FNoiseMap::GenerateColors()
{
	Colors.SetNumUninitialized(Width * Height);

	for (int32 Y = 0; Y < Height; Y++)
	{
		for (int32 X = 0; X < Width; X++)
		{
			Colors[GetIndex(X, Y)] = NoiseToColor(Value(X, Y));
		}
	}
}

void FNoiseMap::GenerateColors(const TArray<FTerrainType>& TerrainTypes)
{
	GenerateColors(TerrainTypes, FTerrainProfilingContext());
}

void FNoiseMap::GenerateColors(const TArray<FTerrainType>& TerrainTypes, const FTerrainProfilingContext& ProfilingContext)
{
	if (!IsValid())
	{
		return;
	}

	TArray<FTerrainType> SortedTerrainTypes = [&TerrainTypes, &ProfilingContext]()
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TexturePalettePreparation);
		PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TexturePalettePreparation, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);

		TArray<FTerrainType> Result = TerrainTypes;
		FPWGTerrainTypeEvaluator::SortTerrainTypes(Result);

		return Result;
	}();

	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TexturePixelColorGeneration);
	PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TexturePixelColorGeneration, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);

	if (SortedTerrainTypes.IsEmpty())
	{
		GenerateColors();
		return;
	}

	for (int32 Y = 0; Y < Height; Y++)
	{
		for (int32 X = 0; X < Width; X++)
		{
			const float NoiseValue = Value(X, Y);

			const int32 TerrainTypeIndex = FPWGTerrainTypeEvaluator::FindTerrainTypeIndex(NoiseValue, SortedTerrainTypes);

			Colors[GetIndex(X, Y)] = SortedTerrainTypes.IsValidIndex(TerrainTypeIndex)
				? SortedTerrainTypes[TerrainTypeIndex].Color
				: FColor::Black;
		}
	}
}

bool FNoiseMap::IsValid() const
{
	if (Width <= 0 || Height <= 0)
	{
		return false;
	}

	const int64 Num = static_cast<int64>(Width) * Height;
	const int64 PaddedWidth = static_cast<int64>(Width) + Padding * 2;
	const int64 PaddedHeight = static_cast<int64>(Height) + Padding * 2;

	const int64 PaddedNum = PaddedWidth * PaddedHeight;

	return Num <= MAX_int32 && PaddedNum <= MAX_int32 && Values.Num() == PaddedNum && Colors.Num() == Num;
}

int32 FNoiseMap::GetIndex(const int32 X, const int32 Y) const
{
	return Y * Width + X;
}

void FNoiseMap::SetValue(const int32 X, const int32 Y, const float InValue)
{
	if (!IsValidPaddedCoordinate(X, Y))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::SetValue - Invalid coordinate: (%d, %d)"), X, Y);
		return;
	}

	Values[GetPaddedIndex(X, Y)] = InValue;
}


void FNoiseMap::SetValueAndColor(const int32 X, const int32 Y, const float InValue, const FColor InColor)
{
	if (!IsValidCoordinate(X, Y))
	{
		return;
	}

	Values[GetPaddedIndex(X, Y)] = InValue;
	Colors[GetIndex(X, Y)] = InColor;
}

FColor FNoiseMap::NoiseToColor(const float NoiseValue)
{
	const uint8 Gray = FMath::RoundToInt(FMath::Clamp(NoiseValue, 0.0f, 1.0f) * 255.0f);

	return FColor(Gray, Gray, Gray, 255);
}

void FNoiseMap::Normalize(ENoiseNormalizeMode NormalizeMode)
{
	if (!IsValid())
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::Normalize - Invalid noise map"));
		return;
	}

	float MinValue = BIG_NUMBER;
	float MaxValue = -BIG_NUMBER;

	if (NormalizeMode == ENoiseNormalizeMode::Local)
	{
		for (int32 Y = 0; Y < Height; Y++)
		{
			for (int32 X = 0; X < Width; X++)
			{
				const float NoiseValue = Value(X, Y);

				MinValue = FMath::Min(MinValue, NoiseValue);
				MaxValue = FMath::Max(MaxValue, NoiseValue);
			}
		}
	}
	else
	{
		float MaxAmplitude = 0.0f;
		float Amplitude = 1.0f;

		for (int32 Octave = 0; Octave < GenerationParameters.Octaves; Octave++)
		{
			MaxAmplitude += Amplitude;
			Amplitude *= GenerationParameters.Persistence;
		}

		MinValue = -MaxAmplitude;
		MaxValue = MaxAmplitude;
	}

	const float Range = MaxValue - MinValue;

	if (FMath::IsNearlyZero(Range))
	{
		Values.Init(0.5f, Values.Num());
	}
	else
	{
		const float InvRange = 1.0f / Range;

		for (float& Value : Values)
		{
			Value = FMath::Clamp((Value - MinValue) * InvRange, 0.0f, 1.0f);
		}
	}

	GenerateColors();
}

bool FNoiseMap::IsValidPaddedCoordinate(const int32 X, const int32 Y) const
{
	return X >= -Padding && X < Width + Padding && Y >= -Padding && Y < Height + Padding;
}

int32 FNoiseMap::GetPaddedIndex(const int32 X, const int32 Y) const
{
	return (Y + Padding) * GetPaddedWidth() + X + Padding;
}

bool FNoiseMap::IsValidSampleCoordinate(double X, double Y) const
{
	if (!FMath::IsFinite(X) || !FMath::IsFinite(Y))
	{
		return false;
	}

	return Width > 0
		&& Height > 0
		&& X >= -Padding
		&& Y >= -Padding
		&& X <= Width + Padding - 1
		&& Y <= Height + Padding - 1;
}

bool FNoiseMap::TrySampleValue(double X, double Y, float& OutValue) const
{
	OutValue = 0.f;

	if (!IsValid() || !IsValidSampleCoordinate(X, Y))
	{
		return false;
	}

	const int32 X0 = FMath::FloorToInt(X);
	const int32 Y0 = FMath::FloorToInt(Y);

	const int32 X1 = FMath::Min(X0 + 1, Width + Padding - 1);
	const int32 Y1 = FMath::Min(Y0 + 1, Height + Padding - 1);

	const float AlphaX = static_cast<float>(X - X0);
	const float AlphaY = static_cast<float>(Y - Y0);

	const float V00 = Value(X0, Y0);
	const float V10 = Value(X1, Y0);
	const float V01 = Value(X0, Y1);
	const float V11 = Value(X1, Y1);

	const float Top = FMath::Lerp(V00, V10, AlphaX);
	const float Bottom = FMath::Lerp(V01, V11, AlphaX);

	OutValue = FMath::Lerp(Top, Bottom, AlphaY);

	return true;
}