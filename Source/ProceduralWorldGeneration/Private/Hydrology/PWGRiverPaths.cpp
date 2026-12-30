// Developed by Neko Creative Technologies
#include "Hydrology/PWGRiverPaths.h"
#include "Hydrology/PWGHydrologyLibrary.h"
#include "Terrain/Modifiers/PWGModifierLibrary.h"
#include "Terrain/Modifiers/PWGSectionWeight.h"

namespace
{
	using FPiece=FPWGRiverPaths::FPiece;
	FVector2D CenterAt(const FPiece& P,double T)
	{
		if (T==0.) return P.A;
		if (T==1.) return P.D;
		const double U=1.-T;
		return P.A+(P.B-P.A)*(3*U*U*T)+(P.C-P.A)*(3*U*T*T)+(P.D-P.A)*(T*T*T);
	}

	double Factor(const FRichCurve& Curve,float Flow)
	{
		return Curve.GetNumKeys() ? Curve.Eval(Flow) : 1.;
	}

	bool CopyFactor(UCurveFloat* Asset,FRichCurve& Out)
	{
		if (!Asset) return true;
		Out=Asset->FloatCurve;
		if (!Out.GetNumKeys()) return false;
		for (const auto& K : Out.GetConstRefOfKeys())
			if (!FMath::IsFinite(K.Time) || !FMath::IsFinite(K.Value) || K.Value<=0) return false;
		return true;
	}
}

bool FPWGRiverPaths::Capture(const UPWGHydrologyLibrary& Library,const UPWGModifierLibrary* Modifiers,
	int32 WorldSeed,FString& Error)
{
	*this={};
	const auto* D=Library.Drainage.Get();
	if (!D || !D->bComputeDrainage || !D->bComputeBasins || !D->bComputeRiverNetwork ||
		!D->bRefineRiverPaths || Library.Rivers.IsEmpty()) return true;
	Enabled=true;
	AllowFalls=D->bAllowWaterfalls;
	FallDrop=D->WaterfallDropMeters;
	FallGrade=D->WaterfallMinimumGrade;
	FaceMeters=D->WaterfallFaceMeters;
	RapidStart=D->RapidStartGrade;
	RapidFull=D->RapidFullGrade;
	MixMeters=D->ConfluenceMixMeters;
	if (!(FMath::IsFinite(FallGrade) && FallGrade>=0 && FMath::IsFinite(FaceMeters) && FaceMeters>0 &&
		FMath::IsFinite(FallDrop) && (!AllowFalls || FallDrop>0) && FMath::IsFinite(RapidFull) &&
		RapidStart>=0 && RapidFull>RapidStart && FMath::IsFinite(MixMeters) && MixMeters>=0))
	{
		Error=TEXT("Check waterfall drop, grade and face length, rapid grade range and confluence mixing distance.");
		return false;
	}
	Spacing=D->SectionSpacingMeters;
	Scale=D->MeanderScaleMeters;
	Amplitude=D->MeanderAmplitudeCells;
	Handle=D->BendHandleFraction;
	MaxDepth=D->MaximumCarveMeters;
	Seed=uint32(WorldSeed)+uint32(Library.Generation ? Library.Generation->SeedOffset : 0);
	if (!FMath::IsFinite(Spacing) || Spacing<.01f || !FMath::IsFinite(Scale) || Scale<.01f ||
		!(Amplitude>=0 && Amplitude<=.25) || !(Handle>=.01f && Handle<=.45f) ||
		!FMath::IsFinite(MaxDepth) || MaxDepth<=0)
	{
		Error=TEXT("Check river section spacing, meander scale, amplitude, handle fraction and maximum carve depth.");
		return false;
	}
	for (const auto& R : Library.Rivers)
	{
		const auto* M=R && Modifiers ? Modifiers->ResolveModifier(R->ChannelModifierId) : nullptr;
		if (!M || M->Profile.Shape!=EPWGModifierShape::OpenCorridor || M->Profile.Operation!=EPWGHeightOperation::Carve)
		{
			Error=TEXT("Each refined river must reference an open carve corridor in the manager's modifier library.");
			return false;
		}
		if (!M->ValidateDefinition(Error)) return false;
		auto& S=Shapes.AddDefaulted_GetRef();
		S.Id=R->WaterId;
		S.Modifier=R->ChannelModifierId;
		S.Width=R->WidthMeters;
		S.Depth=R->DepthMeters;
		S.Bank=R->BankWidthMeters;
		S.Speed=R->SpeedMetersPerSecond;
		S.Strength=R->MeanderStrength;
		S.Core=M->Profile.Corridor.FlatCoreFraction;
		if (M->CrossSection) S.Section=M->CrossSection->FloatCurve;
		if (M->EdgeFalloff) S.Falloff=M->EdgeFalloff->FloatCurve;
		if (!FMath::IsFinite(S.Width) || S.Width<=0 || !(S.Depth>0 && S.Depth<=MaxDepth) ||
			!FMath::IsFinite(S.Bank) || S.Bank<0 || !FMath::IsFinite(S.Speed) || S.Speed<0 ||
			!(S.Strength>=0 && S.Strength<=1) || !CopyFactor(R->WidthByFlow.Get(),S.WidthCurve) ||
			!CopyFactor(R->DepthByFlow.Get(),S.DepthCurve))
		{
			Error=S.Id.ToString()+TEXT(" needs valid channel dimensions, meander and positive flow multiplier keys.");
			return false;
		}
	}
	Shapes.Sort([](const FShape& A,const FShape& B){return A.Id.LexicalLess(B.Id);});
	return true;
}

