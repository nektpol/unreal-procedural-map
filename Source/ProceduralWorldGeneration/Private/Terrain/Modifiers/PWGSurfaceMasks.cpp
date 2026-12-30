// Developed by Neko Creative Technologies
#include "Terrain/Modifiers/PWGModifierRegistry.h"
#include "Terrain/Modifiers/PWGModifierGeometry.h"

namespace PWGMasks
{
	struct FBrush
	{
		FBox2D Bounds;
		FPWGModifierRecord Record;
		int32 Index;
	};

	void Combine(FPWGEnvironmentMask& Out, const FPWGModifierProfile& P, const FPWGModifierSample& Sample)
	{
		Out.Wetness = FMath::Max(Out.Wetness,P.Wetness*Sample.WetnessFalloff);
		Out.SnowSuppression = FMath::Max(Out.SnowSuppression,P.SnowSuppression*Sample.Falloff);
		Out.RockSuppression = FMath::Max(Out.RockSuppression,P.RockSuppression*Sample.Falloff);
	}

	struct FLayer { int32 Index; float Weight; };

	FLinearColor Paint(const TArray<FBrush>& Brushes, FVector2D XY)
	{
		FPWGEnvironmentMask Env;
		TArray<FLayer,TInlineAllocator<4>> Layers;
		for (const auto& Brush : Brushes)
		{
			if (!Brush.Bounds.IsInsideOrOn(XY)) continue;
			FPWGModifierSample S;
			if (!UPWGModifierGeometry::SampleModifier(Brush.Record,XY,S)) continue;
			const auto& P = Brush.Record.Profile;
			Combine(Env,P,S);
			const float Alpha = S.Falloff * P.SurfaceCoverage;
			if (Brush.Index == INDEX_NONE || Alpha <= 0.f) continue;
			bool bFound = false;
			for (auto& Layer : Layers)
			{
				Layer.Weight *= 1.f-Alpha;
				if (Layer.Index == Brush.Index)
				{
					Layer.Weight += Alpha;
					bFound = true;
				}
			}
			if (!bFound) Layers.Add(FLayer{Brush.Index,Alpha});
		}
		auto Byte = [](float V) { return FMath::RoundToInt(FMath::Clamp(V,0.f,1.f)*255.f); };
		FLinearColor Pixel(0,0,Env.Wetness,float((Byte(Env.SnowSuppression)<<8)|Byte(Env.RockSuppression)));
		if (Layers.IsEmpty()) return Pixel;
		Layers.Sort([](const FLayer& A,const FLayer& B){
			return A.Weight == B.Weight ? A.Index < B.Index : A.Weight > B.Weight;
		});
		float Total = 0.f;
		for (const auto& Layer : Layers) Total += Layer.Weight;
		const int32 Coverage = Byte(Total);
		const int32 First = Layers.Num()==1 ? Coverage :
			FMath::RoundToInt(Coverage*Layers[0].Weight/(Layers[0].Weight+Layers[1].Weight));
		Pixel.R = float((uint32(Layers[0].Index)<<8)|First);
		if (Coverage > First) Pixel.G = float((uint32(Layers[1].Index)<<8)|(Coverage-First));
		return Pixel;
	}
}

FPWGEnvironmentMask UPWGModifierRegistry::SampleEnvironmentMask(FVector2D WorldXY) const
{
	FPWGEnvironmentMask Result;
	for (FGuid Id : GetModifiersInArea(WorldXY,WorldXY))
	{
		const auto& R = Entries.FindChecked(Id).Record;
		FPWGModifierSample S;
		if (R.Profile.HasSurfaceMask() && UPWGModifierGeometry::SampleModifier(R,WorldXY,S))
			PWGMasks::Combine(Result,R.Profile,S);
	}
	if (ShoreMasks) Result.Wetness = FMath::Max(Result.Wetness,ShoreMasks->SampleEnvironmentMask(WorldXY).Wetness);
	return Result;
}

