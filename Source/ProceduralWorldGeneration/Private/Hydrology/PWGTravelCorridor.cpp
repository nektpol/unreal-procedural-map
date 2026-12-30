// Developed by Neko Creative Technologies
#include "Hydrology/PWGTravelCorridor.h"
#include "Hydrology/PWGHydrologyLibrary.h"
#include "Hydrology/PWGWaterQueryIndex.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Hydrology/PWGTravelScheduler.h"
#include "Algo/Reverse.h"
#include "Terrain/Travel/PWGTravelClip.h"

struct FPWGTravelWork
{
	struct FLeg
	{
		TArray<FVector2D> CenterHits, StripHits;
		TArray<FPWGTravelWaterSection> Sections;
		bool Known = true;
	};
	TArray<FLeg> Legs;
	TArray<FIntPoint> Owners;
	
	int32 Current = 0, Candidates = 0;
	double Stride = 0, HalfCell = 0;
	bool Reverse = false, OverLimit = false;
};

namespace
{
	using namespace PWGTravelClip;

	bool GatherOwners(const TArray<FVector2D>& Path,double Width,int32 Limit,FPWGTravelWork& Work)
	{
		TSet<FIntPoint> Unique;
		auto Cell=[&](double X){return FMath::FloorToDouble((X+Work.HalfCell)/Work.Stride);};
		for (int32 I=1; I<Path.Num(); ++I)
		{
			const auto A=Path[I-1], B=Path[I], Dir=(B-A).GetSafeNormal();
			const FVector2D Side(-Dir.Y*Width,Dir.X*Width);
			FPolygon Strip{FVector(A-Side,0),FVector(B-Side,0),FVector(B+Side,0),FVector(A+Side,0)};
			FBox2D Box(ForceInit);
			for (auto P : Strip) Box+=FVector2D(P);
			if (!FMath::IsFinite(Box.GetArea()) || Cell(Box.Min.GetMin())<=MIN_int32 ||
				Cell(Box.Max.GetMax())>=MAX_int32 || Cell(Box.Max.Y)-Cell(Box.Min.Y)>=Limit) return false;
			for (int64 Y=int64(Cell(Box.Min.Y)); Y<=int64(Cell(Box.Max.Y)); ++Y)
			{
				FPolygon Row=Strip;
				Clip(Row,1,Y*Work.Stride-Work.HalfCell,true);
				Clip(Row,1,(Y+1)*Work.Stride-Work.HalfCell,false);
				if (Row.IsEmpty()) continue;
				FBox2D Bounds(ForceInit);
				for (auto P : Row) Bounds+=FVector2D(P);
				for (int64 X=int64(Cell(Bounds.Min.X)); X<=int64(Cell(Bounds.Max.X)); ++X)
				{
					Unique.Add(FIntPoint(int32(X),int32(Y)));
					if (Unique.Num()>Limit) return false;
				}
			}
		}
		Work.Owners=Unique.Array();
		Work.Owners.Sort([](FIntPoint A,FIntPoint B){return A.X==B.X ? A.Y<B.Y : A.X<B.X;});
		return !Work.Owners.IsEmpty();
	}

	void Append(TArray<FPWGTravelSpan>& Out,double Start,double End,EPWGTravelCoverage Coverage)
	{
		if (End<=Start) return;
		if (Out.Num() && Out.Last().Coverage==Coverage && Out.Last().EndCm==Start) Out.Last().EndCm=End;
		else Out.Add({Start,End,Coverage});
	}

	// Range along which the entire cross section fits in a single verified tile.
	FVector2D ContainedRange(FVector2D A,FVector2D D,FVector2D Extent,const FBox2D& Tile,double Length)
	{
		double Lo=0,Hi=1;
		for (int32 Axis=0; Axis<2; ++Axis)
		{
			const double Min=Tile.Min[Axis]+Extent[Axis], Max=Tile.Max[Axis]-Extent[Axis];
			if (Min>Max) return FVector2D::ZeroVector;
			if (D[Axis]==0)
			{
				if (A[Axis]<Min || A[Axis]>Max || A[Axis]==Tile.Max[Axis]) return FVector2D::ZeroVector;
				continue;
			}
			const double U=(Min-A[Axis])/D[Axis], V=(Max-A[Axis])/D[Axis];
			Lo=FMath::Max(Lo,FMath::Min(U,V)); Hi=FMath::Min(Hi,FMath::Max(U,V));
		}
		return Hi>Lo ? FVector2D(Lo*Length,Hi*Length) : FVector2D::ZeroVector;
	}

