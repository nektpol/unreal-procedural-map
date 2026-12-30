// Developed by Neko Creative Technologies
#include "Terrain/Actors/PWGTerrainChunk.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Surface/PWGSurfaceLibrary.h"
#include "Engine/Texture2DArray.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Terrain/Surface/PWGEnvironmentLayers.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"

bool APWGTerrainChunk::ApplySurfaceMaterial()
{
	const auto* Manager = Cast<APWGTerrainManager>(GetOwner());
	if (!Manager || !IsValid(Manager->SurfaceMaterial.Get()) || !SurfaceGrid.Cells) return false;
	const auto* Library = Manager->SurfaceLibrary.Get();
	if (!IsValid(Library) || !IsValid(Library->BaseColorArray.Get()) ||
		!IsValid(Library->NormalArray.Get()) || !IsValid(Library->PackedARHArray.Get())) return false;

	if (!SurfaceDataTexture || !SurfaceInstance || SurfaceInstance->Parent != Manager->SurfaceMaterial.Get())
	{
		const int32 Slices = Library->BaseColorArray->GetArraySize();
		if (Slices <= 0 || Slices != Library->NormalArray->GetArraySize() ||
			Slices != Library->PackedARHArray->GetArraySize()) return false;
		const int32 Width = SurfaceGrid.Cells + 1;
		const int32 RecipeStart = Width*Width + FMath::DivideAndRoundUp(Width*Width,4);
		const int32 Height = FMath::DivideAndRoundUp(RecipeStart + SurfaceGrid.Table.Num()*7, Width);
		if (Height > 16384) return false;
		TArray<FLinearColor> Data;
		Data.SetNumZeroed(Width * Height);
		// 16-bit recipe index + 8-bit weight fits exactly in each FP32 lane.
		for (int32 I = 0; I < SurfaceGrid.Points.Num(); ++I)
		{
			const auto& P = SurfaceGrid.Points[I];
			Data[Width*Width + I/4].Component(I%4) = float((uint32(P.Temperature)<<8) | P.Rain);
			for (int32 K = 0; K < 4; ++K)
				Data[I].Component(K) = float((uint32(P.Indices[K]) << 8) | P.Weights[K]);
		}
		// The shader reads seven texels per recipe after the grid and packed climate.
		for (const auto& Row : SurfaceGrid.Table)
		{
			const auto* D = Library->ResolveSurface(Row.SurfaceId);
			if (!IsValid(D) || Row.PrimarySlice < 0 || Row.PrimarySlice >= Slices ||
				Row.SecondarySlice < 0 || Row.SecondarySlice >= Slices) return false;
			const int32 Start = RecipeStart + Row.SurfaceIndex * 7;
			const float Angle = FMath::DegreesToRadians(D->RotationDegrees);
			Data[Start] = FLinearColor(Row.PrimarySlice, Row.SecondarySlice, FMath::Max(.01f,D->TileSize), D->NormalStrength);
			Data[Start+1] = FLinearColor(D->Tint.R,D->Tint.G,D->Tint.B,D->Brightness);
			Data[Start+2] = FLinearColor(D->Saturation,D->Contrast,FMath::Max(1.f,D->PatchSize),D->VariationStrength);
			Data[Start+3] = FLinearColor(FMath::Cos(Angle),FMath::Sin(Angle),FMath::Max(.01f,D->BlendSharpness),D->HeightBlendStrength);
			Data[Start+4] = D->LowPatchTint;
			Data[Start+5] = D->HighPatchTint;
			Data[Start+6] = FLinearColor(D->RockStartDegrees,D->RockFullDegrees,D->SnowRetention,D->WetnessResponse);
		}
		// Preserve the base grid layout. Only edited chunks widen the texture, with a header at (Width,0).
		const auto& Patch = SurfaceGrid.Patch;
		int32 TexWidth = Width, TexHeight = Height;
		if (Patch.Cells && !Patch.Pixels.IsEmpty())
		{
			TexWidth = FMath::Max(Width+1,Patch.Size.X);
			TexHeight += Patch.Size.Y;
			if (TexHeight > 16384) return false;
			TArray<FLinearColor> Atlas;
			Atlas.SetNumZeroed(TexWidth*TexHeight);
			for (int32 Y=0; Y<Height; ++Y)
				FMemory::Memcpy(&Atlas[Y*TexWidth],&Data[Y*Width],Width*sizeof(FLinearColor));
			Atlas[Width] = FLinearColor(Patch.Offset.X,Patch.Offset.Y,Patch.Cells,Height);
			for (int32 Y=0; Y<Patch.Size.Y; ++Y)
				FMemory::Memcpy(&Atlas[(Y+Height)*TexWidth],&Patch.Pixels[Y*Patch.Size.X],Patch.Size.X*sizeof(FLinearColor));
			Data = MoveTemp(Atlas);
		}
		SurfaceDataTexture = UTexture2D::CreateTransient(TexWidth,TexHeight,PF_A32B32G32R32F,NAME_None,
			TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Data.GetData()), Data.Num()*sizeof(FLinearColor)));
		if (!SurfaceDataTexture) return false;
		SurfaceDataTexture->SRGB = false;
		SurfaceDataTexture->Filter = TF_Nearest;
		SurfaceDataTexture->NeverStream = true;
		SurfaceDataTexture->UpdateResource();
		SurfaceInstance = UMaterialInstanceDynamic::Create(Manager->SurfaceMaterial.Get(),this);
		if (!SurfaceInstance) return false;
		SurfaceInstance->SetTextureParameterValue(TEXT("PWGGrid"),SurfaceDataTexture);
		SurfaceInstance->SetTextureParameterValue(TEXT("PWGColor"),Library->BaseColorArray);
		SurfaceInstance->SetTextureParameterValue(TEXT("PWGNormal"),Library->NormalArray);
		SurfaceInstance->SetTextureParameterValue(TEXT("PWGARH"),Library->PackedARHArray);
		const auto* E = Manager->EnvironmentLayers ? Manager->EnvironmentLayers.Get() : GetDefault<UPWGEnvironmentLayers>();
		const FPWGSnowProfile Snow(*E);
		SurfaceInstance->SetVectorParameterValue(TEXT("PWGSnowClimate"),Snow.Climate);
		SurfaceInstance->SetVectorParameterValue(TEXT("PWGSnowSlope"),FLinearColor(E->SlideStartDegrees,E->SlideEndDegrees,E->SnowAmount,E->DriftStrength));
		SurfaceInstance->SetVectorParameterValue(TEXT("PWGWetness"),FLinearColor(E->WetnessStrength,E->RainAmount,E->BankHeightMetres,E->BankStrength));
		SurfaceInstance->SetVectorParameterValue(TEXT("PWGResponse"),FLinearColor(E->RockStrength,E->Darkening,E->WetRoughness,0.f));
		BindWetnessField(*Manager);
		SurfaceInstance->SetScalarParameterValue(TEXT("PWGCells"),SurfaceGrid.Cells);
		SurfaceInstance->SetScalarParameterValue(TEXT("PWGLimit"),SurfaceGrid.Limit);
		SurfaceInstance->SetScalarParameterValue(TEXT("WaterLevel"),GenerationParameters.WaterLevel);
		SurfaceInstance->SetScalarParameterValue(TEXT("TerrainBaseZ"),float(GetActorLocation().Z));
	}
	TerrainMesh->SetMaterial(0,SurfaceInstance);
	return true;
}

