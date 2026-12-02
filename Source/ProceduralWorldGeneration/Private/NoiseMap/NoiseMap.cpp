// Developed by Neko Creative Technologies

#include "NoiseMap/NoiseMap.h"

#include "LogCategories.h"
#include "Engine/Texture2D.h"
#include "Math/RandomStream.h"

bool FNoiseMap::IsValidCoordinate(const int32 X, const int32 Y) const
{
	return X >= 0 && X < Width && Y >= 0 && Y < Height;
}

float FNoiseMap::Value(const int32 X, const int32 Y) const
{
	if (!IsValidCoordinate(X, Y))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::Value - Invalid coordinate: (%d, %d)"), X, Y);
		return 0.0f;
	}

	return Values[GetIndex(X, Y)];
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

FNoiseMap FNoiseMap::GenerateNoiseMap(const int32 MapWidth, const int32 MapHeight, const FNoiseMapGenerationParameters& InGenerationParameters)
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
	
	for (int32 Y = 0; Y < MapHeight; Y++)
	{
		for (int32 X = 0; X < MapWidth; X++)
		{
			float Amplitude = 1.0f;
			float Frequency = 1.0f;
			float NoiseHeight = 0.0f;
                
			for (int32 Octave = 0; Octave < Params.Octaves; Octave++)
			{
				const double SampleX = (X - HalfWidth) * InvScale * Frequency + OctaveOffsets[Octave].X;
				const double SampleY = (Y - HalfHeight) * InvScale * Frequency + OctaveOffsets[Octave].Y;

				const double PerlinValue = FMath::PerlinNoise2D(FVector2D(SampleX, SampleY));

				NoiseHeight += PerlinValue * Amplitude;

				Amplitude *= Params.Persistence;
				Frequency *= Params.Lacunarity;
			}

			NoiseMap.SetValue(X, Y, NoiseHeight);
		}
	}
	NoiseMap.Normalize();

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
	Colors.SetNumUninitialized(Values.Num());

	for (int32 Index = 0; Index < Values.Num(); Index++)
	{
		Colors[Index] = NoiseToColor(Values[Index]);
	}
}

void FNoiseMap::GenerateColors(const TArray<FTerrainType>& TerrainTypes)
{
    if (!IsValid() || TerrainTypes.IsEmpty())
    {
    	UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::GenerateColors - Invalid noise map or empty terrain types array"));
        return;
    }

    TArray<FTerrainType> SortedTerrainTypes = TerrainTypes;

    SortedTerrainTypes.StableSort(
        [](const FTerrainType& A, const FTerrainType& B)
        {
            return A.HeightThreshold < B.HeightThreshold;
        }
    );

    for (int32 Index = 0; Index < Values.Num(); Index++)
    {
        const float TerrainHeight = Values[Index];

        // Fallback to the highest terrain region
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

bool FNoiseMap::IsValid() const
{
	const int64 Num = static_cast<int64>(Width) * Height;

	return Width > 0 && Height > 0 && Num <= MAX_int32 && Values.Num() == Num && Colors.Num() == Num;
}

int32 FNoiseMap::GetIndex(const int32 X, const int32 Y) const
{
	return Y * Width + X;
}

void FNoiseMap::SetValue(const int32 X, const int32 Y, const float InValue)
{
	if (!IsValidCoordinate(X, Y))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::SetValue - Invalid coordinate: (%d, %d)"), X, Y);
		return;
	}

	Values[GetIndex(X, Y)] = InValue;
}

void FNoiseMap::SetValueAndColor(const int32 X, const int32 Y, const float InValue, const FColor InColor)
{
	if (!IsValidCoordinate(X, Y))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::SetValueAndColor - Invalid coordinate: (%d, %d)"), X, Y);
		return;
	}

	const int32 Index = GetIndex(X, Y);

	Values[Index] = InValue;
	Colors[Index] = InColor;
}

FColor FNoiseMap::NoiseToColor(const float NoiseValue)
{
	const uint8 Gray = FMath::RoundToInt(FMath::Clamp(NoiseValue, 0.0f, 1.0f) * 255.0f);

	return FColor(Gray, Gray, Gray, 255);
}

void FNoiseMap::Normalize()
{
	if (!IsValid())
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::Normalize - Invalid noise map"));
		return;
	}

	float MinValue = TNumericLimits<float>::Max();
	float MaxValue = TNumericLimits<float>::Lowest();

	for (const float Value : Values)
	{
		MinValue = FMath::Min(MinValue, Value);
		MaxValue = FMath::Max(MaxValue, Value);
	}

	const float Range = MaxValue - MinValue;

	if (FMath::IsNearlyZero(Range))
	{
		Values.Init(0.5f, Values.Num());
		Colors.Init(NoiseToColor(0.5f), Colors.Num());

		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::Normalize - All values are the same"));
		return;
	}

	const float InvRange = 1.0f / Range;

	for (int32 Index = 0; Index < Values.Num(); Index++)
	{
		Values[Index] = (Values[Index] - MinValue) * InvRange;
		Colors[Index] = NoiseToColor(Values[Index]);
	}
}