	void Partition(TArray<FPWGTravelSpan>& Out,TArray<FVector2D>& Hits,double Base,double Length,FVector2D Known)
	{
		using E=EPWGTravelCoverage;
		double Cursor=Base+Known.X;
		const double Limit=Base+Known.Y;
		Append(Out,Base,Cursor,E::Unknown);
		Hits.Sort([](const auto& X,const auto& Y){return X.X<Y.X;});
		for (const auto& H : Hits)
		{
			const double Start=FMath::Max(Cursor,Base+H.X), End=FMath::Min(Limit,Base+H.Y);
			if (End<=Start) continue;
			if (Start-Cursor>UE_DOUBLE_SMALL_NUMBER) Append(Out,Cursor,Start,E::Dry);
			Append(Out,Start-Cursor<=UE_DOUBLE_SMALL_NUMBER ? Cursor : Start,End,E::Wet);
			Cursor=End;
		}
		Append(Out,Cursor,Limit,E::Dry);
		Append(Out,Limit,Base+Length,E::Unknown);
	}


}

UPWGTravelCorridor* APWGTerrainManager::RequestTravelCorridor(const TArray<FVector2D>& RouteCm,double WidthCm,FString& Error)
{
	Error.Reset();
	if (!HydrologyLibrary || !HydrologyLibrary->Drainage || RouteCm.Num()<2 ||
		RouteCm.Num()>TravelSettings.MaxRoutePoints || TravelSettings.MaxCandidatePatches<1 || TravelSettings.MaxAuthoredCandidates<1 || TravelSettings.MaxRegionalWindows<1 || !FMath::IsFinite(WidthCm) || WidthCm<0 ||
		!FMath::IsFinite(TravelSettings.GroundSpacingCm) || TravelSettings.GroundSpacingCm<1 || TravelSettings.MaxGroundSamples<2)
	{
		Error=TEXT("Invalid corridor geometry, hydrology library or travel settings."); return nullptr;
	}
	double Total=0;
	for (int32 I=0; I<RouteCm.Num(); ++I)
	{
		FIntPoint Region;
		if (RouteCm[I].ContainsNaN() || !LocateHydrologyRegion(RouteCm[I],Region))
		{ Error=TEXT("Route point outside the supported world."); return nullptr; }
		if (!I) continue;
		const double Length=(RouteCm[I]-RouteCm[I-1]).Size();
		Total+=Length;
		if (Length<=UE_DOUBLE_SMALL_NUMBER || !FMath::IsFinite(Total))
		{ Error=TEXT("Route requires finite, positive-length legs."); return nullptr; }
	}
	auto* Handle=NewObject<UPWGTravelCorridor>(this);
	Handle->Settings=TravelSettings; Handle->Path=RouteCm; Handle->HalfWidth=.5*WidthCm;
	
	Handle->Work=MakeShared<FPWGTravelWork>();
	auto& W=*Handle->Work;
	W.Legs.SetNum(RouteCm.Num()-1);
	W.Candidates=TravelSettings.MaxCandidatePatches;
	// Normalize traversal before allocating budgets or doing floating-point geometry.
	for (int32 I=0; I<RouteCm.Num()/2; ++I)
	{
		const auto A=RouteCm[I], B=RouteCm.Last(I);
		if (A.X==B.X && A.Y==B.Y) continue;
		W.Reverse=A.X==B.X ? A.Y>B.Y : A.X>B.X;
		break;
	}
	Handle->bCallerReversed=W.Reverse;
	if (W.Reverse) Algo::Reverse(Handle->Path);
	const auto* G=HydrologyLibrary->Generation.Get();
	W.HalfCell=G->SampleSpacingMeters*50.;
	W.Stride=2.*W.HalfCell*G->CellsPerRegion;
	W.OverLimit=!GatherOwners(Handle->Path,Handle->HalfWidth,TravelSettings.MaxRegionalWindows,W);
	if (W.OverLimit)
	{
		// Avoid enumerating an unbounded strip. Preserve verified coverage at its canonical endpoint.
		const FVector2D First=(Handle->Path[0]+FVector2D(W.HalfCell,W.HalfCell))/W.Stride;
		W.Owners={FIntPoint(FMath::FloorToInt(First.X),FMath::FloorToInt(First.Y))};
		Handle->Diagnostic=TEXT("Route exceeds the regional budget; only the canonical endpoint region is verified.");
	}
	if (!TravelScheduler) TravelScheduler=MakeShared<FPWGTravelScheduler>();
	if (!TravelScheduler->Submit(*this,*Handle,Error)) return nullptr;
	return Handle;
}

