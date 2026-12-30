// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "NoiseMap/PWGNoiseMapGenerationParameters.h"
#include "NoiseMap/PWGNoiseNormalizeMode.h"
#include "Terrain/Surface/PWGTerrainType.h"
#include "PWGNoiseMap.generated.h"

class UTexture2D;
struct FTerrainProfilingContext;

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FNoiseMap
{
    GENERATED_BODY()

public:
    
    int32 GetWidth() const { return Width; }
    int32 GetHeight() const { return Height; }
    TArray<float> GetValues() const { return Values; }
    TArray<FColor> GetColors() const { return Colors; }
    const TArray<float>& GetValuesRef() const { return Values; }
    // Optional padded local heights after curve evaluation. Raw noise stays unchanged.
    bool HasModifiedHeights() const { return !ModifiedHeights.IsEmpty(); }
    bool UsesDetailedCollision() const { return bDetailedCollision; }
    int32 ResolveVisualLOD(int32 Requested) const { return FMath::Min(Requested, MaxVisualLOD); }

    // Rebuild from immutable source samples, never from the previous edit.
    FNoiseMap CopySource() const
    {
        FNoiseMap Result;
        Result.Width = Width;
        Result.Height = Height;
        Result.GenerationParameters = GenerationParameters;
        Result.NoiseNormalizeMode = NoiseNormalizeMode;
        Result.Values = Values;
        Result.Colors = Colors;
        return Result;
    }
    float ModifiedHeight(int32 X, int32 Y) const { return ModifiedHeights[GetPaddedIndex(X,Y)]; }
    const TArray<FColor>& GetColorsRef() const { return Colors; }
    const FNoiseMapGenerationParameters& GetGenerationParameters() const { return GenerationParameters;}
    
    // Default constructor
    FNoiseMap() = default;


    FNoiseMap(const int32 InWidth, const int32 InHeight, FNoiseMapGenerationParameters InGenerationParameters);

    
    bool IsValidCoordinate(const int32 X, const int32 Y) const;

    float Value(const int32 X, const int32 Y) const;
    float ColorValue(const int32 X, const int32 Y) const;

    FColor GetColor(const int32 X, const int32 Y) const;

    static FNoiseMap GenerateNoiseMap(const int32 MapWidth, const int32 MapHeight, 
        const FNoiseMapGenerationParameters& InGenerationParameters,
        const ENoiseNormalizeMode InNormalizeMode = ENoiseNormalizeMode::Global);
    
    UTexture2D* GenerateTexture(bool bSRGB = false) const;
    UTexture2D* GenerateTexture(bool bSRGB, const FTerrainProfilingContext& ProfilingContext) const;

    // Native chunk path: reuse a compatible non-streaming texture or allocate a replacement.
    UTexture2D* GenerateOrUpdateTexture(bool bSRGB, const FTerrainProfilingContext& ProfilingContext, UTexture2D* ReusableTexture) const;
    static void FlushPendingTextureUploads();

    static UTexture2D* GenerateNoiseTexture(const int32 MapWidth, const int32 MapHeight,
        const FNoiseMapGenerationParameters& InGenerationParameters);
    
    static FNoiseMap GenerateSamplingWindow(int32 MapWidth, int32 MapHeight, const FIntPoint& StartSample, 
        const FNoiseMapGenerationParameters& InGenerationParameters);

    void GenerateColors();
    void GenerateColors(const TArray<FTerrainType>& TerrainTypes);
    void GenerateColors(const TArray<FTerrainType>& TerrainTypes, const FTerrainProfilingContext& ProfilingContext);

    bool IsValid() const;
    
    static constexpr int32 Padding = 1;

    int32 GetPaddedWidth() const { return Width + Padding * 2; }
    int32 GetPaddedHeight() const { return Height + Padding * 2; }

    bool IsValidPaddedCoordinate(int32 X, int32 Y) const;
    bool IsValidSampleCoordinate(double X, double Y) const;
    bool TrySampleValue(double X, double Y, float& OutValue) const;
    
    uint64 GetValuesAllocatedBytes() const
    {
        return static_cast<uint64>(Values.GetAllocatedSize()) + ModifiedHeights.GetAllocatedSize();
    }

    uint64 GetColorsAllocatedBytes() const
    {
        return static_cast<uint64>(Colors.GetAllocatedSize());
    }

    uint64 GetAllocatedBytes() const
    {
        return GetValuesAllocatedBytes() + GetColorsAllocatedBytes();
    }

private:
    friend struct FPWGHeightEdits;
    TArray<float> ModifiedHeights;
    bool bDetailedCollision = false;
    int32 MaxVisualLOD = 6;

    UTexture2D* GenerateTextureInternal(bool bSRGB, const FTerrainProfilingContext& ProfilingContext, UTexture2D* ReusableTexture, bool bAllowResourceReuse) const;

    int32 GetIndex(const int32 X, const int32 Y) const;
    int32 GetPaddedIndex(int32 X, int32 Y) const;
    
    void SetValue(const int32 X, const int32 Y, const float InValue);
    void SetValueAndColor(const int32 X, const int32 Y, const float InValue, const FColor InColor);
    
    void Normalize(ENoiseNormalizeMode NormalizeMode);

    static FColor NoiseToColor(const float NoiseValue);

    UPROPERTY()
    TArray<float> Values;

    UPROPERTY()
    int32 Width = 0;

    UPROPERTY()
    int32 Height = 0;

    UPROPERTY()
    TArray<FColor> Colors;
    
    UPROPERTY()
    FNoiseMapGenerationParameters GenerationParameters;
    
    ENoiseNormalizeMode NoiseNormalizeMode = ENoiseNormalizeMode::Global;
};
