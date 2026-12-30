// Developed by Neko Creative Technologies
#pragma once

#include "Biomes/PWGBiomeSettings.h"
#include "Terrain/Surface/PWGSurfaceBlend.h"
#include "NoiseMap/PWGTerrainNoiseSampler.h"
#include "Curves/RichCurve.h"

struct FPWGBiomeSample
{
	float Temperature = 0;
	float Precipitation = 0;
	float Moisture = 0;
	float AltitudeMetres = 0;
	float DesertWeight = 0;
	float DesertCoverage = 0;
	float SnowCoverage = 0;
	float TundraWeight = 0;
	float TundraCoverage = 0;
	int32 Dominant = INDEX_NONE;
	int32 Secondary = INDEX_NONE;
	/** Normalized weights indexed by the sampler's rules. */
	TArray<float, TInlineAllocator<8>> Weights;
};

/** Value-only snapshot for evaluating climate on any thread, including outside loaded chunks. */
class PROCEDURALWORLDGENERATION_API FPWGBiomeSampler
{
public:
	FPWGBiomeSampler(int32 WorldSeed, const FPWGClimateSettings& Settings, const TArray<FPWGBiomeRule>& Palette);
	/** Water influence is optional. It affects local moisture only, never rainfall. */
	FPWGBiomeSample Evaluate(FVector2D WorldCm, float AltitudeMetres, TOptional<float> WaterInfluence = {}) const;
	const TArray<FPWGBiomeRule>& GetRules() const { return Rules; }
	FColor BlendColor(const FPWGBiomeSample& Sample) const;

private:
	FPWGClimateSettings Climate;
	TArray<FPWGBiomeRule> Rules;
	FVector2D HeatOffset;
	FVector2D RainOffset;
};

/** Immutable mesh worker inputs. No actor or asset access on the worker. */
struct PROCEDURALWORLDGENERATION_API FPWGBiomeShading
{
	FPWGBiomeSampler Sampler;
	FVector2D OriginCm;
	float WaterLevel;
	float Strength;
	FPWGSurfacePlan Surfaces = {};

	FColor VertexColor(const FVector& LocalVertex, float* OutDesertCoverage = nullptr, float* OutSnowCoverage = nullptr,
		float* OutTundraCoverage = nullptr) const;
};

/** Terrain and climate inputs copied on the game thread for the debug atlas. */
struct PROCEDURALWORLDGENERATION_API FPWGBiomePreview
{
	FPWGBiomeSampler Biomes;
	FPWGTerrainNoiseSampler Terrain;
	FRichCurve HeightCurve;
	int32 MapSize;
	double CellCm;
	float HeightMultiplier;
	float WaterLevel;
	bool bRegional;

	FPWGBiomeSample Sample(FVector2D WorldCm) const;
};
