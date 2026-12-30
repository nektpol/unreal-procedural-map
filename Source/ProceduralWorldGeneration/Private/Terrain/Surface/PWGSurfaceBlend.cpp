// Developed by Neko Creative Technologies
#include "Terrain/Surface/PWGSurfaceBlend.h"
#include "Terrain/Surface/PWGSurfaceLibrary.h"
#include "Terrain/Surface/PWGTerrainHeightEvaluator.h"
#include "Biomes/PWGBiomeSampler.h"
#include "NoiseMap/PWGNoiseMap.h"

FPWGSurfacePlan FPWGSurfacePlan::Capture(const UPWGSurfaceLibrary* Library, const TArray<FPWGBiomeRule>& Rules,
	const FPWGSurfaceBlendSettings& Settings)
{
	check(IsInGameThread());
	FPWGSurfacePlan Plan;
	if (!IsValid(Library) || Settings.CellsPerChunk <= 0) return Plan;
	TArray<FName> Keys;
	Library->BuiltSlices.GetKeys(Keys);
	if (Keys.Num() > MAX_uint16) return Plan;
	Keys.Sort(FNameLexicalLess());
	TMap<FName,int32> Lookup;
	auto Append = [&](FName Key, const FPWGSurfaceSlices& Slices)
	{
		auto& Row = Plan.Table.AddDefaulted_GetRef();
		Row.SurfaceIndex = Plan.Table.Num() - 1;
		Row.SurfaceId = Key;
		Row.PrimarySlice = Slices.Primary;
		Row.SecondarySlice = Slices.Secondary;
		return Row.SurfaceIndex;
	};
	for (FName Key : Keys)
	{
		const auto& Pair = Library->BuiltSlices.FindChecked(Key);
		if (Pair.Primary < 0 || Pair.Secondary < 0) continue;
		const int32 Index = Append(Key, Pair);
		Lookup.Add(Key, Index);
		if (Plan.Fallback == INDEX_NONE && Library->Fallback &&
			Library->ResolveSurface(Key) == Library->Fallback.Get())
			Plan.Fallback = Index;
	}
	if (Plan.Fallback == INDEX_NONE && Library->BuiltFallback.Primary >= 0 && Library->BuiltFallback.Secondary >= 0)
		Plan.Fallback = Append(NAME_None, Library->BuiltFallback);
	if (Plan.Table.IsEmpty()) return Plan;
	for (const auto& Rule : Rules)
	{
		const int32* Index = Lookup.Find(Rule.SurfaceId.IsNone() ? Rule.Id : Rule.SurfaceId);
		Plan.RuleIndices.Add(Index ? *Index : Plan.Fallback);
	}
	Plan.Cells = FMath::Clamp(Settings.CellsPerChunk, 1, 256);
	Plan.Limit = FMath::Clamp(Settings.MaxContributors, 1, 4);
	return Plan;
}

namespace
{
	struct FWeightedSurface
	{
		int32 Index;
		float Weight;
	};

	// Merge aliases before ranking. During filtering the same key can occupy different slots at each corner.
	struct FSurfaceAccumulator
	{
		TArray<FWeightedSurface,TInlineAllocator<16>> Items;

		void Add(int32 Index, float Weight)
		{
			if (Index == INDEX_NONE || !(Weight > 0)) return;
			for (auto& Item : Items)
			{
				if (Item.Index == Index)
				{
					Item.Weight += Weight;
					return;
				}
			}
			Items.Add(FWeightedSurface{Index,Weight});
		}

		void Finish(int32 Limit)
		{
			Items.Sort([](const FWeightedSurface& A, const FWeightedSurface& B)
			{
				return A.Weight == B.Weight ? A.Index < B.Index : A.Weight > B.Weight;
			});
			if (Items.Num() > Limit) Items.SetNum(Limit, EAllowShrinking::No);
			float Sum = 0;
			for (const auto& Item : Items) Sum += Item.Weight;
			for (auto& Item : Items) Item.Weight /= Sum;
		}

		FPWGSurfacePoint Pack() const
		{
			FPWGSurfacePoint P;
			// Quantize cumulative boundaries so all non-empty points sum to exactly 255.
			int32 Previous = 0;
			float Sum = 0;
			for (int32 I = 0; I < Items.Num(); ++I)
			{
				Sum += Items[I].Weight;
				const int32 Next = I == Items.Num()-1 ? 255 : FMath::RoundToInt(Sum * 255.f);
				P.Indices[I] = uint16(Items[I].Index);
				P.Weights[I] = uint8(Next - Previous);
				Previous = Next;
			}
			return P;
		}
	};
}

