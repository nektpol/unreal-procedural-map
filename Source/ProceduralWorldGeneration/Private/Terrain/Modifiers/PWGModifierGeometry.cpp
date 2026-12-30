// Developed by Neko Creative Technologies
#include "Terrain/Modifiers/PWGModifierGeometry.h"
#include "Terrain/Modifiers/PWGSectionWeight.h"
#include "Components/SplineComponent.h"

namespace PWGGeometry
{
	using FXY = FVector2D;

	double Cross(FXY A, FXY B)
	{
		return A.X * B.Y - A.Y * B.X;
	}

	bool Intersects(FXY A, FXY B, FXY C, FXY D)
	{
		if (FMath::Max(A.X,B.X) < FMath::Min(C.X,D.X) || FMath::Max(C.X,D.X) < FMath::Min(A.X,B.X) ||
			FMath::Max(A.Y,B.Y) < FMath::Min(C.Y,D.Y) || FMath::Max(C.Y,D.Y) < FMath::Min(A.Y,B.Y)) return false;
		return Cross(B-A,C-A)*Cross(B-A,D-A) <= 0. && Cross(D-C,A-C)*Cross(D-C,B-C) <= 0.;
	}

	float Weight(const FRichCurve& Curve, double T)
	{
		if (T <= 0.) return 1.f;
		if (T >= 1.) return 0.f;
		const float V = Curve.GetNumKeys() ? Curve.Eval(float(T)) : float(1.-T*T*(3.-2.*T));
		return FMath::IsFinite(V) ? FMath::Clamp(V,0.f,1.f) : 0.f;
	}

	// Minimise distance to the swept discs, including both round caps. With varying
	// radius the nearest point of the envelope can differ from the centreline projection.
	double CorridorEdge(double Along, double Lateral, double Length, double R0, double R1)
	{
		const double Delta = R1-R0;
		double S = Delta > 0. ? Length : 0.;
		if (FMath::Abs(Delta) < Length)
			S = FMath::Clamp(Along + Lateral*Delta/FMath::Sqrt(Length*Length-Delta*Delta),0.,Length);
		return FMath::Sqrt(FMath::Square(Along-S)+Lateral*Lateral) - (R0+Delta*S/Length);
	}
}

bool UPWGModifierGeometry::IsSimplePolygon(const TArray<FPWGModifierPoint>& Points)
{
	using namespace PWGGeometry;
	const int32 N = Points.Num();
	if (N < 3) return false;
	auto At = [&](int32 I) { return FXY(Points[I%N].Position); };
	double Area = 0.;
	for (int32 I=0; I<N; ++I)
	{
		const FXY A = At(I), B = At(I+1), C = At(I+2);
		if (A.Equals(B) || (Cross(B-A,C-B) == 0. && ((B-A)|(C-B)) < 0.)) return false;
		Area += Cross(A-At(0),B-At(0));
		for (int32 J=I+2; J<N; ++J)
		{
			if (I == 0 && J == N-1) continue;
			if (Intersects(A,B,At(J),At(J+1))) return false;
		}
	}
	return FMath::Abs(Area) > UE_DOUBLE_SMALL_NUMBER;
}