void FPWGRiverPaths::WriteKey(FArchive& Ar)
{
	Ar << AllowFalls << FallDrop << FallGrade << FaceMeters << RapidStart << RapidFull << MixMeters;
	Ar << Enabled << Spacing << Scale << Amplitude << Handle << MaxDepth << Seed;
	int32 Count=Shapes.Num();
	Ar << Count;
	for (auto& S : Shapes)
	{
		Ar << S.Id << S.Modifier << S.Width << S.Depth << S.Bank << S.Speed << S.Strength << S.Core;
		for (auto* Curve : {&S.WidthCurve,&S.DepthCurve,&S.Section,&S.Falloff})
			FRichCurve::StaticStruct()->SerializeBin(Ar,Curve);
	}
}

int64 FPWGRiverPaths::ExtraBytes(int32 Cells)
{
	return int64(Cells)*Cells*(sizeof(FPiece)+sizeof(int32));
}

bool FPWGRiverPaths::Build(const FPWGRiverNetwork& Network,const FPWGHydrologyLayout& Layout,
	FIntPoint Region,const TAtomic<bool>& Cancel)
{
	if (!Enabled) return true;
	const auto& Edges=Network.Segments;
	Pieces.SetNum(Edges.Num());
	TArray<int32> Prev;
	Prev.Init(INDEX_NONE,Edges.Num());
	auto Position=[&](FIntPoint P){return Layout.Position(Region,P.X,P.Y);};
	for (int32 I=0; I<Edges.Num(); ++I)
	{
		if (Cancel.Load()) return false;
		const auto& E=Edges[I];
		auto& P=Pieces[I];
		P.Next=E.DownstreamIndex;
		if (P.Next!=INDEX_NONE && Edges[P.Next].UpstreamCount==1) Prev[P.Next]=I;
		P.A=Position(E.FromCell);
		P.D=Position(E.ToCell);
		P.Shape=Shapes.IndexOfByPredicate([&](const FShape& S){return S.Id==E.RiverId;});
		if (P.Shape==INDEX_NONE) return false;
		const auto& S=Shapes[P.Shape];
		P.Width=S.Width*Factor(S.WidthCurve,E.NormalizedFlow);
		P.Depth=S.Depth*Factor(S.DepthCurve,E.NormalizedFlow);
		if (!FMath::IsFinite(P.Width) || P.Width<=0 || !FMath::IsFinite(P.Depth) || P.Depth<=0) return false;
		P.Depth=FMath::Min(P.Depth,MaxDepth);
	}

	// Anchor sources, junctions and terminals. Sample world noise independently
	// at ordinary shared nodes so branch enumeration cannot change the path.
	FRandomStream Stream{int32(Seed)};
	const double SaltX=Stream.FRand()*256.;
	const FVector2D Salt(SaltX,Stream.FRand()*256.);
	for (int32 I=0; I<Edges.Num(); ++I)
	{
		if (Prev[I]==INDEX_NONE) continue;
		auto& P=Pieces[I];
		const FVector2D Axis=(P.D-Position(Edges[Prev[I]].FromCell)).GetSafeNormal();
		const FVector2D UV=P.A/(100.*Scale);
		const double Bend=FMath::Clamp(double(FMath::PerlinNoise2D(Salt+
			FVector2D(FMath::Fmod(UV.X,256.),FMath::Fmod(UV.Y,256.)))),-1.,1.);
		P.A+=FVector2D(-Axis.Y,Axis.X)*(Layout.SpacingCm*Amplitude*Shapes[P.Shape].Strength*Bend);
	}
	for (auto& P : Pieces) if (P.Next!=INDEX_NONE) P.D=Pieces[P.Next].A;
	auto Axis=[&](int32 I){return (Pieces[I].D-Pieces[I].A).GetSafeNormal();};
	auto Tangent=[&](int32 I)
	{
		if (Prev[I]==INDEX_NONE) return Axis(I);
		return (Axis(Prev[I])+Axis(I)).GetSafeNormal();
	};
	for (int32 I=0; I<Edges.Num(); ++I)
	{
		if (Cancel.Load()) return false;
		auto& P=Pieces[I];
		const double H=Handle*(P.D-P.A).Size();
		P.B=P.A+Tangent(I)*H;
		P.C=P.D-(P.Next!=INDEX_NONE ? Tangent(P.Next) : Axis(I))*H;
		// Maximum Bezier derivative bounds the distance per parameter interval.
		const double Bound=.03*FMath::Max3((P.B-P.A).Size(),(P.C-P.B).Size(),(P.D-P.C).Size());
		if (!FMath::IsFinite(Bound) || Bound<=0 || Bound/Spacing>=MAX_int32) return false;
		P.Intervals=FMath::Max(AllowFalls ? 4 : 1,FMath::CeilToInt(Bound/Spacing));
		const int32 Steps=FMath::Clamp(P.Intervals,8,64);
		FVector2D Last=P.A;
		P.Length=0;
		for (int32 K=1; K<=Steps; ++K)
		{
			const auto XY=CenterAt(P,double(K)/Steps);
			P.Length+=(XY-Last).Size()*.01;
			Last=XY;
		}
	}
	return !Cancel.Load();
}

