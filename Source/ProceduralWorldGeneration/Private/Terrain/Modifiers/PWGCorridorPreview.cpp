// Developed by Neko Creative Technologies
#include "Terrain/Modifiers/PWGHeightEdits.h"
#include "Terrain/Modifiers/PWGModifierGeometry.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"
#include "Terrain/Actors/PWGTerrainManager.h"

void FPWGHeightEdits::PreviewCorridor(const APWGTerrainManager& Manager, const FPWGModifierRecord& Record,
	FPWGCorridorPreview& Out)
{
	Out = {};
	const auto& P = Record.Profile;
	const auto& Config = Record.Settings;
	const auto& Points = Record.Request.Points;
	const bool bGrade = P.Operation == EPWGHeightOperation::Grade;
	const bool bExplicit = P.Target == EPWGHeightTarget::Explicit;
	const bool bRelative = !bGrade && !bExplicit && P.Target != EPWGHeightTarget::PathElevation;
	auto Datum = [&](const FPWGModifierPoint& Pt)
	{
		return (bExplicit ? Record.Request.ExplicitHeight : Pt.Position.Z) + P.HeightOffset;
	};
	auto Bed = [&](const FPWGModifierPoint& Pt)
	{
		return Datum(Pt) - (bGrade ? 0. : double(P.Depth)*Pt.DepthScale);
	};
	using Issue = EPWGSiteIssue;
	int32 Required = 1;
	for (int32 I=1; I<Points.Num(); ++I)
	{
		const auto& A = Points[I-1];
		const auto& B = Points[I];
		const double Run = FVector::Dist2D(A.Position,B.Position);
		if (!FMath::IsFinite(Run) || Run <= 0. || (!bRelative &&
			(FMath::Abs(Bed(A))>MAX_flt || FMath::Abs(Bed(B))>MAX_flt)))
		{
			Out.Issues.Add(Issue::InvalidTarget);
			return;
		}
		Out.LengthXY += Run;
		if (!bRelative)
		{
			const double Fall = (Datum(A)-Datum(B))*100./Run;
			const double BedFall = (Bed(A)-Bed(B))*100./Run;
			const double Slope = FMath::RadiansToDegrees(FMath::Atan(FMath::Abs(Fall)*.01));
			if (I==1 || Slope > Out.MaxSlopeDegrees)
			{
				Out.MaxSlopeDegrees = Slope;
				Out.SteepestSegment = I-1;
			}
			if (I==1 || Fall < Out.MinimumFallPercent) Out.MinimumFallPercent = Fall;
			if (I==1 || BedFall < Out.MinimumBedFallPercent) Out.MinimumBedFallPercent = BedFall;
			if (P.Corridor.bRequireDownhill && Out.FirstInsufficientFallSegment == INDEX_NONE &&
				FMath::Min(Fall,BedFall)+UE_DOUBLE_SMALL_NUMBER < P.Corridor.MinimumFallPercent)
			{
				Out.FirstInsufficientFallSegment = I-1;
				Out.Issues.Add(Issue::InsufficientFall);
			}
			if (bGrade && !P.Limits.bAllowUnderwater &&
				FMath::Min(Datum(A),Datum(B))-FMath::Max(0.f,P.Corridor.CrownHeight) < Manager.ChunkGenerationParameters.WaterLevel)
				Out.Issues.AddUnique(Issue::Underwater);
		}
		if (P.Limits.bCheckEarthwork && Required <= Config.MaxCorridorStations)
		{
			const double Steps = Run/Config.CorridorSampleSpacing;
			Required += Steps > Config.MaxCorridorStations ? Config.MaxCorridorStations : FMath::CeilToInt(Steps);
		}
	}
	if (P.Limits.bCheckSlope && Out.MaxSlopeDegrees > P.Limits.MaxSlopeDegrees)
		Out.Issues.Add(Issue::Slope);
	if (!P.Limits.bCheckEarthwork) return;
	if (Required > Config.MaxCorridorStations)
	{
		Out.Issues.Add(Issue::StationBudget);
		return;
	}

	// Probe the proposed core against current ground, excluding an old version of this request.
	// Keep every control point. Height variation is measured across each section, not end to end.
	for (int32 I=1; I<Points.Num(); ++I)
	{
		const auto& A = Points[I-1];
		const auto& B = Points[I];
		const FVector2D Delta(B.Position-A.Position);
		const int32 Steps = FMath::CeilToInt(Delta.Size()/Config.CorridorSampleSpacing);
		const FVector2D Side = FVector2D(-Delta.Y,Delta.X)/Delta.Size();
		for (int32 K=I==1 ? 0 : 1; K<=Steps; ++K)
		{
			const double T = double(K)/Steps;
			const FVector2D Center = FVector2D(A.Position)+Delta*T;
			const double Radius = .5*P.Width*(A.WidthScale+(B.WidthScale-A.WidthScale)*T)+P.BoundaryOffset;
			double Low = MAX_dbl, High = -MAX_dbl;
			for (int32 J=-Config.SamplesPerSide; J<=Config.SamplesPerSide; ++J)
			{
				const FVector2D XY = Center+Side*(Radius*J/Config.SamplesPerSide);
				FTerrainSurfaceData Surface;
				FPWGModifierSample Sample;
				double Result;
				if (!Manager.EvaluateSurfaceInternal(XY,Surface,Record.ProviderId.IsNone(),Record.Request.ModifierId) ||
					!UPWGModifierGeometry::EvaluateCorridorHeight(Record,XY,Surface.Height,Result,Sample))
				{
					Out.Issues.Add(Issue::TerrainUnavailable);
					return;
				}
				const double Z = Surface.Height;
				Low = FMath::Min(Low,Z);
				High = FMath::Max(High,Z);
				Out.MaxCut = FMath::Max(Out.MaxCut,Z-Result);
				Out.MaxFill = FMath::Max(Out.MaxFill,Result-Z);
			}
			Out.MaxCrossSectionRange = FMath::Max(Out.MaxCrossSectionRange,High-Low);
			++Out.Stations;
		}
	}
	if (Out.MaxCut > P.Limits.MaxCut) Out.Issues.Add(Issue::Cut);
	if (Out.MaxFill > P.Limits.MaxFill) Out.Issues.Add(Issue::Fill);
	if (Out.MaxCrossSectionRange > P.Limits.MaxHeightRange) Out.Issues.Add(Issue::HeightRange);
}