bool UPWGModifierGeometry::SampleModifier(const FPWGModifierRecord& Record, FVector2D WorldXY,
	FPWGModifierSample& Sample)
{
	using namespace PWGGeometry;
	Sample = {};
	const auto& P = Record.Profile;
	const auto& Points = Record.Request.Points;
	const int32 N = Points.Num();
	if (!Record.Request.ModifierId.IsValid() || WorldXY.ContainsNaN() || !N) return false;
	const FXY Relative = WorldXY - FXY(Points[0].Position);
	double Edge = TNumericLimits<double>::Max();
	if (P.Shape == EPWGModifierShape::Circle)
		Edge = Relative.Size() - .5*P.Width;
	else if (P.Shape == EPWGModifierShape::Box)
	{
		const FXY Local = Relative.GetRotated(-Record.Request.YawDegrees);
		const FXY D(FMath::Abs(Local.X)-.5*P.Length, FMath::Abs(Local.Y)-.5*P.Width);
		Edge = FXY(FMath::Max(0.,D.X),FMath::Max(0.,D.Y)).Size()+FMath::Min(0.,FMath::Max(D.X,D.Y));
	}
	else
	{
		const bool Closed = P.Shape == EPWGModifierShape::ClosedPolygon;
		if (N < (Closed ? 3 : 2)) return false;
		bool Inside = false;
		double Travel = 0., Nearest = TNumericLimits<double>::Max();
		for (int32 I=0; I<(Closed ? N : N-1); ++I)
		{
			const auto& Start = Points[I];
			const auto& End = Points[(I+1)%N];
			const FXY A(Start.Position), B(End.Position), AB = B-A;
			const double Length = AB.Size();
			if (Length <= UE_DOUBLE_SMALL_NUMBER) return false;
			const double Along = ((WorldXY-A)|AB)/Length;
			const double T = FMath::Clamp(Along/Length,0.,1.);
			const double Distance = (WorldXY-A-AB*T).Size();
			if (Closed)
			{
				Edge = FMath::Min(Edge,Distance);
				if ((A.Y > WorldXY.Y) != (B.Y > WorldXY.Y) &&
					WorldXY.X-A.X < (WorldXY.Y-A.Y)*AB.X/AB.Y) Inside = !Inside;
				continue;
			}
			const double R0 = .5*P.Width*Start.WidthScale, R1 = .5*P.Width*End.WidthScale;
			Edge = FMath::Min(Edge,CorridorEdge(Along,FMath::Abs(Cross(AB,WorldXY-A))/Length,Length,R0,R1));
			if (Distance < Nearest)
			{
				Nearest = Distance;
				Sample.PathPosition = Start.Position + (End.Position-Start.Position)*T;
				Sample.DistanceAlongPath = Travel+T*Length;
				Sample.PathDirection = AB/Length;
				Sample.GradePercent = 100.*(End.Position.Z-Start.Position.Z)/Length;
				Sample.HalfWidth = R0+(R1-R0)*T+P.BoundaryOffset;
				Sample.Across = float(FMath::Clamp(Distance/Sample.HalfWidth,0.,1.));
				const double Core = P.Corridor.FlatCoreFraction;
				const double Section = Weight(Record.CrossSection,(Sample.Across-Core)/(1.-Core));
				Sample.SectionDepth = P.Depth*(Start.DepthScale+(End.DepthScale-Start.DepthScale)*T)*Section;
				if (P.Operation == EPWGHeightOperation::Grade)
					Sample.CrownOffset = P.Corridor.CrownHeight*(Section-1.);
			}
			Travel += Length;
		}
		if (Inside) Edge = -Edge;
	}
	Sample.SignedDistance = Edge-P.BoundaryOffset;
	if (FMath::Abs(Sample.SignedDistance) < UE_DOUBLE_SMALL_NUMBER) Sample.SignedDistance = 0.;
	Sample.bInside = Sample.SignedDistance <= 0.;
	Sample.Falloff = Sample.bInside ? 1.f : (P.BlendDistance > 0.f ?
		Weight(Record.EdgeFalloff,Sample.SignedDistance/P.BlendDistance) : 0.f);
	const float HeightReach = P.HeightReach();
	const float HeightWeight = HeightReach == P.BlendDistance ? Sample.Falloff :
		(Sample.bInside ? 1.f : (HeightReach > 0.f ? Weight(Record.EdgeFalloff,Sample.SignedDistance/HeightReach) : 0.f));
	Sample.Influence = HeightWeight*P.Strength;
	Sample.WetnessFalloff = P.WetnessReach > 0.f ?
		Weight(Record.EdgeFalloff,Sample.SignedDistance/P.WetnessReach) : Sample.Falloff;
	if (Record.BankWetCoreCm >= 0.)
	{
		const double Fade = P.WetnessReach - Record.BankWetCoreCm;
		Sample.WetnessFalloff = Sample.SignedDistance <= Record.BankWetCoreCm ? 1.f :
			(Fade > 0. ? Weight(Record.EdgeFalloff,(Sample.SignedDistance-Record.BankWetCoreCm)/Fade) : 0.f);
	}
	return FMath::IsFinite(Sample.SignedDistance);
}

double UPWGModifierGeometry::ProfileTarget(const FPWGModifierRecord& Record, const FPWGModifierSample& Sample, double GroundHeight)
{
	const auto& P = Record.Profile;
	const bool bGrade = P.Operation == EPWGHeightOperation::Grade;
	const double Datum = P.Target == EPWGHeightTarget::Explicit ? Record.Request.ExplicitHeight :
		(bGrade || P.Target == EPWGHeightTarget::PathElevation ? Sample.PathPosition.Z : GroundHeight);
	if (bGrade) return Datum+P.HeightOffset+Sample.CrownOffset;
	const double Depth = P.Shape == EPWGModifierShape::OpenCorridor ? Sample.SectionDepth : P.Depth;
	return FMath::Min(GroundHeight,Datum+P.HeightOffset-Depth);
}

bool UPWGModifierGeometry::EvaluateCorridorHeight(const FPWGModifierRecord& Record, FVector2D WorldXY,
	double GroundHeight, double& ResultHeight, FPWGModifierSample& Sample)
{
	Sample = {};
	ResultHeight = GroundHeight;
	if (!Record.Profile.IsProfiledCorridor() || !FMath::IsFinite(GroundHeight) || !SampleModifier(Record,WorldXY,Sample))
		return false;
	const double Result = FMath::Lerp(GroundHeight,ProfileTarget(Record,Sample,GroundHeight),double(Sample.Influence));
	if (!FMath::IsFinite(Result)) return false;
	ResultHeight = Result;
	return true;
}