void UPWGTravelCorridor::Fail(const FString& Reason)
{
	Work.Reset(); State=EPWGGridState::Failed; Diagnostic=Reason;
}

void UPWGTravelCorridor::Cancel()
{
	if (State!=EPWGGridState::Pending) return;
	Work.Reset(); State=EPWGGridState::Cancelled;
}

void UPWGTravelCorridor::MarkStale()
{
	if (State==EPWGGridState::Pending || State==EPWGGridState::Ready)
	{
		Work.Reset(); State=EPWGGridState::Stale;
		Diagnostic=TEXT("Travel inputs changed. Refresh this route to obtain current data.");
	}
}

FIntPoint UPWGTravelCorridor::NextOwner() const
{
	return Work->Owners[Work->Current];
}

void UPWGTravelCorridor::AcceptOwner(APWGTerrainManager& Manager,const FPWGWaterQueryIndex& Water)
{
	ReadOwner(Water);
	if (++Work->Current==Work->Owners.Num())
	{
		Finish(Manager);
		Work.Reset();
	}
}

bool UPWGTravelCorridor::IsCurrent()
{
	auto* M=Cast<APWGTerrainManager>(GetOuter());
	if (!IsValid(M) || !M->TravelScheduler) return false;
	M->TravelScheduler->Sync(*M);
	return State==EPWGGridState::Ready;
}

UPWGTravelCorridor* UPWGTravelCorridor::Refresh(FString& Error)
{
	auto* M=Cast<APWGTerrainManager>(GetOuter());
	if (!IsValid(M) || M->IsActorBeingDestroyed()) { Error=TEXT("Travel manager unavailable."); return nullptr; }
	if (!bCallerReversed) return M->RequestTravelCorridor(Path,2*HalfWidth,Error);
	auto Original=Path;
	Algo::Reverse(Original);
	return M->RequestTravelCorridor(Original,2*HalfWidth,Error);
}

void UPWGTravelCorridor::ReadOwner(const FPWGWaterQueryIndex& Water)
{
	const auto Owner=Work->Owners[Work->Current];
	const FVector2D Lower(Owner.X*Work->Stride-Work->HalfCell,Owner.Y*Work->Stride-Work->HalfCell);
	const FBox2D Tile(Lower,Lower+FVector2D(1,1)*Work->Stride);
	for (int32 I=1; I<Path.Num(); ++I)
	{
		auto& Leg=Work->Legs[I-1];
		const auto A=Path[I-1], D=Path[I]-A;
		const double Length=D.Size();
		const FVector2D Along=D/Length, Side(-Along.Y,Along.X);
		FBox2D Box(ForceInit); Box+=A; Box+=Path[I]; Box=Box.ExpandBy(Side.GetAbs()*HalfWidth);
		if (!Leg.Known || !Box.Intersect(Tile)) continue;
		Leg.Known=Water.Visit(Box.Overlap(Tile),[&](const FPWGWaterPatch& P)
		{
			if (Work->Candidates<=0) return false;
			--Work->Candidates;
			for (int32 Face=0; Face<2; ++Face)
			{
				FPolygon Poly{P.Points[Face],P.Points[Face ? 3 : 1],P.Points[2]};
				const auto U=FVector2D(Poly[1]-Poly[0]), V=FVector2D(Poly[2]-Poly[0]);
				if (FMath::Abs(U^V)<=UE_DOUBLE_SMALL_NUMBER) continue;
				for (int32 Axis=0; Axis<2; ++Axis)
				{
					Clip(Poly,Axis,Tile.Min[Axis],true);
					Clip(Poly,Axis,Tile.Max[Axis],false);
				}
				for (auto& Vtx : Poly)
				{
					const auto Relative=FVector2D(Vtx)-A;
					Vtx=FVector(Relative|Along,Relative|Side,Vtx.Z);
				}
				const bool UpperEdge=(D.X==0 && A.X==Tile.Max.X) || (D.Y==0 && A.Y==Tile.Max.Y);
				FVector2D Range,Levels;
				if (!UpperEdge && Project(Poly,0,Length,Range,Levels))
				{
					Leg.CenterHits.Add(Range);
					Leg.Sections.Add({Range,Levels,P.Id});
				}
				if ((HalfWidth>0 || !UpperEdge) && Project(Poly,HalfWidth,Length,Range,Levels)) Leg.StripHits.Add(Range);
			}
			return true;
		});
	}
}

