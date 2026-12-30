// Developed by Neko Creative Technologies
#include "Terrain/Modifiers/PWGHeightEdits.h"
#include "Terrain/Modifiers/PWGModifierGeometry.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Surface/PWGTerrainHeightEvaluator.h"
#include "NoiseMap/PWGNoiseMap.h"
#include "NoiseMap/PWGTerrainNoiseSampler.h"

int32 FPWGHeightEdits::GetWorldSeed(const APWGTerrainManager& Manager)
{
	return Manager.ChunkGenerationParameters.NoiseGenerationParameters.Seed;
}

void FPWGHeightEdits::PreviewFoundation(const APWGTerrainManager& Manager, const FBox2D& Core,
	FPWGModifierRecord& Record, FPWGFoundationPreview& Out)
{
	const auto& P = Record.Profile;
	const auto& Limits = P.Limits;
	Out = {};
	Out.WaterLevel = Manager.ChunkGenerationParameters.WaterLevel;
	Out.bFullStrength = P.Strength == 1.f;
	double Sum = 0.;
	auto Measure = [&](FVector2D XY)
	{
		FPWGModifierSample Sample;
		if (!UPWGModifierGeometry::SampleModifier(Record,XY,Sample)) return false;
		if (Sample.SignedDistance > UE_DOUBLE_SMALL_NUMBER) return true;
		FTerrainSurfaceData Surface;
		// A replacement must see the ground beneath its old footprint, including other active edits.
		if (!Manager.EvaluateSurfaceInternal(XY,Surface,true,Record.Request.ModifierId) ||
			!FMath::IsFinite(Surface.Height) || !FMath::IsFinite(Surface.SlopeDegrees)) return false;
		const double Z = Surface.Height;
		if (!Out.SampleCount || Z < Out.LowestHeight) Out.LowestHeight = Z;
		if (!Out.SampleCount || Z > Out.HighestHeight) Out.HighestHeight = Z;
		if (!Out.SampleCount || Surface.SlopeDegrees > Out.MaxSlopeDegrees)
		{
			Out.MaxSlopeDegrees = Surface.SlopeDegrees;
			Out.SteepestLocation = XY;
		}
		Sum += Z;
		++Out.SampleCount;
		return true;
	};
	const int32 N = Record.Settings.HeightSamplesPerAxis;
	const FVector2D Step = Core.GetSize()/N;
	bool bValid = FMath::IsFinite(Out.WaterLevel);
	for (int32 Y=0; bValid && Y<N; ++Y)
		for (int32 X=0; bValid && X<N; ++X)
			bValid = Measure(Core.Min+FVector2D((X+.5)*Step.X,(Y+.5)*Step.Y));

	if (!bValid || !Out.SampleCount)
	{
		Out.Issues.Add(bValid ? EPWGSiteIssue::NoInteriorSamples : EPWGSiteIssue::TerrainUnavailable);
		return;
	}
	// Keep the equal-area mean independent of boundary tessellation.
	const double Mean = Sum/Out.SampleCount;
	const auto& Points = Record.Request.Points;
	const FVector2D Center(Points[0].Position);
	const int32 Budget = 4*N;
	for (int32 I=0; bValid && I<Budget; ++I)
	{
		const double T = double(I)/Budget;
		if (P.Shape == EPWGModifierShape::Circle)
			bValid = Measure(Center+FVector2D(.5*P.Width+P.BoundaryOffset,0).GetRotated(T*360.));
		else if (P.Shape == EPWGModifierShape::Box)
		{
			const double Inset = FMath::Min(0.f,P.BoundaryOffset);
			const double X = .5*P.Length+Inset, Y = .5*P.Width+Inset;
			const FVector2D Corners[] = {{X,Y},{-X,Y},{-X,-Y},{X,-Y}};
			const int32 Side = I/N;
			const FVector2D Local = FMath::Lerp(Corners[Side],Corners[(Side+1)%4],double(I%N)/N);
			bValid = Measure(Center+Local.GetRotated(Record.Request.YawDegrees));
		}
		else
		{
			const bool bClosed = P.Shape == EPWGModifierShape::ClosedPolygon;
			const int32 Segments = Points.Num() - (bClosed ? 0 : 1);
			const int32 Count = FMath::Max(1,Budget/Segments);
			if (I >= Segments*Count) break;
			const int32 A = Segments > Budget ? int32(T*Segments) : I/Count;
			bValid = Measure(FVector2D(FMath::Lerp(Points[A].Position,Points[(A+1)%Points.Num()].Position,double(I%Count)/Count)));
		}
	}
	if (!bValid)
	{
		Out.Issues.Add(EPWGSiteIssue::TerrainUnavailable);
		return;
	}
	switch (P.Target)
	{
	case EPWGHeightTarget::Lowest: Record.FoundationHeight = Out.LowestHeight; break;
	case EPWGHeightTarget::Highest: Record.FoundationHeight = Out.HighestHeight; break;
	case EPWGHeightTarget::Explicit: Record.FoundationHeight = Record.Request.ExplicitHeight; break;
	default: Record.FoundationHeight = Mean; break;
	}
	Out.TargetHeight = Record.FoundationHeight + P.HeightOffset;
	if (!FMath::IsFinite(Out.TargetHeight) || FMath::Abs(Out.TargetHeight) > MAX_flt)
	{
		Out.Issues.Add(EPWGSiteIssue::InvalidTarget);
		return;
	}
	Out.HeightRange = Out.HighestHeight - Out.LowestHeight;
	Out.MaxCut = FMath::Max(0.,Out.HighestHeight-Out.TargetHeight);
	Out.MaxFill = FMath::Max(0.,Out.TargetHeight-Out.LowestHeight);
	Out.bUnderwater = FMath::Min(Out.LowestHeight,Out.TargetHeight) < Out.WaterLevel;
	if (Limits.bCheckSlope && Out.MaxSlopeDegrees > Limits.MaxSlopeDegrees) Out.Issues.Add(EPWGSiteIssue::Slope);
	if (Limits.bCheckEarthwork)
	{
		if (Out.HeightRange > Limits.MaxHeightRange) Out.Issues.Add(EPWGSiteIssue::HeightRange);
		if (Out.MaxCut > Limits.MaxCut) Out.Issues.Add(EPWGSiteIssue::Cut);
		if (Out.MaxFill > Limits.MaxFill) Out.Issues.Add(EPWGSiteIssue::Fill);
	}
	if (Out.bUnderwater && !Limits.bAllowUnderwater) Out.Issues.Add(EPWGSiteIssue::Underwater);
}

