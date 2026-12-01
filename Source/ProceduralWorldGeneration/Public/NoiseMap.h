// Developed by Neko Creative technologies

#pragma once

#include "CoreMinimal.h"
#include "Engine/Texture2D.h"
#include "NoiseMap.generated.h"

USTRUCT(BlueprintType)
struct FNoiseMap
{
    GENERATED_BODY()

public:

    int32 GetWidth() const { return Width; }
    int32 GetHeight() const { return Height; }

    TArray<float> GetValues() const { return Values; }
    TArray<FColor> GetColors() const { return Colors; }

    const TArray<float>& GetValuesRef() const { return Values; }
    const TArray<FColor>& GetColorsRef() const { return Colors; }

    // Default constructor
    FNoiseMap() = default;

    // Empty initialized noise map
    FNoiseMap(const int32 InWidth, const int32 InHeight)
    {
        const int64 Num = static_cast<int64>(InWidth) * InHeight;

        if (InWidth <= 0 || InHeight <= 0 || Num > MAX_int32)
        {
            return;
        }

        Width = InWidth;
        Height = InHeight;

        Values.Init(0.0f, static_cast<int32>(Num));
        Colors.Init(FColor::Black, static_cast<int32>(Num));
    }

    // Noise map from existing values
    FNoiseMap(
        const int32 InWidth,
        const int32 InHeight,
        TArray<float> InValues)
    {
        const int64 Num = static_cast<int64>(InWidth) * InHeight;

        if (InWidth <= 0 || InHeight <= 0 ||
            Num > MAX_int32 || InValues.Num() != Num)
        {
            return;
        }

        Width = InWidth;
        Height = InHeight;

        Values = MoveTemp(InValues);

        GenerateColors();
    }

    // Noise map from existing values and colors
    FNoiseMap(
        const int32 InWidth,
        const int32 InHeight,
        TArray<float> InValues,
        TArray<FColor> InColors)
    {
        const int64 Num = static_cast<int64>(InWidth) * InHeight;

        if (InWidth <= 0 || InHeight <= 0 ||
            Num > MAX_int32 ||
            InValues.Num() != Num ||
            InColors.Num() != Num)
        {
            return;
        }

        Width = InWidth;
        Height = InHeight;

        Values = MoveTemp(InValues);
        Colors = MoveTemp(InColors);
    }

    bool IsValidCoordinate(const int32 X, const int32 Y) const
    {
        return X >= 0 && X < Width &&
               Y >= 0 && Y < Height;
    }

    float Value(const int32 X, const int32 Y) const
    {
        if (!IsValidCoordinate(X, Y))
        {
            return 0.0f;
        }

        return Values[GetIndex(X, Y)];
    }

    float ColorValue(const int32 X, const int32 Y) const
    {
        if (!IsValidCoordinate(X, Y))
        {
            return 0.0f;
        }

        return Colors[GetIndex(X, Y)].R / 255.0f;
    }

    FColor GetColor(const int32 X, const int32 Y) const
    {
        if (!IsValidCoordinate(X, Y))
        {
            return FColor::Black;
        }

        return Colors[GetIndex(X, Y)];
    }

    static FNoiseMap GenerateNoiseMap(
        const int32 MapWidth,
        const int32 MapHeight,
        const float Scale)
    {
        FNoiseMap NoiseMap(MapWidth, MapHeight);

        if (!NoiseMap.IsValid())
        {
            return FNoiseMap();
        }

        const float ClampedScale = FMath::Max(Scale, 0.0001f);

        for (int32 Y = 0; Y < MapHeight; Y++)
        {
            for (int32 X = 0; X < MapWidth; X++)
            {
                const float SampleX = X / ClampedScale;
                const float SampleY = Y / ClampedScale;

                const float PerlinValue = FMath::PerlinNoise2D(
                    FVector2D(SampleX, SampleY)
                );

                const float NoiseValue = (PerlinValue + 1.0f) * 0.5f;

                NoiseMap.SetValueAndColor(
                    X,
                    Y,
                    NoiseValue,
                    NoiseToColor(NoiseValue)
                );
            }
        }

        return NoiseMap;
    }

    UTexture2D* GenerateTexture() const
    {
        if (!IsValid() || !IsInGameThread())
        {
            return nullptr;
        }

        const TConstArrayView64<uint8> ImageData(
            reinterpret_cast<const uint8*>(Colors.GetData()),
            static_cast<int64>(Colors.Num()) * sizeof(FColor)
        );

        UTexture2D* Texture = UTexture2D::CreateTransient(
            Width,
            Height,
            PF_B8G8R8A8,
            NAME_None,
            ImageData
        );

        if (!Texture)
        {
            return nullptr;
        }

        Texture->SRGB = false;
        Texture->Filter = TF_Nearest;

        Texture->AddressX = TA_Clamp;
        Texture->AddressY = TA_Clamp;

        Texture->UpdateResource();

        return Texture;
    }

    static UTexture2D* GenerateNoiseTexture(
        const int32 MapWidth,
        const int32 MapHeight,
        const float Scale)
    {
        const FNoiseMap NoiseMap = GenerateNoiseMap(
            MapWidth,
            MapHeight,
            Scale
        );

        return NoiseMap.GenerateTexture();
    }

    void GenerateColors()
    {
        Colors.SetNumUninitialized(Values.Num());

        for (int32 Index = 0; Index < Values.Num(); Index++)
        {
            Colors[Index] = NoiseToColor(Values[Index]);
        }
    }

    bool IsValid() const
    {
        const int64 Num = static_cast<int64>(Width) * Height;

        return Width > 0 &&
               Height > 0 &&
               Num <= MAX_int32 &&
               Values.Num() == Num &&
               Colors.Num() == Num;
    }

private:

    int32 GetIndex(const int32 X, const int32 Y) const
    {
        return Y * Width + X;
    }

    void SetValue(
        const int32 X,
        const int32 Y,
        const float InValue)
    {
        if (!IsValidCoordinate(X, Y))
        {
            return;
        }

        Values[GetIndex(X, Y)] = InValue;
    }

    void SetValueAndColor(
        const int32 X,
        const int32 Y,
        const float InValue,
        const FColor InColor)
    {
        if (!IsValidCoordinate(X, Y))
        {
            return;
        }

        const int32 Index = GetIndex(X, Y);

        Values[Index] = InValue;
        Colors[Index] = InColor;
    }

    static FColor NoiseToColor(const float NoiseValue)
    {
        const uint8 Gray = FMath::RoundToInt(
            FMath::Clamp(NoiseValue, 0.0f, 1.0f) * 255.0f
        );

        return FColor(Gray, Gray, Gray, 255);
    }

    UPROPERTY()
    TArray<float> Values;

    UPROPERTY()
    int32 Width = 0;

    UPROPERTY()
    int32 Height = 0;

    UPROPERTY()
    TArray<FColor> Colors;
};