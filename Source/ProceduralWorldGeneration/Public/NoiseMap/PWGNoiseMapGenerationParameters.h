// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "PWGNoiseMapGenerationParameters.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FNoiseMapGenerationParameters
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ToolTip = "Random seed for the octave offsets. The same seed and noise settings reproduce the same terrain."))
	int32 Seed = 0;
    
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "0.0001", ToolTip = "Controls noise feature size. Higher values produce broader features."))
	float Scale = 20.0f;
    
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "1", ToolTip = "Number of noise layers combined to generate terrain. Additional octaves add detail."))
	int32 Octaves = 1;
    
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "0.0", ClampMax = "1.0",
			ToolTip = "Amplitude multiplier from one octave to the next. Lower values reduce the influence of finer layers."))
	float Persistence = 0.5f;
    
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "1.0",
			ToolTip = "Frequency multiplier from one octave to the next. Higher values increase the frequency of finer layers."))
	float Lacunarity = 2.0f;
    
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ToolTip = "XY shift applied to noise sampling, in sample units."))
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