void UPWGTravelCorridor::Finish(APWGTerrainManager& Manager)
{
	double Base=0;
	for (int32 I=1; I<Path.Num(); ++I)
	{
		const auto A=Path[I-1], D=Path[I]-A;
		const double Length=D.Size();
		auto& Leg=Work->Legs[I-1];
		const double Steps=FMath::CeilToDouble(Length/Settings.GroundSpacingCm);
		const int32 FirstSample=!NaturalGround.IsEmpty() && NaturalGround.Last().DistanceCm==Base ? 1 : 0;
		const bool Fits=Steps+1-FirstSample<=Settings.MaxGroundSamples-NaturalGround.Num();
		if (Fits && Leg.Known)
		{
			FVector2D CenterRange(0,Length),StripRange(0,Length);
			if (Work->OverLimit)
			{
				const auto Owner=Work->Owners[0];
				const FVector2D Min(Owner.X*Work->Stride-Work->HalfCell,Owner.Y*Work->Stride-Work->HalfCell);
				const FBox2D Tile(Min,Min+FVector2D(1,1)*Work->Stride);
				const FVector2D Side(-D.Y/Length,D.X/Length);
				CenterRange=ContainedRange(A,D,FVector2D::ZeroVector,Tile,Length);
				StripRange=ContainedRange(A,D,Side.GetAbs()*HalfWidth,Tile,Length);
			}
			Partition(Centerline,Leg.CenterHits,Base,Length,CenterRange);
			Partition(Corridor,Leg.StripHits,Base,Length,StripRange);
			for (auto Section : Leg.Sections)
			{
				Section.DistanceCm+=FVector2D(Base,Base);
				WaterSections.Add(Section);
			}
		}
		else
		{
			Append(Centerline,Base,Base+Length,EPWGTravelCoverage::Unknown);
			Append(Corridor,Base,Base+Length,EPWGTravelCoverage::Unknown);
			Diagnostic=TEXT("Route exceeds regional, sampling or candidate budget.");
		}
		if (Fits)
		{
			for (int64 J=FirstSample; J<=int64(Steps); ++J)
			{
				const double T=J/Steps;
				FTerrainSurfaceData Ground;
				if (!Manager.TryEvaluateOriginalSurfaceData(A+D*T,Ground))
				{
					NaturalGround.Reset(); Centerline.Reset(); Corridor.Reset(); WaterSections.Reset();
					State=EPWGGridState::Failed; Diagnostic=TEXT("Natural ground unavailable."); return;
				}
				NaturalGround.Add({Base+T*Length,Ground.WorldLocation,Ground.SlopeDegrees});
			}
		}
		Base+=Length;
	}
	if (Work->Reverse)
	{
		for (auto* Spans : {&Centerline,&Corridor})
		{
			Algo::Reverse(*Spans);
			for (auto& Span : *Spans)
			{
				Swap(Span.StartCm,Span.EndCm);
				Span.StartCm=Base-Span.StartCm; Span.EndCm=Base-Span.EndCm;
			}
		}
		Algo::Reverse(NaturalGround);
		for (auto& Ground : NaturalGround) Ground.DistanceCm=Base-Ground.DistanceCm;
		for (auto& S : WaterSections)
		{
			S.DistanceCm={Base-S.DistanceCm.Y,Base-S.DistanceCm.X};
			Swap(S.WaterLevelCm.X,S.WaterLevelCm.Y);
		}
	}
	WaterSections.Sort([](const auto& A,const auto& B)
	{
		if (A.DistanceCm.X!=B.DistanceCm.X) return A.DistanceCm.X<B.DistanceCm.X;
		if (A.DistanceCm.Y!=B.DistanceCm.Y) return A.DistanceCm.Y<B.DistanceCm.Y;
		return A.WaterId.LexicalLess(B.WaterId);
	});
	if (!Manager.ReadAuthoredTravel(Path,2*HalfWidth,Settings.MaxAuthoredCandidates,bCallerReversed,AuthoredTravel,Diagnostic))
	{
		Centerline.Reset(); Corridor.Reset(); NaturalGround.Reset(); WaterSections.Reset();
		State=EPWGGridState::Failed;
		return;
	}
	State=EPWGGridState::Ready;
}