bool UPWGModifierLibrary::PrepareSplineModifier(const USplineComponent* Spline, const FPWGModifierRequest& Request,
	FPWGModifierRecord& Record, FString& Error) const
{
	check(IsInGameThread());
	auto Reject = [&](const TCHAR* Message)
	{
		Record = FPWGModifierRecord();
		Error = Message;
		return false;
	};
	const auto* Def = ResolveModifier(Request.DefinitionId);
	if (!Def || !IsValid(Spline)) return Reject(TEXT("Supply a spline and valid definition key."));
	const bool Loop = Spline->IsClosedLoop();
	if (Def->Profile.Shape != (Loop ? EPWGModifierShape::ClosedPolygon : EPWGModifierShape::OpenCorridor))
		return Reject(TEXT("Closed splines require polygon profiles. Open splines require corridors."));
	if (!FMath::IsFinite(Settings.SplineTolerance) || Settings.SplineTolerance <= 0 ||
		!FMath::IsFinite(Settings.MaxSegmentLength) || Settings.MaxSegmentLength <= 0 || Settings.MaxPoints < 3)
		return Reject(TEXT("Invalid sampling settings."));
	const auto& Curve = Spline->GetSplinePointsPosition();
	const int32 N = Curve.Points.Num();
	if (N < (Loop ? 3 : 2) || N > Settings.MaxPoints) return Reject(TEXT("Check spline point count and budget."));
	const FTransform Transform = Spline->GetComponentTransform();
	FPWGModifierRequest Copy = Request;
	Copy.Points.Reset();
	const double ToleranceSq = FMath::Square(double(Settings.SplineTolerance));
	const double MaxLengthSq = FMath::Square(double(Settings.MaxSegmentLength));
	for (int32 I=0; I<(Loop ? N : N-1); ++I)
	{
		const int32 J = (I+1)%N;
		const auto& First = Curve.Points[I];
		const auto& Last = Curve.Points[J];
		if (First.InterpMode == CIM_Constant) return Reject(TEXT("Discontinuous spline segments are unsupported."));
		const double Span = J ? Last.InVal-First.InVal : Curve.LoopKeyOffset;
		if (!FMath::IsFinite(Span) || Span <= 0.) return Reject(TEXT("Spline keys must increase."));
		const FVector A = Transform.TransformPosition(First.OutVal);
		const FVector D = Transform.TransformPosition(Last.OutVal);
		const bool Linear = First.InterpMode == CIM_Linear;
		const FVector B = Linear ? A+(D-A)/3. : A+Transform.TransformVector(First.LeaveTangent)*(Span/3.);
		const FVector C = Linear ? D-(D-A)/3. : D-Transform.TransformVector(Last.ArriveTangent)*(Span/3.);
		if (A.ContainsNaN() || B.ContainsNaN() || C.ContainsNaN() || D.ContainsNaN())
			return Reject(TEXT("Spline contains non-finite positions or tangents."));
		const bool Scale = !Loop && Settings.bUseSplinePointScale;
		const FVector StartScale = Scale ? Spline->GetScaleAtSplinePoint(I) : FVector::OneVector;
		const FVector EndScale = Scale ? Spline->GetScaleAtSplinePoint(J) : FVector::OneVector;
		auto Append = [&](FVector Position, double T)
		{
			if (Copy.Points.Num() >= Settings.MaxPoints) return false;
			auto& Point = Copy.Points.AddDefaulted_GetRef();
			Point.Position = Position;
			Point.WidthScale = float(StartScale.Y+(EndScale.Y-StartScale.Y)*T);
			Point.DepthScale = float(StartScale.Z+(EndScale.Z-StartScale.Z)*T);
			return true;
		};
		// De Casteljau subdivision. Bounding both handles against the chord catches
		// S-curves whose midpoint happens to lie exactly on the chord.
		auto Split = [&](auto& Self, FVector P0, FVector P1, FVector P2, FVector P3,
			double T0, double T1, int32 Depth) -> bool
		{
			if ((P3-P0).SizeSquared() <= MaxLengthSq &&
				FMath::PointDistToSegmentSquared(P1,P0,P3) <= ToleranceSq &&
				FMath::PointDistToSegmentSquared(P2,P0,P3) <= ToleranceSq)
				return Append(P0,T0);
			if (Depth >= 32) return false;
			const FVector U = (P0+P1)*.5, V = (P1+P2)*.5, W = (P2+P3)*.5;
			const FVector L = (U+V)*.5, R = (V+W)*.5, Mid = (L+R)*.5;
			const double T = (T0+T1)*.5;
			return Self(Self,P0,U,L,Mid,T0,T,Depth+1) && Self(Self,Mid,R,W,P3,T,T1,Depth+1);
		};
		if (!Split(Split,A,B,C,D,0.,1.,0) || (!Loop && J==N-1 && !Append(D,1.)))
			return Reject(TEXT("Spline exceeds point or subdivision budget. Relax sampling settings."));
	}
	return PrepareModifier(Copy,Record,Error);
}
