// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "NoiseNormalizeMode.h"
#include "Terrain/TerrainType.h"
#include "NoiseMap.generated.h"

class UTexture2D;

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FNoiseMapGenerationParameters
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    int32 Seed = 0;
    
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0001"))
    float Scale = 20.0f;
    
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1"))
    int32 Octaves = 1;
    
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float Persistence = 0.5f;
    
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1.0"))
    float Lacunarity = 2.0f;
    
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FVector2D Offset = FVector2D::ZeroVector;
    
    FNoiseMapGenerationParameters() = default;
    
    FNoiseMapGenerationParameters(const int32 InSeed,const float InScale,const int32 InOctaves,const float InPersistence,const float InLacunarity,const FVector2D InOffset)
        : Seed(InSeed), Scale(InScale), Octaves(InOctaves), Persistence(InPersistence), Lacunarity(InLacunarity), Offset(InOffset)
    {
        Validate();
    }
    
    void Validate()
    {
        Scale = FMath::Max(0.0001f, Scale);
        Octaves = FMath::Max(Octaves, 1);
        Persistence = FMath::Clamp(Persistence, 0.0f, 1.0f);
        Lacunarity = FMath::Max(Lacunarity, 1.0f);
    }
    
};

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

    static UTexture2D* GenerateNoiseTexture(const int32 MapWidth, const int32 MapHeight,
        const FNoiseMapGenerationParameters& InGenerationParameters);

    void GenerateColors();
    void GenerateColors(const TArray<FTerrainType>& TerrainTypes);

    bool IsValid() const;
    
    static constexpr int32 Padding = 1;

    int32 GetPaddedWidth() const { return Width + Padding * 2; }
    int32 GetPaddedHeight() const { return Height + Padding * 2; }

    bool IsValidPaddedCoordinate(int32 X, int32 Y) const;

private:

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