// Developed by Neko Creative Technologies
#include "Terrain/Surface/PWGSurfaceLibrary.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Texture2D.h"
#include "Engine/Texture2DArray.h"
#include "ImageCore.h"
#include "Misc/DataValidation.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

namespace PWGArrays
{
	struct FLayer
	{
		FString Label;
		const FPWGSurfaceTextures* Maps;
		uint8 Roughness;
	};

	// Shared source sets need only one aligned slice, even across different styles of tint.
	int32 AddLayer(TArray<FLayer>& Layers, const FString& Label, const FPWGSurfaceTextures& Maps, float Roughness)
	{
		const uint8 R = Maps.PackedARH.IsNull() ? FLinearColor(0, Roughness, 0).ToFColor(false).G : 0;
		const int32 Existing = Layers.IndexOfByPredicate([&](const FLayer& L)
		{
			return L.Maps->BaseColor == Maps.BaseColor && L.Maps->Normal == Maps.Normal
				&& L.Maps->PackedARH == Maps.PackedARH && L.Roughness == R;
		});
		if (Existing != INDEX_NONE) return Existing;
		return Layers.Add(FLayer{Label, &Maps, R});
	}

	void Normalize(FImageView View, bool bFlipGreen)
	{
		for (FColor& Pixel : View.AsBGRA8())
		{
			FVector3f V(Pixel.R, bFlipGreen ? 255 - Pixel.G : Pixel.G, Pixel.B);
			V = V * (2.f / 255.f) - FVector3f(1.f);
			if (!V.Normalize()) V = FVector3f(0, 0, 1);
			Pixel = FLinearColor(.5f + .5f * V.X, .5f + .5f * V.Y, .5f + .5f * V.Z).ToFColor(false);
		}
	}
}

void UPWGSurfaceLibrary::ValidateTextureArrays()
{
	PrepareTextureArrays(false);
}

void UPWGSurfaceLibrary::BuildTextureArrays()
{
	PrepareTextureArrays(true);
}