void FPWGSurfaceGrid::Build(const FPWGBiomeShading& Shading, const FNoiseMap& Noise, float CellSize,
	float HeightMultiplier, const FRichCurve& Curve)
{
	*this = {};
	const auto& Plan = Shading.Surfaces;
	if (Plan.Cells <= 0 || !Noise.IsValid() || CellSize <= 0 ||
		Plan.RuleIndices.Num() != Shading.Sampler.GetRules().Num()) return;
	Table = Plan.Table;
	Cells = Plan.Cells;
	Limit = Plan.Limit;
	if (Plan.BuildPatch) Plan.BuildPatch(Patch);
	Points.Reserve((Cells+1)*(Cells+1));
	const FVector2D Extent(Noise.GetWidth()-1, Noise.GetHeight()-1);
	FSurfaceAccumulator Mix;
	for (int32 Y = 0; Y <= Cells; ++Y)
	{
		for (int32 X = 0; X <= Cells; ++X)
		{
			const FVector2D P = FVector2D(X,Y) * Extent / double(Cells);
			float Z;
			if (!FPWGTerrainHeightEvaluator::TrySampleHeight(Noise, P.X, P.Y, HeightMultiplier, Curve, Z))
			{
				*this = {};
				return;
			}
			const FVector2D Offset(P.X - Extent.X*.5, Extent.Y*.5 - P.Y);
			const auto Sample = Shading.Sampler.Evaluate(Shading.OriginCm + Offset * CellSize, (Z-Shading.WaterLevel)*.01f);
			Mix.Items.Reset();
			for (int32 I = 0; I < Sample.Weights.Num(); ++I)
				Mix.Add(Plan.RuleIndices[I], Sample.Weights[I]);
			if (Mix.Items.IsEmpty()) Mix.Add(Plan.Fallback,1.f);
			Mix.Finish(Limit);
			auto& Point = Points.Add_GetRef(Mix.Pack());
			Point.Temperature = uint8(FMath::RoundToInt(Sample.Temperature*255.f));
			Point.Rain = uint8(FMath::RoundToInt(Sample.Precipitation*255.f));
		}
	}
}

TArray<FPWGSurfaceContribution> FPWGSurfaceGrid::Sample(FVector2D UV) const
{
	TArray<FPWGSurfaceContribution> Result;
	if (!Cells || UV.ContainsNaN() || UV.X < 0 || UV.Y < 0 || UV.X > 1 || UV.Y > 1) return Result;
	const auto P = UV * Cells;
	const int32 X = FMath::Min(Cells-1,FMath::FloorToInt(P.X));
	const int32 Y = FMath::Min(Cells-1,FMath::FloorToInt(P.Y));
	FSurfaceAccumulator Mix;
	for (int32 J = 0; J < 2; ++J)
	{
		for (int32 I = 0; I < 2; ++I)
		{
			const float W = (I ? P.X-X : 1-(P.X-X)) * (J ? P.Y-Y : 1-(P.Y-Y));
			const auto& Corner = Points[(Y+J)*(Cells+1)+X+I];
			for (int32 K = 0; K < Limit; ++K)
				Mix.Add(Corner.Indices[K], W * Corner.Weights[K]);
		}
	}
	if (Patch.Cells)
	{
		FSurfaceAccumulator Overlay;
		float Coverage = 0.f;
		Patch.Sample(UV,[&](int32 Index,float W){ Overlay.Add(Index,W); Coverage += W; });
		const float Base = FMath::Max(0.f,1.f-Coverage/255.f);
		if (Base <= UE_SMALL_NUMBER) Mix.Items.Reset();
		else for (auto& Item : Mix.Items) Item.Weight *= Base;
		for (const auto& Item : Overlay.Items) Mix.Add(Item.Index,Item.Weight);
	}
	Mix.Finish(Limit);
	for (const auto& Item : Mix.Items)
	{
		auto& Row = Result.Add_GetRef(Table[Item.Index]);
		Row.Weight = Item.Weight;
	}
	return Result;
}
