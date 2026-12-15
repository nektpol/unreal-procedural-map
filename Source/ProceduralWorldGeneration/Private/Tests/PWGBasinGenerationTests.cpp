// Developed by Neko Creative Technologies

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "NoiseMap/PWGNoiseMap.h"
#include "NoiseMap/PWGTerrainNoiseSampler.h"
#include "Terrain/Surface/PWGTerrainHeightEvaluator.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGBasinGenerationTest, "PWG.Generation.BasinGeneration", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGBasinGenerationTest::RunTest(const FString& Parameters)
{
	constexpr int32 Size = 33;
	constexpr float Tolerance = 0.00001f;
	FNoiseMapGenerationParameters Settings(0, 80.f, 4, 0.5f, 2.f, FVector2D::ZeroVector);

	const FNoiseMap Legacy = FNoiseMap::GenerateNoiseMap(Size, Size, Settings);
	Settings.RegionalTerrain.bUseBasins = true;
	const FNoiseMap LegacyWithBasins = FNoiseMap::GenerateNoiseMap(Size, Size, Settings);
	if (!TestTrue(TEXT("Legacy maps valid"), Legacy.IsValid() && LegacyWithBasins.IsValid())) return false;
	TestTrue(TEXT("Basin switch does not affect legacy mode"), Legacy.GetValuesRef() == LegacyWithBasins.GetValuesRef());

	Settings.bUseRegionalTerrain = true;
	Settings.RegionalTerrain.bUseBasins = false;
	const FNoiseMap Regional = FNoiseMap::GenerateNoiseMap(Size, Size, Settings);
	FNoiseMapGenerationParameters ZeroDepthSettings = Settings;
	ZeroDepthSettings.RegionalTerrain.bUseBasins = true;
	ZeroDepthSettings.RegionalTerrain.BasinDepth = 0.f;
	const FNoiseMap ZeroDepth = FNoiseMap::GenerateNoiseMap(Size, Size, ZeroDepthSettings);
	if (!TestTrue(TEXT("Regional control maps valid"), Regional.IsValid() && ZeroDepth.IsValid())) return false;
	TestTrue(TEXT("Zero basin depth exactly preserves regional terrain"), Regional.GetValuesRef() == ZeroDepth.GetValuesRef());

	// Force broad basins for a reliable functional test rather than relying on
	// a small sample of the default world to happen to intersect a basin.
	Settings.RegionalTerrain.BaseElevation = 0.4f;
	Settings.RegionalTerrain.BaseRelief = 0.f;
	Settings.RegionalTerrain.MountainHeight = 0.f;
	Settings.RegionalTerrain.bUseBasins = true;
	Settings.RegionalTerrain.BasinRegionStart = 0.f;
	Settings.RegionalTerrain.BasinRegionEnd = 0.001f;
	Settings.RegionalTerrain.BasinDepth = 0.15f;
	const FNoiseMap Basin = FNoiseMap::GenerateNoiseMap(Size, Size, Settings);
	if (!TestTrue(TEXT("Controlled basin valid"), Basin.IsValid())) return false;
	bool bDepthValid = true;
	bool bHasDepression = false;
	for (const float Value : Basin.GetValuesRef())
	{
		bDepthValid &= FMath::IsFinite(Value) && Value >= 0.25f - Tolerance && Value <= 0.4f + Tolerance;
		bHasDepression |= Value < 0.4f - Tolerance;
	}
	TestTrue(TEXT("Basins only lower terrain within configured depth"), bDepthValid && bHasDepression);

	// Force a strong mountain region, then verify protection against the basin.
	Settings.RegionalTerrain.MountainHeight = 0.3f;
	Settings.RegionalTerrain.MountainRegionStart = 0.f;
	Settings.RegionalTerrain.MountainRegionEnd = 0.001f;
	const FNoiseMap Protected = FNoiseMap::GenerateNoiseMap(Size, Size, Settings);
	FNoiseMapGenerationParameters MountainOnlySettings = Settings;
	MountainOnlySettings.RegionalTerrain.bUseBasins = false;
	const FNoiseMap MountainOnly = FNoiseMap::GenerateNoiseMap(Size, Size, MountainOnlySettings);
	if (!TestTrue(TEXT("Mountain control maps valid"), Protected.IsValid() && MountainOnly.IsValid())) return false;
	TestTrue(TEXT("Fully masked mountains are protected"), Protected.GetValuesRef() == MountainOnly.GetValuesRef());

	// Exercise nonconstant basin noise, both chunk axes and unloaded sampling.
	Settings.RegionalTerrain = FPWGRegionalTerrainParameters();
	Settings.RegionalTerrain.bUseBasins = true;
	Settings.RegionalTerrain.BasinRegionScale = 20.f;
	Settings.RegionalTerrain.BasinRegionStart = 0.2f;
	Settings.RegionalTerrain.BasinRegionEnd = 0.8f;
	Settings.RegionalTerrain.MountainHeight = 0.f;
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
	if (!TestTrue(TEXT("Basin maps and window valid"), A.IsValid() && Repeat.IsValid() && LocalRequest.IsValid() && East.IsValid() && North.IsValid() && Window.IsValid())) return false;
	TestTrue(TEXT("Deterministic basin generation"), A.GetValuesRef() == Repeat.GetValuesRef());
	TestTrue(TEXT("Basins preserve global normalization"), A.GetValuesRef() == LocalRequest.GetValuesRef());
	bool bSeamless = true;
	for (int32 I = -1; I <= Size; ++I)
	{
		for (int32 D = -1; D <= 1; ++D)
		{
			bSeamless &= FMath::IsNearlyEqual(A.Value(Size - 1 + D, I), East.Value(D, I), Tolerance);
			bSeamless &= FMath::IsNearlyEqual(A.Value(I, D), North.Value(I, Size - 1 + D), Tolerance);
		}
	}
	TestTrue(TEXT("Basin chunk boundaries and padding agree"), bSeamless);
	bool bWindowMatches = true;
	for (int32 Y = -1; Y <= 2; ++Y)
	{
		for (int32 X = -1; X <= 2; ++X)
		{
			bWindowMatches &= FMath::IsNearlyEqual(Window.Value(X, Y), A.Value(StartSample.X + X, StartSample.Y + Y), Tolerance);
		}
	}
	TestTrue(TEXT("Unloaded basin sampling matches chunk"), bWindowMatches);
	FRichCurve Curve;
	Curve.AddKey(0.f, 0.35f);
	Curve.AddKey(1.f, 0.35f);
	TestTrue(TEXT("Basin elevation bypasses legacy curve"), FMath::IsNearlyEqual(FPWGTerrainHeightEvaluator::EvaluateSampleHeight(A, 8, 12, 10000.f, Curve), A.Value(8, 12) * 10000.f, 0.01f));
	return true;
}

#endif
