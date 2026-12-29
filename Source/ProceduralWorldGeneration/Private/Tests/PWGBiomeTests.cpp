// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS

#include "Biomes/PWGBiomeSampler.h"
#include "Misc/AutomationTest.h"
#include "NoiseMap/PWGNoiseMap.h"
#include "Terrain/Geometry/PWGTerrainMeshData.h"
#include "Terrain/Surface/PWGTerrainHeightEvaluator.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGClimateTest, "PWG.Generation.Biomes.Climate", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGClimateTest::RunTest(const FString& Parameters)
{
	FPWGClimateSettings Settings;
	TestTrue(TEXT("Noise is the default"), Settings.Mode == EPWGClimateMode::Noise);
	const FVector2D Point(-43725, 91657);
	const FPWGBiomeSampler Default(414, Settings, {});
	const auto Base = Default.Evaluate(Point, 0);
	const auto Wet = Default.Evaluate(Point, 0, 1.f);
	TestEqual(TEXT("River influence increases moisture"), Wet.Moisture, 1.f);
	TestEqual(TEXT("Rainfall independent of water"), Wet.Precipitation, Base.Precipitation);
	TestTrue(TEXT("Regional weights independent of water"), Wet.Weights == Base.Weights);
	TestTrue(TEXT("Repeatable weights"), FPWGBiomeSampler(414, Settings, {}).Evaluate(Point, 0).Weights == Base.Weights);
	TestTrue(TEXT("Different worlds"), FPWGBiomeSampler(415, Settings, {}).Evaluate(Point, 0).Weights != Base.Weights);
	Settings.RegionSize *= 2;
	Settings.TransitionWidth *= 2;
	TestTrue(TEXT("World scale controls region size"), FPWGBiomeSampler(414, Settings, {}).Evaluate(Point * 2, 0).Weights == Base.Weights);
	Settings.Mode = EPWGClimateMode::LatitudeWithNoise;
	Settings.LatitudeInfluence = 1;
	Settings.EquatorY = 500;
	const FPWGBiomeSampler Latitude(414, Settings, {});
	const FVector2D Equator(0, 50000);
	TestEqual(TEXT("Equator"), Latitude.Evaluate(Equator, 0).Temperature, 1.f);
	TestEqual(TEXT("Altitude cooling"), Latitude.Evaluate(Equator, 100).Temperature, .35f, .0001f);
	for (int32 Sign : {-1,1})
	{
		TestEqual(TEXT("Pole"), Latitude.Evaluate(Equator + FVector2D(0, Sign * 1000000), 0).Temperature, 0.f);
	}

	TSet<int32> Found;
	for (int32 Y = -30; Y <= 30; ++Y)
	{
		for (int32 X = -30; X <= 30; ++X)
		{
			const auto S = Default.Evaluate(FVector2D(X,Y) * 31700., X % 3 == 0 ? 85.f : 0.f);
			float Sum = 0;
			for (float W : S.Weights)
			{
				if (!(W >= 0 && W <= 1 && W <= S.Weights[S.Dominant])) return false;
				Sum += W;
			}
			if (!FMath::IsNearlyEqual(Sum, 1.f, .0001f)) return false;
			Found.Add(S.Dominant);
		}
	}
	TestEqual(TEXT("All eight defaults reachable"), Found.Num(), 8);
	auto Rules = UPWGBiomePalette::Defaults();
	Rules.SetNum(1);
	Rules[0].MinimumAltitude = 40.f;
	const FPWGBiomeSampler Restricted(414, Settings, Rules);
	TestEqual(TEXT("Excluded elevations have no dominant biome"), Restricted.Evaluate(Point, 0).Dominant, INDEX_NONE);
	TestEqual(TEXT("One eligible biome gets full weight"), Restricted.Evaluate(Point, 100).Weights[0], 1.f);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGBiomeGridTest, "PWG.Generation.Biomes.WorldGrid", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGBiomeGridTest::RunTest(const FString& Parameters)
{
	constexpr int32 N = 33;
	constexpr double Cell = 175;
	FNoiseMapGenerationParameters Noise(117, 80.f, 4, .5f, 2.f, FVector2D(13,-61));
	FRichCurve Curve;
	Curve.AddKey(0, .1f);
	Curve.AddKey(1, 1.f);
	for (bool bRegional : {false,true})
	{
		Noise.bUseRegionalTerrain = bRegional;
		Noise.RegionalTerrain.bUseBasins = true;
		FPWGBiomePreview Preview{FPWGBiomeSampler(Noise.Seed, {}, {}), FPWGTerrainNoiseSampler(Noise), Curve, N, Cell, 10000, 1000, bRegional};
		for (FIntPoint Coord : {FIntPoint(-1,-1), FIntPoint(0,-1), FIntPoint(0,0)})
		{
			auto Local = Noise;
			Local.Offset += FVector2D(Coord.X, -Coord.Y) * (N-1);
			const auto Map = FNoiseMap::GenerateNoiseMap(N,N,Local);
			for (int32 Step : {1,4,8})
			{
				for (int32 I = 0; I < N; I += Step)
				{
					for (double X : {0., 12.25, 32.})
					{
						const FVector2D XY = (FVector2D(Coord.X,Coord.Y) * (N-1) + FVector2D(X-16,16-I)) * Cell;
						float Height = 0;
						if (!FPWGTerrainHeightEvaluator::TrySampleHeight(Map, X, I, 10000, Curve, Height)) return false;
						const auto S = Preview.Sample(XY);
						TestEqual(TEXT("Preview matches actual chunk height"), S.AltitudeMetres, (Height-1000.f)*.01f, .0001f);
						TestEqual(TEXT("Same classification at every grid stride"), S.Dominant, Preview.Biomes.Evaluate(XY, (Height-1000.f)*.01f).Dominant);
					}
				}
			}
		}
	}
	return !HasAnyErrors();
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGBiomeGroundTest, "PWG.Generation.Biomes.GroundBlend", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGBiomeGroundTest::RunTest(const FString& Parameters)
{
	TArray<FPWGBiomeRule> Rules;
	Rules.SetNum(2);
	Rules[0].Id = TEXT("Warm");
	Rules[1].Id = TEXT("Cool");
	Rules[0].GroundTint = FLinearColor(2, 1, 0);
	Rules[1].GroundTint = FLinearColor(0, 1, 2);
	Rules[1].Weight = 3.f;
	FPWGBiomeShading Mix{FPWGBiomeSampler(17, {}, Rules), FVector2D::ZeroVector, 1000, 1};
	const FColor Color = Mix.VertexColor(FVector::ZeroVector);
	TestTrue(TEXT("Weighted linear RGB"), FMath::Abs(int32(Color.R)-64)<=1 && FMath::Abs(int32(Color.G)-128)<=1 && FMath::Abs(int32(Color.B)-191)<=1 && Color.A==0);
	for (auto& Rule : Rules) Rule.MinimumAltitude = 80;
	Mix.Sampler = FPWGBiomeSampler(17, {}, Rules);
	TestEqual(TEXT("No matching biome is neutral"), Mix.VertexColor(FVector::ZeroVector), FColor::White);

	FNoiseMapGenerationParameters Noise(117, 80.f, 4, .5f, 2.f, FVector2D(0,0));
	FRichCurve Curve;
	Curve.AddKey(0, 0);
	Curve.AddKey(1, 1);
	TMap<double,FColor> Edge;
	int32 Matches = 0;
	for (int32 X : {-1, 0})
	{
		Noise.Offset.X = X * 32;
		const auto Map = FNoiseMap::GenerateNoiseMap(33, 33, Noise);
		FTerrainMeshData Mesh(Map, 175.f, 10000.f, Curve, X == -1 ? 0 : 2);
		const auto Before = Mesh.GetVertices();
		FPWGBiomeShading Ground{FPWGBiomeSampler(117, {}, {}), FVector2D(X * 5600, 0), 1000, .75f};
		Mesh.ApplyBiomeShading(Ground);
		TestTrue(TEXT("Geometry unchanged"), Before == Mesh.GetVertices());
		if (!TestEqual(TEXT("Colour count"), Mesh.GetVertexColors().Num(), Before.Num())) return false;
		for (int32 I = 0; I < Before.Num(); ++I)
		{
			if (Before[I].X + Ground.OriginCm.X != -2800) continue;
			if (X == -1) Edge.Add(Before[I].Y, Mesh.GetVertexColors()[I]);
			else if (const auto* Other = Edge.Find(Before[I].Y))
			{
				TestEqual(TEXT("Same shared edge across LODs"), Mesh.GetVertexColors()[I], *Other);
				++Matches;
			}
		}
		Ground.Strength = 0;
		Mesh.ApplyBiomeShading(Ground);
		TestTrue(TEXT("Disabled skips colour stream"), Mesh.GetVertexColors().IsEmpty());
	}
	TestEqual(TEXT("Complete shared edge"), Matches, 33);
	return !HasAnyErrors();
}
#endif