bool FPWGRiverPaths::Sample(int32 Index,double T,FPWGRiverSection& Out) const
{
	Out={};
	if (!Pieces.IsValidIndex(Index) || !(T>=0 && T<=1)) return false;
	const auto& P=Pieces[Index];
	const auto& Q=P.Next==INDEX_NONE ? P : Pieces[P.Next];
	const auto& A=Shapes[P.Shape];
	const auto& B=Shapes[Q.Shape];
	const double U=1.-T;
	Out.CenterCm=CenterAt(P,T);
	Out.Tangent=((P.B-P.A)*(U*U)+(P.C-P.B)*(2*U*T)+(P.D-P.C)*(T*T)).GetSafeNormal();
	if (Out.Tangent.IsNearlyZero()) return false;
	Out.Right={-Out.Tangent.Y,Out.Tangent.X};
	const double W=T*T*(3.-2.*T);
	Out.WidthMeters=U==0 ? Q.Width : FMath::Lerp(P.Width,Q.Width,W);
	Out.DepthMeters=U==0 ? Q.Depth : FMath::Lerp(P.Depth,Q.Depth,W);
	Out.BankWidthMeters=FMath::Lerp(double(A.Bank),double(B.Bank),W);
	Out.SpeedMetersPerSecond=FMath::Lerp(double(A.Speed),double(B.Speed),W);
	Out.RiverId=U==0 ? B.Id : A.Id;
	Out.ChannelModifierId=U==0 ? B.Modifier : A.Modifier;
	const auto Edge=Out.Right*(50.*Out.WidthMeters);
	const auto Bank=Edge+Out.Right*(100.*Out.BankWidthMeters);
	Out.LeftEdgeCm=Out.CenterCm-Edge;
	Out.RightEdgeCm=Out.CenterCm+Edge;
	Out.LeftBankCm=Out.CenterCm-Bank;
	Out.RightBankCm=Out.CenterCm+Bank;
	return true;
}

bool FPWGRiverPaths::Offset(int32 Index,double T,double Meters,FVector2D& XY,double& Bed,double& Weight) const
{
	XY=FVector2D::ZeroVector;
	Bed=Weight=0;
	FPWGRiverSection S;
	if (!FMath::IsFinite(Meters) || !Sample(Index,T,S)) return false;
	XY=S.CenterCm+S.Right*(100.*Meters);
	if (XY.ContainsNaN()) return false;
	const auto& P=Pieces[Index];
	const auto& Q=P.Next==INDEX_NONE ? P : Pieces[P.Next];
	const auto& A=Shapes[P.Shape];
	const auto& B=Shapes[Q.Shape];
	const double Half=S.WidthMeters*.5;
	const double Distance=FMath::Abs(Meters);
	const double W=T*T*(3.-2.*T);
	if (Distance<=Half)
	{
		auto Depth=[&](const FShape& Shape)
		{
			return double(PWGGeometry::Weight(Shape.Section,(Distance/Half-Shape.Core)/(1.-Shape.Core)));
		};
		Bed=S.DepthMeters*FMath::Lerp(Depth(A),Depth(B),W);
		Weight=1;
	}
	else if (S.BankWidthMeters>0)
	{
		const double V=(Distance-Half)/S.BankWidthMeters;
		Weight=FMath::Lerp(double(PWGGeometry::Weight(A.Falloff,V)),double(PWGGeometry::Weight(B.Falloff,V)),W);
	}
	return true;
}
