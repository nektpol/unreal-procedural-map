// Developed by Neko Creative Technologies
#include "Biomes/PWGBiomeSampler.h"
#include "Terrain/Surface/PWGTerrainHeightEvaluator.h"

UPWGBiomePalette::UPWGBiomePalette() : Biomes(Defaults())
{
}

TArray<FPWGBiomeRule> UPWGBiomePalette::Defaults()
{
	TArray<FPWGBiomeRule> Result;
	auto Add = [&Result](const TCHAR* Id, float Heat, float Wet, FColor Color, FLinearColor Tint) -> FPWGBiomeRule&
	{
		auto& Rule = Result.AddDefaulted_GetRef();
		Rule.Id = FName(Id);
		Rule.Temperature = Heat;
		Rule.Moisture = Wet;
		Rule.DebugColor = Color;
		Rule.GroundTint = Tint;
		return Rule;
	};
	Add(TEXT("TemperateGrassland"), .51f, .46f, FColor(154, 197, 83), FLinearColor(1.06f, 1.08f, .84f));
	Add(TEXT("TemperateWoodland"), .50f, .78f, FColor(40, 122, 70), FLinearColor(.60f, .85f, .76f));
	Add(TEXT("DryGrassland"), .63f, .21f, FColor(213, 158, 69), FLinearColor(1.65f, .99f, .53f));
	Add(TEXT("Desert"), .91f, .09f, FColor(255, 220, 152), FLinearColor(1.85f, .57f, .19f)).bDesertSurface = true;
	Add(TEXT("Tropical"), .87f, .76f, FColor(0, 174, 143), FLinearColor(.56f, 1.12f, .94f));
	Add(TEXT("Taiga"), .24f, .65f, FColor(54, 100, 129), FLinearColor(.65f, .89f, 1.25f));
	Add(TEXT("Tundra"), .10f, .26f, FColor(160, 155, 190), FLinearColor(1.86f, .34f, 1.38f)).bTundraSurface = true;
	auto& Alpine = Add(TEXT("Alpine"), .04f, .50f, FColor(231, 245, 255), FLinearColor(1.35f, 1.28f, 1.85f));
	Alpine.MinimumAltitude = 40.f;
	Alpine.bSnowSurface = true;
	Alpine.MoistureTolerance = .8f;
	Alpine.Weight = 1.5f;
	return Result;
}

FColor FPWGBiomeShading::VertexColor(const FVector& LocalVertex, float* OutDesertCoverage, float* OutSnowCoverage,
	float* OutTundraCoverage) const
{
	const auto Sample = Sampler.Evaluate(OriginCm + FVector2D(LocalVertex), (float(LocalVertex.Z) - WaterLevel) * .01f);
	if (OutTundraCoverage) *OutTundraCoverage = Strength > 0.f ? Sample.TundraCoverage : 0.f;
	if (OutSnowCoverage) *OutSnowCoverage = Strength > 0.f ? Sample.SnowCoverage : 0.f;
	if (OutDesertCoverage) *OutDesertCoverage = Strength > 0.f ? Sample.DesertCoverage : 0.f;
	if (Sample.Dominant == INDEX_NONE || Strength <= 0.f) return FColor::White;

	FLinearColor Tint = FLinearColor::Black;
	const auto& Rules = Sampler.GetRules();
	for (int32 I = 0; I < Rules.Num(); ++I)
	{
		Tint += Rules[I].GroundTint * Sample.Weights[I];
	}
	// The material decodes 2 * RGB - A. White is neutral on uncoloured meshes.
	Tint = FMath::Lerp(FLinearColor::White, Tint, FMath::Min(Strength, 1.f)) * .5f;
	Tint.A = 0.f;
	return Tint.ToFColor(false);
}

FPWGBiomeSampler::FPWGBiomeSampler(int32 WorldSeed, const FPWGClimateSettings& Settings, const TArray<FPWGBiomeRule>& Palette)
	: Climate(Settings)
{
	FRandomStream Random(int32(uint32(WorldSeed) + uint32(Settings.SeedOffset)));
	auto Offset = [&Random]()
	{
		const float X = Random.FRand() * 256.f;
		return FVector2D(X, Random.FRand() * 256.f);
	};
	HeatOffset = Offset();
	RainOffset = Offset();
	TSet<FName> Seen;
	for (const auto& Rule : Palette)
	{
		if (Rule.Id.IsNone() || Rule.Weight <= 0 || Seen.Contains(Rule.Id)) continue;
		Seen.Add(Rule.Id);
		Rules.Add(Rule);
	}
	if (Rules.IsEmpty()) Rules = UPWGBiomePalette::Defaults();
	Climate.RegionSize = FMath::Max(10.f, Climate.RegionSize);
	Climate.TransitionWidth = FMath::Max(1.f, Climate.TransitionWidth);
}

static float RegionalField(FVector2D P, FVector2D Offset)
{
	// Broad regions with a small amount of finer boundary variation.
	return .5f + .94f * FMath::PerlinNoise2D(P + Offset)
		+ .21f * FMath::PerlinNoise2D(P * 2.17 + Offset)
		+ .065f * FMath::PerlinNoise2D(P * 5.37 + Offset);
}