bool UPWGSurfaceLibrary::PrepareTextureArrays(bool bBuild)
{
	using namespace PWGArrays;
	check(IsInGameThread());
	auto Fail = [this](const FString& Reason)
	{
		ArrayBuildReport = TEXT("Failed: ") + Reason;
		UE_LOG(LogTemp, Display, TEXT("PWG %s: %s"), *GetName(), *ArrayBuildReport);
		return false;
	};
	const int32 Size = ArrayResolution;
	if (Size < 64 || Size > 4096 || !FMath::IsPowerOfTwo(Size))
		return Fail(TEXT("Resolution must be a power of two from 64 to 4096."));
	if (Surfaces.IsEmpty() && !Fallback) return Fail(TEXT("No surface entries or fallback."));
	TArray<FName> Keys;
	Surfaces.GetKeys(Keys);
	Keys.Sort(FNameLexicalLess());
	TArray<FLayer> Layers;
	TMap<FName, FPWGSurfaceSlices> Indices;
	FPWGSurfaceSlices DefaultIndices;
	if (Surfaces.Contains(NAME_None)) return Fail(TEXT("A surface key is empty."));
	if (Fallback) Keys.Add(NAME_None);
	for (FName Key : Keys)
	{
		const FString Label = Key.IsNone() ? TEXT("Fallback") : Key.ToString();
		UPWGSurfaceDefinition* Def = Key.IsNone() ? Fallback.Get() : Surfaces.FindChecked(Key).Get();
		if (!IsValid(Def)) return Fail(Label + TEXT(": missing definition."));
		FDataValidationContext Context;
		if (Def->IsDataValid(Context) == EDataValidationResult::Invalid)
			return Fail(Label + TEXT(": check primary colour, secondary maps, scale and slope settings."));
		FPWGSurfaceSlices& Pair = Key.IsNone() ? DefaultIndices : Indices.Add(Key);
		Pair.Primary = AddLayer(Layers, Label + TEXT(".Primary"), Def->Primary, Def->Roughness);
		Pair.Secondary = Def->Secondary.BaseColor.IsNull() ? Pair.Primary :
			AddLayer(Layers, Label + TEXT(".Secondary"), Def->Secondary, Def->Roughness);
	}
	const int64 Bytes = int64(Size) * Size * Layers.Num() * 12;
	if (Bytes > 512ll * 1024 * 1024 || Layers.Num() > 256)
		return Fail(TEXT("Over 512 MiB of staged pixels or 256 slices. Reduce size or split the library."));

	const TCHAR* Names[] = { TEXT("BaseColor"), TEXT("Normal"), TEXT("PackedARH") };
	TObjectPtr<UTexture2DArray>* Slots[] = { &BaseColorArray, &NormalArray, &PackedARHArray };
	const FString Root = FPackageName::GetLongPackagePath(GetOutermost()->GetName()) + TEXT("/Generated/TA_") + GetName() + TEXT("_");
	FString Paths[3];
	FImage Images[3];
	int32 Resized = 0, Defaults = 0;
	for (int32 C = 0; C < 3; ++C)
	{
		Paths[C] = Root + Names[C];
		const FString& Path = Paths[C];
		if (!FPackageName::IsValidLongPackageName(Path) || !IsAsset())
			return Fail(TEXT("Save the library in a writable content folder first."));
		const auto* Existing = Slots[C]->Get();
		if (!Existing || Existing->GetOutermost()->GetName() != Path)
		{
			if (FindPackage(nullptr, *Path) || FPackageName::DoesPackageExist(Path))
				return Fail(TEXT("Output already occupied: ") + Path);
		}
		else if (Existing->GetName() != FPackageName::GetLongPackageAssetName(Path))
			return Fail(TEXT("Unexpected output object: ") + Path);
		const EGammaSpace Gamma = C == 0 ? EGammaSpace::sRGB : EGammaSpace::Linear;
		if (bBuild) Images[C].Init(Size, Size, Layers.Num(), ERawImageFormat::BGRA8, Gamma);
		for (int32 I = 0; I < Layers.Num(); ++I)
		{
			const auto& L = Layers[I];
			const auto& Ref = C == 0 ? L.Maps->BaseColor : C == 1 ? L.Maps->Normal : L.Maps->PackedARH;
			if (C && Ref.IsNull())
			{
				++Defaults;
				if (bBuild)
				{
					const FColor Value = C == 1 ? FColor(128,128,255) : FColor(255,L.Roughness,128);
					for (FColor& Pixel : Images[C].GetSlice(I).AsBGRA8()) Pixel = Value;
				}
				continue;
			}
			const FString Info = L.Label + TEXT(".") + Names[C] + TEXT(" ") + Ref.ToString();
			TStrongObjectPtr<UTexture2D> T(Ref.LoadSynchronous());
			if (!T.IsValid() || !T->Source.IsValid() || T->Source.GetNumBlocks() != 1 ||
				T->Source.GetNumLayers() != 1 || T->Source.GetNumSlices() != 1)
				return Fail(Info + TEXT(": expected a readable single-layer 2D source."));
			if ((C == 0) != bool(T->SRGB) || (C == 1) != (T->CompressionSettings == TC_Normalmap))
				return Fail(Info + TEXT(": use sRGB colour, linear Normalmap normals and linear non-normal ARH."));
			FImage Src;
			if (!T->Source.GetMipImage(Src,0)) return Fail(Info + TEXT(": could not read source mip."));
			if (Src.SizeX != Size || Src.SizeY != Size) ++Resized;
			if (bBuild)
			{
				const FImageView Dest = Images[C].GetSlice(I);
				FImageCore::ResizeImage(Src, Dest);
				if (C == 1) Normalize(Dest, T->bFlipGreenChannel);
			}
		}
	}
	// All sources have been read before touching any persistent outputs.
	if (bBuild)
	{
		Modify();
		for (int32 C = 0; C < 3; ++C)
		{
			UTexture2DArray* Out = Slots[C]->Get();
			const bool bNew = !Out || Out->GetOutermost()->GetName() != Paths[C];
			if (bNew)
			{
				UPackage* Package = CreatePackage(*Paths[C]);
				Out = NewObject<UTexture2DArray>(Package, *FPackageName::GetLongPackageAssetName(Paths[C]), RF_Public | RF_Standalone);
			}
			Out->PreEditChange(nullptr);
			Out->SourceTextures.Reset();
			Out->bSourceGeneratedFromSourceTexturesArray = false;
			Out->Source.Init(Size, Size, Layers.Num(), 1, TSF_BGRA8, Images[C].RawData.GetData());
			Out->SRGB = C == 0;
			Out->CompressionSettings = C == 0 ? TC_Default : C == 1 ? TC_Normalmap : TC_Masks;
			Out->MipGenSettings = TMGS_SimpleAverage;
			Out->PostEditChange();
			if (bNew) FAssetRegistryModule::AssetCreated(Out);
			Out->MarkPackageDirty();
			*Slots[C] = Out;
		}
		BuiltSlices = MoveTemp(Indices);
		BuiltFallback = DefaultIndices;
		MarkPackageDirty();
	}
	ArrayBuildReport = FString::Printf(TEXT("%s: %d surfaces, %d aligned slices at %d x %d. %d maps require resizing, %d neutral maps. %s"),
		bBuild ? TEXT("Built") : TEXT("Valid"), Surfaces.Num(), Layers.Num(), Size, Size, Resized, Defaults,
		bBuild ? TEXT("Save arrays and library together.") : TEXT("No changes made."));
	UE_LOG(LogTemp, Display, TEXT("PWG %s: %s"), *GetName(), *ArrayBuildReport);
	return true;
}
#endif
