// Developed by Neko Creative Technologies
#include "Debug/PWGModifierDebugView.h"
#include "Terrain/Modifiers/PWGModifierBounds.h"
#include "Terrain/Modifiers/PWGModifierGeometry.h"

void FPWGModifierDebugView::Contours(const FPWGModifierRecord& Record, const FBox2D& View,
	const FPWGModifierDebugSettings& S, FColor Core, int32& Budget, bool& Limited,
	TFunctionRef<void(FVector2D,FVector2D,FColor)> Add)
{
	const auto& P = Record.Profile;
	const int32 Cost = Record.Request.Points.Num();
	if (!Cost) return;
	TArray<FBand,TInlineAllocator<5>> Bands;
	double Reach = 0.;
	auto Band = [&](bool bVisible, double Distance, FColor Color)
	{
		if (!bVisible) return;
		Reach = FMath::Max(Reach,Distance);
		// Coincident limits share a single stroke. Hide the first layer to inspect the next.
		for (const auto& Old : Bands)
			if (FMath::IsNearlyEqual(Old.Distance,Distance)) return;
		Bands.Add({Distance,Color});
	};
	Band(S.bFootprint,0.,Core);
	Band(S.bHeightBlend && P.Operation != EPWGHeightOperation::None && P.Strength>0,P.HeightReach(),S.HeightColor);
	Band(S.bFoliage && P.bSuppressFoliage,P.Clearance,S.FoliageColor);
	Band(S.bSurface && ((!P.SurfaceId.IsNone() && P.SurfaceCoverage>0) || P.RockSuppression>0 || P.SnowSuppression>0),
		P.BlendDistance,S.SurfaceColor);
	Band(S.bWetness && P.Wetness>0,P.WetnessReach>0 ? P.WetnessReach : P.BlendDistance,S.WetnessColor);
	if (Bands.IsEmpty()) return;
	const double Target = FMath::Max(1.,double(S.ContourSpacing));
	const FBox2D Bounds = PWGRegistry::Footprint(Record).ExpandBy(Reach+Target);
	if (!Bounds.Intersect(View)) return;
	const auto Box = Bounds.Overlap(View);
	const auto Size = Box.GetSize();
	if (Size.X<=0 || Size.Y<=0 || Size.ContainsNaN()) return;
	const int32 Samples = FMath::Min(32768,Budget/Cost);
	if (Samples < 16) { Limited = true; return; }
	double Step = Target;
	while ((Size.X/Step+2.)*(Size.Y/Step+2.) > Samples)
	{
		Step *= 1.5;
		Limited = true;
	}
	const int32 NX = FMath::Max(2,FMath::CeilToInt(Size.X/Step));
	const int32 NY = FMath::Max(2,FMath::CeilToInt(Size.Y/Step));
	const int32 Stride = NX+1;
	if (Stride*(NY+1)>Samples) { Limited = true; return; }
	Budget -= Stride*(NY+1)*Cost;
	const FVector2D Cell(Size.X/NX,Size.Y/NY);
	TArray<double> Values;
	Values.SetNumUninitialized(Stride*(NY+1));
	for (int32 Y=0; Y<=NY; ++Y)
	for (int32 X=0; X<=NX; ++X)
	{
		FPWGModifierSample Sample;
		if (!UPWGModifierGeometry::SampleModifier(Record,Box.Min+Cell*FVector2D(X,Y),Sample)) return;
		Values[Y*Stride+X] = Sample.SignedDistance;
	}

	// March the same signed field used by the registry. Interpolate each level on shared edges.
	for (int32 Y=0; Y<NY; ++Y)
	for (int32 X=0; X<NX; ++X)
	{
		const auto* V = Values.GetData()+Y*Stride+X;
		const double D[] = {V[0],V[1],V[Stride+1],V[Stride]};
		const FVector2D A = Box.Min+Cell*FVector2D(X,Y);
		const FVector2D Corners[] = {A,A+FVector2D(Cell.X,0),A+Cell,A+FVector2D(0,Cell.Y)};
		for (const auto& Level : Bands)
		{
			FVector2D Hit[4];
			int32 Count = 0;
			for (int32 I=0; I<4; ++I)
			{
				const int32 J = (I+1)%4;
				if ((D[I]<=Level.Distance)==(D[J]<=Level.Distance)) continue;
				Hit[Count++] = Corners[I]+(Corners[J]-Corners[I])*((Level.Distance-D[I])/(D[J]-D[I]));
			}
			if (Count==4)
			{
				const bool CenterInside = (D[0]+D[1]+D[2]+D[3])*.25 <= Level.Distance;
				if (CenterInside != (D[0]<=Level.Distance)) Swap(Hit[1],Hit[3]);
			}
			for (int32 I=0; I+1<Count; I+=2)
				if (!Hit[I].Equals(Hit[I+1])) Add(Hit[I],Hit[I+1],Level.Color);
		}
	}
}
