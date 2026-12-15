// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "PWGNoiseMapGenerationParameters.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGRegionalTerrainParameters
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", ClampMax = "1.0", ToolTip = "Normalized elevation at the center of the base terrain noise range."))
	float BaseElevation = 0.20f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", ClampMax = "1.0", ToolTip = "Full normalized elevation range of the base terrain before clamping. Actual noise usually spans a smaller range."))
	float BaseRelief = 0.18f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0001", ToolTip = "Mountain region noise scale in sample units. Higher values produce broader mountain regions."))
	float MountainRegionScale = 1200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1", ClampMax = "8", ToolTip = "Number of octaves used to define mountain regions."))
	int32 MountainRegionOctaves = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", ClampMax = "0.999", ToolTip = "Normalized region noise at which mountains begin to appear. Higher values generally reduce mountain coverage."))
	float MountainRegionStart = 0.54f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.001", ClampMax = "1.0", ToolTip = "Normalized region noise at which the mountain mask reaches full strength. Must exceed MountainRegionStart."))
	float MountainRegionEnd = 0.67f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0001", ToolTip = "Mountain shape noise scale in sample units, independent of the region scale."))
	float MountainShapeScale = 220.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1", ClampMax = "8", ToolTip = "Number of octaves used to shape mountain peaks and valleys."))
	int32 MountainShapeOctaves = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", ClampMax = "1.0", ToolTip = "Maximum normalized mountain contribution before the final elevation is clamped. Multiply by HeightMultiplier to obtain its maximum physical contribution."))
	float MountainHeight = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Basins", meta = (ToolTip = "Enables independent regional depressions. Disabled preserves Stage 8.1 regional elevations exactly. Only used in regional terrain mode."))
	bool bUseBasins = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Basins", meta = (EditCondition = "bUseBasins", ClampMin = "0.0001", ToolTip = "Basin region noise scale in sample units. Higher values produce broader depressions."))
	float BasinRegionScale = 800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Basins", meta = (EditCondition = "bUseBasins", ClampMin = "1", ClampMax = "8", ToolTip = "Number of octaves used to define basin shapes. Lower values favor broad smooth depressions."))
	int32 BasinRegionOctaves = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Basins", meta = (EditCondition = "bUseBasins", ClampMin = "0.0", ClampMax = "0.999", ToolTip = "Normalized basin noise at which depressions begin. Higher values generally reduce basin coverage."))
	float BasinRegionStart = 0.52f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Basins", meta = (EditCondition = "bUseBasins", ClampMin = "0.001", ClampMax = "1.0", ToolTip = "Normalized basin noise at which depressions reach full strength. Must exceed BasinRegionStart."))
	float BasinRegionEnd = 0.64f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Basins", meta = (EditCondition = "bUseBasins", ClampMin = "0.0", ClampMax = "1.0", ToolTip = "Maximum normalized elevation removed by a basin before mountain protection and clamping. Multiply by HeightMultiplier for local depth in Unreal units."))
	float BasinDepth = 0.18f;

	void Validate()
	{
		BaseElevation = FMath::Clamp(FMath::IsFinite(BaseElevation) ? BaseElevation : 0.20f, 0.f, 1.f);
		BaseRelief = FMath::Clamp(FMath::IsFinite(BaseRelief) ? BaseRelief : 0.18f, 0.f, 1.f);
		MountainRegionScale = FMath::Max(FMath::IsFinite(MountainRegionScale) ? MountainRegionScale : 1200.f, 0.0001f);
		MountainRegionOctaves = FMath::Clamp(MountainRegionOctaves, 1, 8);
		MountainRegionStart = FMath::Clamp(FMath::IsFinite(MountainRegionStart) ? MountainRegionStart : 0.54f, 0.f, 0.999f);
		MountainRegionEnd = FMath::Clamp(FMath::IsFinite(MountainRegionEnd) ? MountainRegionEnd : 0.67f, MountainRegionStart + 0.001f, 1.f);
		MountainShapeScale = FMath::Max(FMath::IsFinite(MountainShapeScale) ? MountainShapeScale : 220.f, 0.0001f);
		MountainShapeOctaves = FMath::Clamp(MountainShapeOctaves, 1, 8);
		MountainHeight = FMath::Clamp(FMath::IsFinite(MountainHeight) ? MountainHeight : 0.75f, 0.f, 1.f);
		BasinRegionScale = FMath::Max(FMath::IsFinite(BasinRegionScale) ? BasinRegionScale : 800.f, 0.0001f);
		BasinRegionOctaves = FMath::Clamp(BasinRegionOctaves, 1, 8);
		BasinRegionStart = FMath::Clamp(FMath::IsFinite(BasinRegionStart) ? BasinRegionStart : 0.52f, 0.f, 0.999f);
		BasinRegionEnd = FMath::Clamp(FMath::IsFinite(BasinRegionEnd) ? BasinRegionEnd : 0.64f, BasinRegionStart + 0.001f, 1.f);
		BasinDepth = FMath::Clamp(FMath::IsFinite(BasinDepth) ? BasinDepth : 0.18f, 0.f, 1.f);
	}
};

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
    
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Regional Terrain", meta = (ToolTip = "Enables regional elevation generation. Disabled preserves the original noise and height-curve behavior. Regional mode uses global normalization and bypasses the legacy height curve."))
	bool bUseRegionalTerrain = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Regional Terrain", meta = (EditCondition = "bUseRegionalTerrain", ToolTip = "Controls base elevation, mountains and optional basins. All layers share the main persistence, lacunarity and sample offset."))
	FPWGRegionalTerrainParameters RegionalTerrain;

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
		RegionalTerrain.Validate();
	}
    
};
