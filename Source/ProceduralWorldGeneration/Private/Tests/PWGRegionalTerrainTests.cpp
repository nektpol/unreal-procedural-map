// Developed by Neko Creative Technologies

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "NoiseMap/PWGNoiseMap.h"
#include "NoiseMap/PWGTerrainNoiseSampler.h"
#include "Terrain/Surface/PWGTerrainHeightEvaluator.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGRegionalTerrainTest, "PWG.Generation.RegionalTerrain", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGRegionalTerrainTest::RunTest(const FString& Parameters)
{
	constexpr int32 Size = 33;
	constexpr float HeightMultiplier = 10000.f;
	constexpr float Tolerance = 0.00001f;

	FNoiseMapGenerationParameters Settings(0, 80.f, 4, 0.5f, 2.f, FVector2D::ZeroVector);
	const FNoiseMap Legacy = FNoiseMap::GenerateNoiseMap(Size, Size, Settings);
	if (!TestTrue(TEXT("Legacy map valid"), Legacy.IsValid())) return false;

	const FPWGTerrainNoiseSampler LegacySampler(Settings);
	FRichCurve Curve;
	Curve.AddKey(0.f, 0.35f);
	Curve.AddKey(1.f, 0.35f);
	const float LegacyNoise = Legacy.Value(8, 12);
	TestTrue(TEXT("Legacy normalization preserved"), FMath::IsNearlyEqual(LegacyNoise, LegacySampler.NormalizeValue(LegacySampler.SampleRaw(8, 12, Size, Size)), Tolerance));
	TestTrue(TEXT("Legacy curve retained"), FMath::IsNearlyEqual(FPWGTerrainHeightEvaluator::EvaluateSampleHeight(Legacy, 8, 12, HeightMultiplier, Curve), LegacyNoise * HeightMultiplier * Curve.Eval(LegacyNoise), 0.01f));

	Settings.bUseRegionalTerrain = true;
	const FNoiseMap A = FNoiseMap::GenerateNoiseMap(Size, Size, Settings);
	const FNoiseMap Repeat = FNoiseMap::GenerateNoiseMap(Size, Size, Settings);
	const FNoiseMap LocalRequest = FNoiseMap::GenerateNoiseMap(Size, Size, Settings, ENoiseNormalizeMode::Local);
	FNoiseMapGenerationParameters EastSettings = Settings;
	EastSettings.Offset.X += Size - 1;
	FNoiseMapGenerationParameters NorthSettings = Settings;
	NorthSettings.Offset.Y -= Size - 1;
	const FNoiseMap East = FNoiseMap::GenerateNoiseMap(Size, Size, EastSettings);
	const FNoiseMap North = FNoiseMap::GenerateNoiseMap(Size, Size, NorthSettings);
	const FIntPoint StartSample(8, 12);
	const FNoiseMap Window = FNoiseMap::GenerateSamplingWindow(Size, Size, StartSample, Settings);
	if (!TestTrue(TEXT("Regional maps and window valid"), A.IsValid() && Repeat.IsValid() && LocalRequest.IsValid() && East.IsValid() && North.IsValid() && Window.IsValid())) return false;

	TestTrue(TEXT("Deterministic regional generation"), A.GetValuesRef() == Repeat.GetValuesRef());
	TestTrue(TEXT("Regional mode always globally normalized"), A.GetValuesRef() == LocalRequest.GetValuesRef());
	bool bSeamless = true;
	for (int32 I = -1; I <= Size; ++I)
	{
		for (int32 D = -1; D <= 1; ++D)
		{
			bSeamless &= FMath::IsNearlyEqual(A.Value(Size - 1 + D, I), East.Value(D, I), Tolerance);
			bSeamless &= FMath::IsNearlyEqual(A.Value(I, D), North.Value(I, Size - 1 + D), Tolerance);
		}
	}
	TestTrue(TEXT("Adjacent chunk boundaries and padding agree"), bSeamless);

	bool bWindowMatches = true;
	for (int32 Y = -1; Y <= 2; ++Y)
	{
		for (int32 X = -1; X <= 2; ++X)
		{
			bWindowMatches &= FMath::IsNearlyEqual(Window.Value(X, Y), A.Value(StartSample.X + X, StartSample.Y + Y), Tolerance);
		}
	}
	TestTrue(TEXT("Unloaded sampling window agrees with chunk"), bWindowMatches);
	TestTrue(TEXT("Regional elevation bypasses legacy curve"), FMath::IsNearlyEqual(FPWGTerrainHeightEvaluator::EvaluateSampleHeight(A, 8, 12, HeightMultiplier, Curve), A.Value(8, 12) * HeightMultiplier, 0.01f));

	Settings.RegionalTerrain.BaseRelief = 0.f;
	Settings.RegionalTerrain.MountainHeight = 0.f;
	const FNoiseMap Flat = FNoiseMap::GenerateNoiseMap(Size, Size, Settings);
	if (!TestTrue(TEXT("Flat regional map valid"), Flat.IsValid())) return false;
	bool bFlat = true;
	for (const float Value : Flat.GetValuesRef())
	{
		bFlat &= FMath::IsNearlyEqual(Value, Settings.RegionalTerrain.BaseElevation, Tolerance);
	}
	TestTrue(TEXT("Zero relief and mountain height produce a flat field"), bFlat);
	return true;
}

#endif
