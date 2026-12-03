// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "NoiseMapGenerationParameters.generated.h"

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