TFunction<void(FNoiseMap&)> FPWGHeightEdits::Capture(const APWGTerrainManager* Manager,
	const FChunkGenerationParameters& Params, FVector Center, FIntPoint Start, int32 Size, FGuid IgnoreId)
{
	check(IsInGameThread());
	const auto* Registry = Manager ? Manager->ModifierRegistry.Get() : nullptr;
	if (!Registry || !Registry->GetModifierCount()) return {};
	const int32 FullSize = Params.MapChunkSize;
	const double Cell = Params.GetScaledCellSize();
	const double Half = (FullSize-1)*.5;
	const FVector2D First = FVector2D(Center)+FVector2D(Start.X-Half,Half-Start.Y)*Cell;
	const FVector2D Min = First+FVector2D(-1,-Size)*Cell;
	const FVector2D Max = First+FVector2D(Size,1)*Cell;
	TArray<FEdit> Edits;
	for (FGuid Id : Registry->GetModifiersInArea(Min,Max))
	{
		if (Id == IgnoreId) continue;
		const auto& Entry = Registry->Entries.FindChecked(Id);
		const auto& P = Entry.Record.Profile;
		if (P.Operation == EPWGHeightOperation::None || P.Strength <= 0.f) continue;
		const auto Bounds = Entry.Core.ExpandBy(P.HeightReach());
		if (Bounds.Intersect(FBox2D(Min,Max))) Edits.Add(FEdit{Entry.Record,Bounds});
	}
	if (Edits.IsEmpty()) return {};
	// Authored grades may cross a channel, but cannot fill the generated bed.
	Edits.StableSort([](const FEdit& A,const FEdit& B)
	{
		return A.Record.ProviderId.IsNone() && !B.Record.ProviderId.IsNone();
	});
	return [Edits=MoveTemp(Edits),Curve=Params.HeightCurve,Multiplier=Params.GetScaledHeightMultiplier(),
		Cell,FullSize,Center,Start](FNoiseMap& Map)
	{
		Apply(Map,Edits,Curve,Multiplier,Cell,FullSize,Center,Start);
	};
}