FPWGBiomeSample FPWGBiomeSampler::Evaluate(FVector2D WorldCm, float AltitudeMetres, TOptional<float> WaterInfluence) const
{
	FPWGBiomeSample Out;
	Out.AltitudeMetres = AltitudeMetres;
	const FVector2D P = WorldCm / (100.0 * Climate.RegionSize);
	float Heat = RegionalField(P, HeatOffset);
	if (Climate.Mode == EPWGClimateMode::LatitudeWithNoise)
	{
		const double Latitude = FMath::Abs(WorldCm.Y * .01 - Climate.EquatorY) / FMath::Max(1.f, Climate.EquatorToPole);
		Heat = FMath::Lerp(Heat, float(1.0 - FMath::Min(1.0, Latitude)), FMath::Clamp(Climate.LatitudeInfluence, 0.f, 1.f));
	}
	Out.Temperature = FMath::Clamp(Heat + Climate.TemperatureOffset - FMath::Max(0.f, AltitudeMetres) * Climate.AltitudeCooling * .01f, 0.f, 1.f);
	Out.Precipitation = FMath::Clamp(RegionalField(P, RainOffset) + Climate.PrecipitationOffset, 0.f, 1.f);
	const float RegionalMoisture = Out.Precipitation * (1.f - .18f * Out.Temperature);
	Out.Moisture = FMath::Lerp(RegionalMoisture, 1.f, FMath::Clamp(WaterInfluence.Get(0.f), 0.f, 1.f));

	// Classify the regional biome before any local water enrichment.
	const float Softness = FMath::Clamp(4.f * Climate.TransitionWidth / Climate.RegionSize, .01f, 4.f);
	float Best = -MAX_flt;
	for (const auto& Rule : Rules)
	{
		const float Suitability = FMath::SmoothStep(0.f, 10.f, AltitudeMetres - Rule.MinimumAltitude);
		const float Distance = FMath::Square((Out.Temperature - Rule.Temperature) / FMath::Max(.01f, Rule.TemperatureTolerance))
			+ FMath::Square((RegionalMoisture - Rule.Moisture) / FMath::Max(.01f, Rule.MoistureTolerance));
		const float Score = Suitability > 0 ? FMath::Loge(Rule.Weight * Suitability) - Distance / Softness : -MAX_flt;
		Out.Weights.Add(Score);
		Best = FMath::Max(Best, Score);
	}
	// Subtract the best score before exponentiation to avoid underflow in sparse palettes.
	float Sum = 0;
	float SnowWeight = 0;
	for (int32 I = 0; I < Rules.Num(); ++I)
	{
		float& W = Out.Weights[I];
		W = W == -MAX_flt ? 0.f : FMath::Exp(W - Best);
		Sum += W;
		if (Rules[I].bDesertSurface) Out.DesertWeight += W;
		if (Rules[I].bTundraSurface) Out.TundraWeight += W;
		if (Rules[I].bSnowSurface) SnowWeight += W;
		if (W <= 0) continue;
		if (Out.Dominant == INDEX_NONE || W > Out.Weights[Out.Dominant])
		{
			Out.Secondary = Out.Dominant;
			Out.Dominant = I;
		}
		else if (Out.Secondary == INDEX_NONE || W > Out.Weights[Out.Secondary]) Out.Secondary = I;
	}
	if (Sum > 0)
	{
		for (float& W : Out.Weights) W /= Sum;
		Out.DesertWeight /= Sum;
		Out.TundraWeight /= Sum;
		Out.TundraCoverage = FMath::SmoothStep(.09f, .52f, Out.TundraWeight);
		// Form patchy foothills before the alpine rule dominates. Keep gameplay weights intact.
		Out.SnowCoverage = FMath::SmoothStep(.025f, .50f, SnowWeight / Sum);
		// Boost broad transition zones where several rules compete, without colouring remote biomes.
		if (Out.DesertWeight > 0.f)
		{
			Out.DesertCoverage = FMath::SmoothStep(.07f, .34f, Out.DesertWeight)
				* FMath::SmoothStep(.2f, 1.f, Out.DesertWeight / Out.Weights[Out.Dominant]);
		}
	}
	return Out;
}

FColor FPWGBiomeSampler::BlendColor(const FPWGBiomeSample& Sample) const
{
	FLinearColor Color = FLinearColor::Transparent;
	for (int32 I = 0; I < Rules.Num(); ++I)
	{
		Color += FLinearColor::FromSRGBColor(Rules[I].DebugColor) * Sample.Weights[I];
	}
	return Sample.Dominant == INDEX_NONE ? FColor::Magenta : Color.ToFColorSRGB();
}

FPWGBiomeSample FPWGBiomePreview::Sample(FVector2D WorldCm) const
{
	// PWG's grid runs towards -Y. Sample the global grid at the same half-cell phase as chunk zero.
	const double Half = (MapSize - 1) * .5;
	const double X = WorldCm.X / CellCm + Half;
	const double Y = Half - WorldCm.Y / CellCm;
	const int32 IX = FMath::FloorToInt(X), IY = FMath::FloorToInt(Y);
	auto Height = [this](int32 U, int32 V)
	{
		const float Noise = Terrain.SampleNormalized(U, V, MapSize, MapSize);
		return bRegional ? Noise * HeightMultiplier : FPWGTerrainHeightEvaluator::EvaluateHeight(Noise, HeightMultiplier, HeightCurve);
	};
	const float Z = FMath::BiLerp(Height(IX,IY), Height(IX+1,IY), Height(IX,IY+1), Height(IX+1,IY+1), float(X-IX), float(Y-IY));
	return Biomes.Evaluate(WorldCm, (Z - WaterLevel) * .01f);
}