namespace
{
	bool ValidField(UTexture* Mask, FVector2D Origin, FVector2D Size)
	{
		if (!IsValid(Mask) || Origin.ContainsNaN() || Size.ContainsNaN() || Size.X <= 0 || Size.Y <= 0)
			return false;
		// Render targets derive their actual colour space from the format, independently of UTexture::SRGB.
		if (const auto* Target = Cast<UTextureRenderTarget2D>(Mask)) return !Target->IsSRGB();
		return Mask->IsA<UTexture2D>() && !Mask->SRGB && !Mask->VirtualTextureStreaming;
	}
}

void APWGTerrainChunk::BindWetnessField(const APWGTerrainManager& Manager)
{
	if (!SurfaceInstance) return;
	const auto O = Manager.WetnessOrigin;
	const auto S = Manager.WetnessExtent;
	const bool bActive = ValidField(Manager.WetnessMask.Get(), O, S);
	SurfaceInstance->SetTextureParameterValue(TEXT("PWGLocalWater"),bActive ? Manager.WetnessMask.Get() : nullptr);
	SurfaceInstance->SetVectorParameterValue(TEXT("PWGWaterBounds"), bActive ?
		FLinearColor(O.X,O.Y,1./S.X,1./S.Y) : FLinearColor::Transparent);
}

bool APWGTerrainManager::SetWetnessField(UTexture* Mask, FVector2D OriginCm, FVector2D SizeCm)
{
	if (Mask && !ValidField(Mask,OriginCm,SizeCm)) return false;
	WetnessMask = Mask;
	if (Mask)
	{
		WetnessOrigin = OriginCm;
		WetnessExtent = SizeCm;
	}
	for (const auto& Entry : TerrainMap)
		if (IsValid(Entry.Value.Get())) Entry.Value->BindWetnessField(*this);
	return true;
}