void UPWGModifierRegistry::CaptureSurfaceMasks(FPWGSurfacePlan& Plan, const FBox2D& Area, int32 Resolution) const
{
	check(IsInGameThread());
	Plan.BuildPatch = {};
	if (!Plan.Cells || (Entries.IsEmpty() && !ShoreMasks) || Area.GetSize().GetMin() <= 0.) return;
	Resolution = FMath::Clamp(Resolution,1,1024);
	TArray<PWGMasks::FBrush> Brushes;
	FBox2D Region(ForceInit);
	auto Gather = [&](const UPWGModifierRegistry& Source)
	{
		for (FGuid Id : Source.GetModifiersInArea(Area.Min,Area.Max))
		{
			const auto& Entry = Source.Entries.FindChecked(Id);
			const auto& P = Entry.Record.Profile;
			if (!P.HasSurfaceMask()) continue;
			const FBox2D Bounds = Entry.Core.ExpandBy(P.MaskReach());
			if (!Area.Intersect(Bounds)) continue;
			const int32 Index = P.SurfaceId.IsNone() ? INDEX_NONE :
				Plan.Table.IndexOfByPredicate([&](const auto& Row){return Row.SurfaceId == P.SurfaceId;});
			Brushes.Add(PWGMasks::FBrush{Bounds,Entry.Record,Index});
			Region += Area.Overlap(Bounds);
		}
	};
	Gather(*this);
	if (ShoreMasks) Gather(*ShoreMasks);
	if (Brushes.IsEmpty()) return;
	Plan.BuildPatch = [Brushes=MoveTemp(Brushes),Area,Region,Resolution](FPWGSurfacePatch& Patch)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_SurfaceMasks);
		const FVector2D Start(Area.Min.X,Area.Max.Y);
		const FVector2D Step = Area.GetSize()*FVector2D(1,-1)/double(Resolution);
		const FVector2D Lo = (FVector2D(Region.Min.X,Region.Max.Y)-Start)/Step;
		const FVector2D Hi = (FVector2D(Region.Max.X,Region.Min.Y)-Start)/Step;
		Patch.Cells = Resolution;
		Patch.Offset = FIntPoint(FMath::Max(0,FMath::FloorToInt(Lo.X)-1),FMath::Max(0,FMath::FloorToInt(Lo.Y)-1));
		Patch.Size = FIntPoint(FMath::Min(Resolution,FMath::CeilToInt(Hi.X)+1),FMath::Min(Resolution,FMath::CeilToInt(Hi.Y)+1))
			-Patch.Offset+FIntPoint(1,1);
		Patch.Pixels.Reserve(Patch.Size.X*Patch.Size.Y);
		for (int32 Y=0; Y<Patch.Size.Y; ++Y)
			for (int32 X=0; X<Patch.Size.X; ++X)
				Patch.Pixels.Add(PWGMasks::Paint(Brushes,Start+Step*FVector2D(X+Patch.Offset.X,Y+Patch.Offset.Y)));
	};
}

FPWGEnvironmentMask FPWGSurfacePatch::Sample(FVector2D UV,TFunctionRef<void(int32,float)> Add) const
{
	FPWGEnvironmentMask Env;
	if (!Cells || UV.ContainsNaN() || UV.X<0 || UV.Y<0 || UV.X>1 || UV.Y>1) return Env;
	const FVector2D P = UV*Cells-FVector2D(Offset);
	const int32 X = FMath::FloorToInt(P.X), Y = FMath::FloorToInt(P.Y);
	for (int32 J=0; J<=1; ++J)
		for (int32 I=0; I<=1; ++I)
		{
			if (X+I<0 || Y+J<0 || X+I>=Size.X || Y+J>=Size.Y) continue;
			const float W = (I ? P.X-X : 1.-(P.X-X))*(J ? P.Y-Y : 1.-(P.Y-Y));
			const auto& Pixel = Pixels[(Y+J)*Size.X+X+I];
			for (uint32 V : {uint32(Pixel.R),uint32(Pixel.G)})
				if (V&255u) Add(int32(V>>8),W*(V&255u));
			Env.Wetness += Pixel.B*W;
			Env.SnowSuppression += (uint32(Pixel.A)>>8)*(W/255.f);
			Env.RockSuppression += (uint32(Pixel.A)&255u)*(W/255.f);
		}
	return Env;
}
