// Developed by Neko Creative Technologies
#include "Hydrology/PWGWaterQueryIndex.h"
#include "Hydrology/PWGPublicationProfile.h"
#include "Hydrology/PWGHydrologyLibrary.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Algo/Sort.h"

void FPWGWaterQueryIndex::Add(const UPWGWaterDefinition& Body, EPWGWaterBodyKind Kind,
	FVector A,FVector B,FVector C,FVector D,FVector2D StartVelocity,FVector2D EndVelocity)
{
	FPWGWaterPatch Patch{{A,B,C,D},StartVelocity,EndVelocity,Body.WaterId,Body.WaterType,Kind,
		Body.Environment ? 100.*Body.Environment->FloodMarginMeters : 0.,FBox2D(ForceInit)};
	for (const FVector& P : Patch.Points) Patch.Bounds += FVector2D(P);
	Patches.Add(Patch);
}

void FPWGWaterQueryIndex::Build()
{
	CSV_SCOPED_TIMING_STAT(PWGPublication, QueryIndex);
	Order.Reserve(Patches.Num());
	for (int32 I=0; I<Patches.Num(); ++I) Order.Add(I);
	if (Order.Num()) Split(0,Order.Num());
}

int32 FPWGWaterQueryIndex::Split(int32 First,int32 Count)
{
	FBox2D Box(ForceInit);
	for (int32 I=First; I<First+Count; ++I) Box+=Patches[Order[I]].Bounds;
	const int32 N=Nodes.Add({Box,INDEX_NONE,INDEX_NONE,First,Count});
	if (Count>8)
	{
		const int32 Axis=Box.GetSize().X>=Box.GetSize().Y ? 0 : 1;
		Algo::Sort(MakeArrayView(Order.GetData()+First,Count),[&](int32 A,int32 B){
			const double X=Patches[A].Bounds.GetCenter()[Axis], Y=Patches[B].Bounds.GetCenter()[Axis];
			return X==Y ? A<B : X<Y;
		});
		const int32 Half=Count/2;
		const int32 Left=Split(First,Half), Right=Split(First+Half,Count-Half);
		Nodes[N].Left=Left;
		Nodes[N].Right=Right;
	}
	return N;
}

bool FPWGWaterQueryIndex::Visit(const FBox2D& Area,TFunctionRef<bool(const FPWGWaterPatch&)> Callback) const
{
	TArray<int32,TInlineAllocator<32>> Stack;
	if (Nodes.Num()) Stack.Add(0);
	while (Stack.Num())
	{
		const auto& N=Nodes[Stack.Pop()];
		if (!Area.Intersect(N.Bounds)) continue;
		if (N.Left!=INDEX_NONE) { Stack.Add(N.Right); Stack.Add(N.Left); continue; }
		for (int32 I=N.First; I<N.First+N.Count; ++I)
		{
			const auto& P=Patches[Order[I]];
			if (Area.Intersect(P.Bounds) && !Callback(P)) return false;
		}
	}
	return true;
}

namespace
{
	// Barycentric coordinates vary linearly along the road. Clip against the
	// three nonnegative coordinates and interpolate the exact local surface Z.
	struct FHit { double Start, End, StartZ, EndZ; FVector2D Velocity; };
	bool IntersectWater(const FPWGWaterPatch& P,int32 Face,FVector2D A,FVector2D B,FHit& Hit)
	{
		const int32 I=Face, J=Face ? 3 : 1, K=2;
		const FVector2D O(P.Points[I]), U=FVector2D(P.Points[J])-O, V=FVector2D(P.Points[K])-O;
		const double Det=U^V;
		if (FMath::Abs(Det)<=UE_DOUBLE_SMALL_NUMBER) return false;
		auto Bary=[&](FVector2D XY)
		{
			const FVector2D D=XY-O;
			const double S=(D^V)/Det, T=(U^D)/Det;
			return FVector(1.-S-T,S,T);
		};
		const FVector From=Bary(A), To=Bary(B);
		double Lo=0,Hi=1;
		for (int32 Axis=0; Axis<3; ++Axis)
		{
			// Shared triangle edges can differ by roundoff when a whole
			// road leg is collinear with a ribbon cross section.
			constexpr double EdgeTolerance=1.e-10;
			const double X=FMath::Abs(From[Axis])<=EdgeTolerance ? 0. : From[Axis];
			const double Y=FMath::Abs(To[Axis])<=EdgeTolerance ? 0. : To[Axis];
			if (X<0 && Y<0) return false;
			if (X<0) Lo=FMath::Max(Lo,X/(X-Y));
			if (Y<0) Hi=FMath::Min(Hi,X/(X-Y));
		}
		if (Hi<Lo) return false;
		const FVector Z(P.Points[I].Z,P.Points[J].Z,P.Points[K].Z);
		const FVector W=FMath::Lerp(From,To,Lo);
		Hit={Lo,Hi,W|Z,FMath::Lerp(From,To,Hi)|Z,FMath::Lerp(P.StartVelocity,P.EndVelocity,Face ? W.Y+W.Z : W.Z)};
		return true;
	}
}