void FPWGHeightEdits::Apply(FNoiseMap& Map, const TArray<FEdit>& Edits, const FRichCurve& Curve,
	float Multiplier, double Cell, int32 FullSize, FVector Center, FIntPoint Start)
{
	if (!Map.IsValid() || Edits.IsEmpty()) return;
	const double Half = (FullSize-1)*.5;
	const FVector2D Origin = FVector2D(Center)+FVector2D(Start.X-Half,Half-Start.Y)*Cell;
	const int32 W = Map.GetWidth(), H = Map.GetHeight();
	TArray<float> Heights;
	Heights.SetNumUninitialized(Map.GetPaddedWidth()*Map.GetPaddedHeight());
	for (int32 Y=-1; Y<=H; ++Y)
		for (int32 X=-1; X<=W; ++X)
			Heights[Map.GetPaddedIndex(X,Y)] = FPWGTerrainHeightEvaluator::EvaluateSampleHeight(Map,X,Y,Multiplier,Curve);

	TOptional<FPWGTerrainNoiseSampler> Sampler;
	auto Base = [&](int32 X, int32 Y) -> double
	{
		if (!Sampler) Sampler.Emplace(Map.GetGenerationParameters());
		const float V = Sampler->SampleNormalized(X+Start.X,Y+Start.Y,FullSize,FullSize);
		return Map.GetGenerationParameters().bUseRegionalTerrain ? V*Multiplier :
			FPWGTerrainHeightEvaluator::EvaluateHeight(V,Multiplier,Curve);
	};
	for (const auto& Edit : Edits)
	{
		const auto& P = Edit.Record.Profile;
		const auto& B = Edit.Bounds;
		const int32 X0 = FMath::FloorToInt(FMath::Clamp((B.Min.X-Origin.X)/Cell,-1.,double(W)));
		const int32 X1 = FMath::CeilToInt(FMath::Clamp((B.Max.X-Origin.X)/Cell,-1.,double(W)));
		const int32 Y0 = FMath::FloorToInt(FMath::Clamp((Origin.Y-B.Max.Y)/Cell,-1.,double(H)));
		const int32 Y1 = FMath::CeilToInt(FMath::Clamp((Origin.Y-B.Min.Y)/Cell,-1.,double(H)));
		for (int32 Y=Y0; Y<=Y1; ++Y)
		for (int32 X=X0; X<=X1; ++X)
		{
			FPWGModifierSample S;
			if (!UPWGModifierGeometry::SampleModifier(Edit.Record,Origin+FVector2D(X,-Y)*Cell,S) || S.Influence <= 0) continue;
			float& Local = Heights[Map.GetPaddedIndex(X,Y)];
			Map.bDetailedCollision |= P.bFullResolutionCollision;
			Map.MaxVisualLOD = FMath::Min(Map.MaxVisualLOD,P.MaxVisualLOD);
			const double Z = Center.Z+Local;
			if (!Edit.Record.ProviderId.IsNone())
			{
				// Every overlapping reach uses the same unedited reference. Take
				// the deepest permitted cut once, independent of ID and branch order.
				const double Natural=Center.Z+FPWGTerrainHeightEvaluator::EvaluateSampleHeight(Map,X,Y,Multiplier,Curve);
				const double Bed=UPWGModifierGeometry::ProfileTarget(Edit.Record,S,Natural);
				const double Cut=FMath::Clamp(Natural-Bed,0.,Edit.Record.ProviderCutLimit)*S.Influence;
				const double Result=Natural-Cut-Center.Z;
				if (Cut>0 && FMath::IsFinite(Result) && FMath::Abs(Result)<=MAX_flt)
					Local=FMath::Min(Local,float(Result));
				continue;
			}
			double Target = Z;
			using E = EPWGHeightOperation;
			switch (P.Operation)
			{
			case E::Flatten: Target = Edit.Record.FoundationHeight+P.HeightOffset; break;
			case E::Raise: Target = Z+P.Depth+P.HeightOffset; break;
			case E::Lower: Target = Z-P.Depth+P.HeightOffset; break;
			case E::Grade:
			case E::Carve: Target = UPWGModifierGeometry::ProfileTarget(Edit.Record,S,Z); break;
			case E::Smooth:
			{
				const int32 R = P.SmoothRadiusCells;
				// Sample the original grid beyond this window, including across chunk borders.
				double Sum = 0.;
				for (int32 J=-1; J<=1; ++J)
					for (int32 I=-1; I<=1; ++I) Sum += Base(X+I*R,Y+J*R);
				Target = Center.Z+Sum/9.+P.HeightOffset;
				break;
			}
			default: continue;
			}
			const double NewHeight = FMath::Lerp(Z,Target,double(S.Influence))-Center.Z;
			if (FMath::IsFinite(NewHeight) && FMath::Abs(NewHeight) <= MAX_flt) Local = float(NewHeight);
		}
	}
	Map.ModifiedHeights = MoveTemp(Heights);
}
