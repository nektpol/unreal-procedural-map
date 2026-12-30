// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Biomes/PWGBiomeSampler.h"
#include "Terrain/Surface/PWGSurfaceLibrary.h"
#include "Terrain/Geometry/PWGTerrainMeshData.h"
#include "NoiseMap/PWGNoiseMap.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGSurfaceBlendTest, "PWG.Generation.Surfaces.Blend",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGSurfaceBlendTest::RunTest(const FString& Parameters)
{
	auto* Lib = NewObject<UPWGSurfaceLibrary>();
	for (FName Key : TArray<FName>{TEXT("D"), TEXT("C"), TEXT("B"), TEXT("A"), TEXT("E")})
	{
		auto* Def = NewObject<UPWGSurfaceDefinition>();
		Lib->Surfaces.Add(Key, Def);
		auto& Pair = Lib->BuiltSlices.Add(Key);
		Pair.Primary = 2;
		Pair.Secondary = Key == TEXT("B") ? 3 : 2;
	}
	Lib->Fallback = Lib->Surfaces.FindChecked(TEXT("E"));
	Lib->BuiltFallback = Lib->BuiltSlices.FindChecked(TEXT("E"));
	TArray<FPWGBiomeRule> Rules;
	for (FName Key : TArray<FName>{TEXT("B"),TEXT("C"),TEXT("A"),TEXT("D"),TEXT("Alias"),TEXT("Missing")})
		Rules.AddDefaulted_GetRef().Id = Key;
	Rules[4].SurfaceId = TEXT("B");
	FPWGSurfaceBlendSettings Settings;
	Settings.CellsPerChunk = 7;
	auto Plan = FPWGSurfacePlan::Capture(Lib,Rules,Settings);
	if (!TestEqual(TEXT("Five keys share two texture sets"), Plan.Table.Num(),5)) return false;
	TestEqual(TEXT("Fallback mapping"), Plan.RuleIndices.Last(),4);
	TestEqual(TEXT("Id resolves by lexical key"), Plan.RuleIndices[0],1);
	TestEqual(TEXT("Disabled with no library"), FPWGSurfacePlan::Capture(nullptr,Rules,Settings).Cells,0);
	FNoiseMapGenerationParameters Params(117,80.f,4,.5f,2.f,FVector2D(0,0));
	FRichCurve Curve;
	Curve.AddKey(0,0);
	Curve.AddKey(1,1);
	const auto Noise = FNoiseMap::GenerateNoiseMap(33,33,Params);
	FPWGBiomeShading S{FPWGBiomeSampler(117,{},Rules),FVector2D::ZeroVector,1000,0,Plan};
	FPWGSurfaceGrid Grid;
	Grid.Build(S,Noise,100,10000,Curve);
	const auto Mix = Grid.Sample({.5,.5});
	if (!TestEqual(TEXT("Top four"),Mix.Num(),4)) return false;
	TestTrue(TEXT("Aliases merged before truncation"), Mix[0].SurfaceId == TEXT("B") && FMath::IsNearlyEqual(Mix[0].Weight,.4f,.001f));
	TestEqual(TEXT("Keep secondary slice"),Mix[0].SecondarySlice,3);
	TestEqual(TEXT("Stable tie"), Mix[1].SurfaceId,FName(TEXT("A")));
	TestTrue(TEXT("Outside grid"),Grid.Sample({1.01,0}).IsEmpty());
	for (const auto& Point : Grid.Points)
		TestEqual(TEXT("Packed normalization"), Point.Weights[0]+Point.Weights[1]+Point.Weights[2]+Point.Weights[3],255);
	// Opposite rankings on the two sides. Linear interpolation of indices would invent key C.
	Grid.Cells = 1;
	Grid.Points.SetNum(4);
	for (int32 I=0; I<4; ++I)
	{
		auto& P = Grid.Points[I];
		P = {};
		P.Indices[0] = I%2 ? 4 : 0;
		P.Indices[1] = I%2 ? 0 : 4;
		P.Weights[0] = 204;
		P.Weights[1] = 51;
	}
	const auto Mid = Grid.Sample({.5,.5});
	TestTrue(TEXT("Filter by key"), Mid.Num()==2 && Mid[0].SurfaceIndex==0 && Mid[1].SurfaceIndex==4 && Mid[0].Weight==.5f);

	// Independently generate different visual LODs from adjacent noise maps.
	Settings.MaxContributors = 2;
	Rules[0].MinimumAltitude = 22;
	Rules[1].Temperature = .8f;
	S.Sampler = FPWGBiomeSampler(117,{},Rules);
	S.Surfaces = FPWGSurfacePlan::Capture(Lib,Rules,Settings);
	FTerrainMeshData Left(Noise,100,10000,Curve,0);
	Left.SurfaceGrid.Build(S,Noise,100,10000,Curve);
	Params.Offset.X = 32;
	const auto Neighbor = FNoiseMap::GenerateNoiseMap(33,33,Params);
	S.OriginCm.X = 3200;
	FTerrainMeshData Right(Neighbor,100,10000,Curve,2);
	Right.SurfaceGrid.Build(S,Neighbor,100,10000,Curve);
	TestTrue(TEXT("Different LODs"),Left.GetVertices().Num()>Right.GetVertices().Num());
	for (int32 I=0; I<=32; ++I)
	{
		if (I<=Settings.CellsPerChunk)
		{
			const int32 N = Settings.CellsPerChunk+1;
			const auto& L = Left.SurfaceGrid.Points[I*N+N-1];
			const auto& R = Right.SurfaceGrid.Points[I*N];
			TestTrue(TEXT("Climate agrees across visual LODs"), L.Rain==R.Rain && L.Temperature==R.Temperature);
		}
		const auto A = Left.SurfaceGrid.Sample({1,I/32.});
		const auto B = Right.SurfaceGrid.Sample({0,I/32.});
		if (!TestTrue(TEXT("Both edges populated"), A.Num()>0 && A.Num()<=2 && A.Num()==B.Num())) return false;
		for (int32 J=0; J<A.Num(); ++J)
			TestTrue(TEXT("Identical shared border"), A[J].SurfaceIndex==B[J].SurfaceIndex && A[J].Weight==B[J].Weight);
	}
	Settings.CellsPerChunk = 0;
	TestEqual(TEXT("Explicit opt out"), FPWGSurfacePlan::Capture(Lib,Rules,Settings).Cells,0);
	return !HasAnyErrors();
}
#endif
