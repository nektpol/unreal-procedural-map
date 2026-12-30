// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Texture2D.h"
#include "Engine/Texture2DArray.h"
#include "ImageCore.h"
#include "Terrain/Surface/PWGSurfaceLibrary.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGSurfaceArraysTest, "PWG.Generation.Surfaces.Arrays",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGSurfaceArraysTest::RunTest(const FString& Parameters)
{
	const FString Root = TEXT("/Game/PWGTest_") + FGuid::NewGuid().ToString();
	auto* Pkg = CreatePackage(*(Root + TEXT("/Library")));
	auto* Lib = NewObject<UPWGSurfaceLibrary>(Pkg, TEXT("Library"), RF_Public);
	Lib->ArrayResolution = 64;
	auto* A = NewObject<UPWGSurfaceDefinition>(Pkg);
	auto* B = NewObject<UPWGSurfaceDefinition>(Pkg);
	auto* Color = NewObject<UTexture2D>(Pkg);
	TArray<FColor> Pixels;
	Pixels.Init(FColor(120,80,40), 32*32);
	Color->Source.Init(32,32,1,1,TSF_BGRA8,reinterpret_cast<uint8*>(Pixels.GetData()));
	Color->SRGB = true;
	A->Primary.BaseColor = Color;
	A->Roughness = .4f;
	B->Primary.BaseColor = Color;
	B->Roughness = .8f;
	B->Secondary = B->Primary;
	Lib->Surfaces.Add(TEXT("Z"), B);
	Lib->Surfaces.Add(TEXT("A"), A);
	Lib->Fallback = A;
	TestTrue(TEXT("Dry run"), Lib->PrepareTextureArrays(false));
	TestNull(TEXT("Dry run creates no assets"), Lib->BaseColorArray.Get());
	if (!TestTrue(*Lib->GetName(), Lib->PrepareTextureArrays(true)))
	{
		AddError(Lib->ArrayBuildReport);
		return false;
	}
	TestEqual(TEXT("Sorted first"), Lib->BuiltSlices.FindChecked(TEXT("A")).Primary, 0);
	TestEqual(TEXT("Roughness differentiates slices"), Lib->BuiltSlices.FindChecked(TEXT("Z")).Primary, 1);
	TestEqual(TEXT("Secondary reuses slice"), Lib->BuiltSlices.FindChecked(TEXT("Z")).Secondary, 1);
	TestEqual(TEXT("Fallback reuses slice"), Lib->BuiltFallback.Primary, 0);
	auto* Original = Lib->BaseColorArray.Get();
	TestTrue(TEXT("Repeat build"), Lib->PrepareTextureArrays(true));
	TestTrue(TEXT("Stable references"), Original == Lib->BaseColorArray.Get());
	FImage Image;
	for (auto* Array : {Original, Lib->NormalArray.Get(), Lib->PackedARHArray.Get()})
	{
		TestEqual(TEXT("Aligned"), Array->Source.GetNumSlices(), 2);
		TestEqual(TEXT("Resampled"), int32(Array->Source.GetSizeX()), 64);
		TestEqual(TEXT("Gamma"), bool(Array->SRGB), Array == Original);
		if (TestTrue(TEXT("Readable"), Array->Source.GetMipImage(Image,0)))
		{
			const auto Pixel = Image.AsBGRA8()[0];
			if (Array == Lib->NormalArray.Get()) TestTrue(TEXT("Flat"), Pixel == FColor(128,128,255));
			if (Array == Lib->PackedARHArray.Get()) TestTrue(TEXT("Neutral ARH"), Pixel == FColor(255,102,128));
		}
	}
	const auto Before = Original->Source.GetId();
	B->Secondary.Normal = Color;
	TestFalse(TEXT("Reject colour as normal"), Lib->PrepareTextureArrays(true));
	TestTrue(TEXT("Actionable error"), Lib->ArrayBuildReport.Contains(TEXT("Z.Secondary.Normal")));
	TestTrue(TEXT("Keep previous source"), Original->Source.GetId() == Before);
	TestEqual(TEXT("Original size unchanged"), int32(Color->Source.GetSizeX()), 32);
	Lib->ArrayResolution = 65;
	TestFalse(TEXT("Reject non-power-of-two target"), Lib->PrepareTextureArrays(false));
	for (auto* Array : {Original, Lib->NormalArray.Get(), Lib->PackedARHArray.Get()})
	{
		FAssetRegistryModule::AssetDeleted(Array);
		Array->ClearFlags(RF_Public | RF_Standalone);
		Array->GetOutermost()->SetDirtyFlag(false);
	}
	Pkg->SetDirtyFlag(false);
	return !HasAnyErrors();
}
#endif