bool APWGTerrainManager::QueryLocalWater(FVector2D XY,FPWGWaterSample& Sample) const
{
	Sample={};
	if (!WaterQueryIndex || XY.ContainsNaN() || !WaterQueryIndex->Window.IsInsideOrOn(XY)) return false;
	FTerrainSurfaceData Ground;
	if (!TryEvaluateProceduralSurfaceData(XY,Ground)) return false;
	Sample.TerrainHeightCm=Ground.Height;
	WaterQueryIndex->Visit(FBox2D(XY,XY),[&](const FPWGWaterPatch& P){
		for (int32 Face=0; Face<2; ++Face)
		{
			FHit H;
			if (!IntersectWater(P,Face,XY,XY,H)) continue;
			if (Sample.bHasWaterSurface && (H.StartZ<Sample.WaterLevelCm ||
				(H.StartZ==Sample.WaterLevelCm && P.Kind>=Sample.Kind))) continue;
			Sample.bHasWaterSurface=true;
			Sample.Kind=P.Kind;
			Sample.WaterId=P.Id;
			Sample.WaterType=P.Type;
			Sample.WaterLevelCm=H.StartZ;
			Sample.VelocityMetersPerSecond=H.Velocity;
			Sample.DepthCm=FMath::Max(0.,H.StartZ-Ground.Height);
			Sample.FloodMarginCm=P.Margin;
		}
		return true;
	});
	return true;
}

bool APWGTerrainManager::AnalyzeRoadWaterCrossings(const TArray<FVector>& Road,
	TArray<FPWGRoadWaterCrossing>& Crossings,FString& Error) const
{
	Crossings.Reset();
	Error.Reset();
	if (!WaterQueryIndex) { Error=TEXT("Publish hydrology before analyzing a road."); return false; }
	const auto& Index=*WaterQueryIndex;
	if (Road.Num()<2 || Road.Num()>Index.MaxPoints)
	{ Error=TEXT("Road point count is outside the configured limit."); return false; }
	for (const auto& P : Road)
		if (P.ContainsNaN() || !Index.Window.IsInsideOrOn(FVector2D(P)))
		{ Error=TEXT("Road must be finite and inside the published window."); return false; }
	TArray<FPWGRoadWaterCrossing> Hits;
	int32 Budget=Index.MaxCandidates;
	double Distance=0;
	for (int32 I=1; I<Road.Num(); ++I)
	{
		const FVector A=Road[I-1], B=Road[I];
		const double Length=(B-A).Size2D();
		if (Length<=UE_DOUBLE_SMALL_NUMBER)
		{ Error=TEXT("Road legs must have positive horizontal length."); return false; }
		FBox2D Bounds(ForceInit); Bounds+=FVector2D(A); Bounds+=FVector2D(B);
		if (!Index.Visit(Bounds,[&](const FPWGWaterPatch& P){
			if (--Budget<0) return false;
			for (int32 Face=0; Face<2; ++Face)
			{
				FHit H;
				if (!IntersectWater(P,Face,FVector2D(A),FVector2D(B),H) || H.End<=H.Start) continue;
				auto& C=Hits.AddDefaulted_GetRef();
				C.WaterId=P.Id; C.Kind=P.Kind;
				C.RoadEntryCm=FMath::Lerp(A,B,H.Start); C.RoadExitCm=FMath::Lerp(A,B,H.End);
				C.StartDistanceCm=Distance+Length*H.Start; C.EndDistanceCm=Distance+Length*H.End;
				C.MinimumClearanceCm=FMath::Min(C.RoadEntryCm.Z-H.StartZ,C.RoadExitCm.Z-H.EndZ);
				C.RequiredClearanceCm=FMath::Max(Index.Freeboard,P.Margin);
			}
			return true;
		})) { Error=TEXT("Road query candidate budget exceeded."); return false; }
		Distance+=Length;
	}
	Hits.Sort([](const auto& A,const auto& B){
		if (A.Kind!=B.Kind) return A.Kind<B.Kind;
		if (A.WaterId!=B.WaterId) return A.WaterId.LexicalLess(B.WaterId);
		return A.StartDistanceCm<B.StartDistanceCm;
	});
	for (const auto& H : Hits)
	{
		if (Crossings.Num())
		{
			auto& C=Crossings.Last();
			if (C.Kind==H.Kind && C.WaterId==H.WaterId && H.StartDistanceCm<=C.EndDistanceCm+UE_KINDA_SMALL_NUMBER)
			{
				if (H.EndDistanceCm>C.EndDistanceCm) { C.EndDistanceCm=H.EndDistanceCm; C.RoadExitCm=H.RoadExitCm; }
				C.MinimumClearanceCm=FMath::Min(C.MinimumClearanceCm,H.MinimumClearanceCm);
				continue;
			}
		}
		Crossings.Add(H);
	}
	for (auto& C : Crossings) C.bMeetsClearance=C.MinimumClearanceCm>=C.RequiredClearanceCm;
	Crossings.Sort([](const auto& A,const auto& B){
		if (A.StartDistanceCm!=B.StartDistanceCm) return A.StartDistanceCm<B.StartDistanceCm;
		if (A.Kind!=B.Kind) return A.Kind<B.Kind;
		return A.WaterId.LexicalLess(B.WaterId);
	});
	return true;
}
