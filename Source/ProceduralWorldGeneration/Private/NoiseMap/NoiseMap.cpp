// Developed by Neko Creative Technologies

#include "NoiseMap/NoiseMap.h"

#include "LogCategories.h"
#include "Engine/Texture2D.h"
#include "Math/RandomStream.h"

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

FNoiseMap FNoiseMap::GenerateNoiseMap(const int32 MapWidth, const int32 MapHeight, const FNoiseMapGenerationParameters& InGenerationParameters, 
	const ENoiseNormalizeMode InNormalizeMode)
{
	FNoiseMap NoiseMap(MapWidth, MapHeight, InGenerationParameters);
        
	if (!NoiseMap.IsValid())
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("FNoiseMap::GenerateNoiseMap - Failed to generate noise map: Invalid dimensions or parameters"));
		return FNoiseMap();
	}

	const FRandomStream RandomStream(NoiseMap.GenerationParameters.Seed);
	const FNoiseMapGenerationParameters& Params = NoiseMap.GenerationParameters;

	TArray<FVector2D> OctaveOffsets;
	OctaveOffsets.SetNum(Params.Octaves);

	for (int32 Index = 0; Index < Params.Octaves; Index++)
	{
		const double  OffsetX = RandomStream.RandRange(-100000, 99999) + Params.Offset.X;
		const double OffsetY = RandomStream.RandRange(-100000, 99999) + Params.Offset.Y;

		OctaveOffsets[Index] = FVector2D(OffsetX, OffsetY);
	}

	const double  InvScale = 1.0f / Params.Scale;

	const float HalfWidth = MapWidth * 0.5f;
	const float HalfHeight = MapHeight * 0.5f;
	
	for (int32 Y = -Padding; Y < MapHeight + Padding; Y++)
	{
		for (int32 X = -Padding; X < MapWidth + Padding; X++)
		{
			float Amplitude = 1.0f;
			float Frequency = 1.0f;
			float NoiseHeight = 0.0f;
                
			for (int32 Octave = 0; Octave < Params.Octaves; Octave++)
			{
				const double SampleX = (X - HalfWidth + OctaveOffsets[Octave].X) * InvScale * Frequency ;
				const double SampleY = (Y - HalfHeight + OctaveOffsets[Octave].Y) * InvScale * Frequency;

				const double PerlinValue = FMath::PerlinNoise2D(FVector2D(SampleX, SampleY));

				NoiseHeight += PerlinValue * Amplitude;

				Amplitude *= Params.Persistence;
				Frequency *= Params.Lacunarity;
			}

			NoiseMap.SetValue(X, Y, NoiseHeight);
		}
	}
	NoiseMap.Normalize(InNormalizeMode);

	return NoiseMap;
}

UTexture2D* FNoiseMap::GenerateTexture(bool bSRGB) const
{
	if (!IsValid() || !IsInGameThread())
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::GenerateTexture - Invalid noise map or not in game thread"));
		return nullptr;
	}

	const TConstArrayView64<uint8> ImageData(reinterpret_cast<const uint8*>(Colors.GetData()),static_cast<int64>(Colors.Num()) * sizeof(FColor));

	UTexture2D* Texture = UTexture2D::CreateTransient(Width,Height,PF_B8G8R8A8,NAME_None,ImageData);

	if (!Texture)
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::GenerateTexture - Failed to create texture"));
		return nullptr;
	}

	Texture->SRGB = bSRGB;
	Texture->Filter = TF_Nearest;

	Texture->AddressX = TA_Clamp;
	Texture->AddressY = TA_Clamp;

	Texture->UpdateResource();

	return Texture;
}

UTexture2D* FNoiseMap::GenerateNoiseTexture(const int32 MapWidth, const int32 MapHeight, const FNoiseMapGenerationParameters& InGenerationParameters)
{
	const FNoiseMap NoiseMap = GenerateNoiseMap(MapWidth, MapHeight, InGenerationParameters);

	return NoiseMap.GenerateTexture();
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
	if (!IsValid() || TerrainTypes.IsEmpty())
	{
		return;
	}

	TArray<FTerrainType> SortedTerrainTypes = TerrainTypes;

	SortedTerrainTypes.StableSort([](const FTerrainType& A, const FTerrainType& B)
	{
		return A.HeightThreshold < B.HeightThreshold;
	});

	for (int32 Y = 0; Y < Height; Y++)
	{
		for (int32 X = 0; X < Width; X++)
		{
			const int32 Index = GetIndex(X, Y);
			const float TerrainHeight = Value(X, Y);

			Colors[Index] = SortedTerrainTypes.Last().Color;

			for (const FTerrainType& TerrainType : SortedTerrainTypes)
			{
				if (TerrainHeight <= TerrainType.HeightThreshold)
				{
					Colors[Index] = TerrainType.Color;
					break;
				}
			}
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

