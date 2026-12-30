// Developed by Neko Creative Technologies
#include "Terrain/Travel/PWGAuthoredTravel.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Travel/PWGTravelClip.h"
#include "Algo/Reverse.h"

namespace
{
	struct FRibbon
	{
		FPWGTravelRibbon Data;
		FBox2D Bounds{ForceInit};
		TArray<FBox2D> Segments;
	};

	struct FConnection
	{
		FPWGTravelConnection Data;
		FVector From,To;
		FBox2D Bounds{ForceInit};
	};

	bool Prepare(const FPWGTravelRibbon& In,FRibbon& Out)
	{
		if (In.SurfaceId.IsNone() || In.Stations.Num()<2) return false;
		for (int32 I=0; I<In.Stations.Num(); ++I)
		{
			const auto& B=In.Stations[I];
			if (B.Left.ContainsNaN() || B.Right.ContainsNaN()) return false;
			if (!I) continue;
			const auto& A=In.Stations[I-1];
			const FVector2D V[]={FVector2D(A.Left),FVector2D(A.Right),FVector2D(B.Right),FVector2D(B.Left)};
			double Previous=0;
			FBox2D Segment(ForceInit);
			for (int32 J=0; J<4; ++J)
			{
				Segment+=V[J];
				const double Turn=(V[(J+1)%4]-V[J])^(V[(J+2)%4]-V[(J+1)%4]);
				if (!FMath::IsFinite(Turn) || FMath::Abs(Turn)<=UE_DOUBLE_SMALL_NUMBER ||
					(J && ((Turn>0)!=(Previous>0)))) return false;
				Previous=Turn;
			}
			Out.Segments.Add(Segment);
			Out.Bounds+=Segment;
		}
		Out.Data=In;
		return true;
	}

	bool Anchor(const FPWGTravelAnchor& A,const TMap<FName,TSharedPtr<const FRibbon>>& Ribbons,FVector& Out)
	{
		if (A.SurfaceId.IsNone()) Out=A.WorldPointCm;
		else
		{
			const auto* R=Ribbons.Find(A.SurfaceId);
			if (!R || !(*R)->Data.Stations.IsValidIndex(A.StationIndex)) return false;
			const auto& S=(*R)->Data.Stations[A.StationIndex];
			Out=S.Left*.5+S.Right*.5;
		}
		return !Out.ContainsNaN();
	}

	template<class T> bool Same(const T& A,const T& B)
	{
		return T::StaticStruct()->CompareScriptStruct(&A,&B,0);
	}

	bool LinkRange(FVector A,FVector B,double Length,double Radius,FVector2D& Out)
	{
		double Lo=0,Hi=1;
		for (int32 Axis=0; Axis<2; ++Axis)
		{
			const double Low=Axis ? -Radius : 0, High=Axis ? Radius : Length, D=B[Axis]-A[Axis];
			if (FMath::Abs(D)<=UE_DOUBLE_SMALL_NUMBER)
			{
				if (A[Axis]<Low-UE_DOUBLE_SMALL_NUMBER || A[Axis]>High+UE_DOUBLE_SMALL_NUMBER) return false;
				continue;
			}
			const double X=(Low-A[Axis])/D,Y=(High-A[Axis])/D;
			Lo=FMath::Max(Lo,FMath::Min(X,Y)); Hi=FMath::Min(Hi,FMath::Max(X,Y));
			if (Hi<Lo) return false;
		}
		const double X=FMath::Lerp(A.X,B.X,Lo),Y=FMath::Lerp(A.X,B.X,Hi);
		Out={FMath::Clamp(FMath::Min(X,Y),0.,Length),FMath::Clamp(FMath::Max(X,Y),0.,Length)};
		return true;
	}
}

struct FPWGAuthoredRegistry
{
	TMap<FName,TSharedPtr<const FRibbon>> Ribbons;
	TMap<FName,FConnection> Links;
};

bool APWGTerrainManager::ApplyAuthoredTravelNetwork(const FPWGTravelNetwork& Network,FString& Error)
{
	check(IsInGameThread());
	Error.Reset();
	FPWGAuthoredRegistry Next;
	if (AuthoredRegistry) Next=*AuthoredRegistry;
	TArray<FBox2D> Changed;
	TSet<FName> Seen,Edited;
	for (const auto& In : Network.Surfaces)
	{
		if (Seen.Contains(In.SurfaceId)) { Error=TEXT("Duplicate surface ID in batch."); return false; }
		Seen.Add(In.SurfaceId);
		if (const auto* Old=Next.Ribbons.Find(In.SurfaceId))
		{
			if (Same((*Old)->Data,In)) continue;
			Changed.Add((*Old)->Bounds);
		}
		auto R=MakeShared<FRibbon>();
		if (!Prepare(In,*R))
		{
			Error=FString::Printf(TEXT("Surface '%s' needs a stable ID and finite, convex station strips."),*In.SurfaceId.ToString());
			return false;
		}
		Edited.Add(In.SurfaceId);
		Changed.Add(R->Bounds);
		Next.Ribbons.Add(In.SurfaceId,R);
	}
	Seen.Reset();
	TSet<FName> ChangedLinks;
	for (const auto& In : Network.Connections)
	{
		if (In.ConnectionId.IsNone() || Seen.Contains(In.ConnectionId))
		{ Error=TEXT("Missing or duplicate connection ID in batch."); return false; }
		Seen.Add(In.ConnectionId);
		auto& C=Next.Links.FindOrAdd(In.ConnectionId);
		if (C.Bounds.bIsValid && Same(C.Data,In)) continue;
		C.Data=In; ChangedLinks.Add(In.ConnectionId);
	}
	for (auto& Pair : Next.Links)
	{
		auto& C=Pair.Value;
		if (!ChangedLinks.Contains(Pair.Key) && !Edited.Contains(C.Data.From.SurfaceId) && !Edited.Contains(C.Data.To.SurfaceId)) continue;
		if (C.Bounds.bIsValid) Changed.Add(C.Bounds);
		if ((C.Data.From.SurfaceId.IsNone() && C.Data.To.SurfaceId.IsNone()) ||
			!Anchor(C.Data.From,Next.Ribbons,C.From) || !Anchor(C.Data.To,Next.Ribbons,C.To))
		{ Error=FString::Printf(TEXT("Connection '%s' needs valid anchors and at least one authored surface."),*Pair.Key.ToString()); return false; }
		C.Bounds=FBox2D(ForceInit); C.Bounds+=FVector2D(C.From); C.Bounds+=FVector2D(C.To);
		Changed.Add(C.Bounds);
	}
	if (!Changed.IsEmpty())
	{
		AuthoredRegistry=MakeShared<FPWGAuthoredRegistry>(MoveTemp(Next));
		InvalidateTravelAreas(Changed);
	}
	return true;
}

bool APWGTerrainManager::RemoveAuthoredTravelSurface(FName Id)
{
	if (!AuthoredRegistry) return false;
	auto* R=AuthoredRegistry->Ribbons.Find(Id);
	if (!R) return false;
	TArray<FBox2D> Changed{(*R)->Bounds};
	for (auto It=AuthoredRegistry->Links.CreateIterator();It;++It)
	{
		const auto& C=It.Value();
		if (C.Data.From.SurfaceId!=Id && C.Data.To.SurfaceId!=Id) continue;
		Changed.Add(C.Bounds); It.RemoveCurrent();
	}
	AuthoredRegistry->Ribbons.Remove(Id);
	InvalidateTravelAreas(Changed);
	return true;
}

bool APWGTerrainManager::RemoveAuthoredTravelConnection(FName Id)
{
	if (!AuthoredRegistry) return false;
	FConnection C;
	if (!AuthoredRegistry->Links.RemoveAndCopyValue(Id,C)) return false;
	InvalidateTravelAreas(MakeArrayView(&C.Bounds,1));
	return true;
}

FPWGTravelNetwork APWGTerrainManager::CaptureAuthoredTravelNetwork() const
{
	FPWGTravelNetwork Out;
	if (!AuthoredRegistry) return Out;
	for (const auto& P : AuthoredRegistry->Ribbons) Out.Surfaces.Add(P.Value->Data);
	for (const auto& P : AuthoredRegistry->Links) Out.Connections.Add(P.Value.Data);
	Out.Surfaces.Sort([](const auto& A,const auto& B){return A.SurfaceId.LexicalLess(B.SurfaceId);});
	Out.Connections.Sort([](const auto& A,const auto& B){return A.ConnectionId.LexicalLess(B.ConnectionId);});
	return Out;
}

bool APWGTerrainManager::QueryAuthoredTravel(const TArray<FVector2D>& Route,double Width,FPWGAuthoredTravelResult& Out,FString& Error) const
{
	Out={}; Error.Reset();
	if (Route.Num()<2 || Route.Num()>TravelSettings.MaxRoutePoints || !FMath::IsFinite(Width) || Width<0)
	{ Error=TEXT("Invalid route size or width."); return false; }
	double Total=0;
	for (int32 I=0; I<Route.Num(); ++I)
	{
		if (Route[I].ContainsNaN()) { Error=TEXT("Route must be finite."); return false; }
		if (!I) continue;
		const double Length=(Route[I]-Route[I-1]).Size();
		Total+=Length;
		if (!FMath::IsFinite(Total) || Length<=UE_DOUBLE_SMALL_NUMBER)
		{ Error=TEXT("Route requires finite, positive-length legs."); return false; }
	}
	for (int32 I=0; I<Route.Num()/2; ++I)
	{
		const auto A=Route[I],B=Route.Last(I);
		if (A==B) continue;
		if (A.X==B.X ? A.Y>B.Y : A.X>B.X)
		{
			auto Canonical=Route; Algo::Reverse(Canonical);
			return ReadAuthoredTravel(Canonical,Width,TravelSettings.MaxAuthoredCandidates,true,Out,Error);
		}
		break;
	}
	return ReadAuthoredTravel(Route,Width,TravelSettings.MaxAuthoredCandidates,false,Out,Error);
}

bool APWGTerrainManager::ReadAuthoredTravel(const TArray<FVector2D>& Path,double Width,int32 Budget,bool Reverse,
	FPWGAuthoredTravelResult& Out,FString& Error) const
{
	using namespace PWGTravelClip;
	Out={};
	if (Budget<1) { Error=TEXT("Invalid authored query budget."); return false; }
	if (!AuthoredRegistry) return true;
	FPWGAuthoredTravelResult Hits;
	double Base=0;
	for (int32 I=1; I<Path.Num(); ++I)
	{
		const auto A=Path[I-1],D=Path[I]-A;
		const double Length=D.Size();
		const auto Along=D/Length,Side=FVector2D(-Along.Y,Along.X);
		FBox2D Area(ForceInit); Area+=A; Area+=Path[I]; Area=Area.ExpandBy(Side.GetAbs()*(Width*.5));
		auto Local=[&](FVector P)
		{
			const auto V=FVector2D(P)-A;
			return FVector(V|Along,V|Side,P.Z);
		};
		for (const auto& Pair : AuthoredRegistry->Ribbons)
		{
			const auto& R=*Pair.Value;
			if (!Area.Intersect(R.Bounds)) continue;
			for (int32 J=0; J<R.Segments.Num(); ++J)
			{
				if (!Area.Intersect(R.Segments[J])) continue;
				if (Budget<2) { Error=TEXT("Authored travel candidate budget exceeded."); return false; }
				Budget-=2;
				const auto& S=R.Data.Stations[J]; const auto& T=R.Data.Stations[J+1];
				const FVector P[]={Local(S.Left),Local(S.Right),Local(T.Left),Local(T.Right)};
				for (int32 Face=0; Face<2; ++Face)
				{
					const FPolygon Tri{P[Face],P[Face ? 3 : 1],P[2]};
					FVector2D Range=FVector2D::ZeroVector,Level=FVector2D::ZeroVector;
					if (Project(Tri,0,Length,Range,Level))
					{
						auto& H=Hits.CenterSections.AddDefaulted_GetRef();
						H.SurfaceId=Pair.Key; H.Tags=R.Data.Tags;
						H.DistanceCm=Range+FVector2D(Base,Base); H.ElevationCm=Level; H.bTerrainSupported=R.Data.bTerrainSupported;
					}
					if (Project(Tri,Width*.5,Length,Range,Level))
					{
						auto& H=Hits.CorridorSpans.AddDefaulted_GetRef();
						H.SurfaceId=Pair.Key; H.Tags=R.Data.Tags; H.DistanceCm=Range+FVector2D(Base,Base);
					}
				}
			}
		}
		for (const auto& Pair : AuthoredRegistry->Links)
		{
			const auto& C=Pair.Value;
			if (!Area.Intersect(C.Bounds)) continue;
			if (Budget<=0) { Error=TEXT("Authored travel candidate budget exceeded."); return false; }
			--Budget;
			FVector2D Range;
			if (!LinkRange(Local(C.From),Local(C.To),Length,Width*.5,Range)) continue;
			auto& H=Hits.Connections.AddDefaulted_GetRef();
			H.Connection=C.Data; H.FromCm=C.From; H.ToCm=C.To; H.DistanceCm=Range+FVector2D(Base,Base);
		}
		Base+=Length;
	}
	if (Reverse)
	{
		auto Flip=[Base](FVector2D R){return FVector2D(Base-R.Y,Base-R.X);};
		for (auto& H : Hits.CenterSections) { H.DistanceCm=Flip(H.DistanceCm); Swap(H.ElevationCm.X,H.ElevationCm.Y); }
		for (auto& H : Hits.CorridorSpans) H.DistanceCm=Flip(H.DistanceCm);
		for (auto& H : Hits.Connections) H.DistanceCm=Flip(H.DistanceCm);
	}
	auto Order=[](const FPWGAuthoredSpan& A,const FPWGAuthoredSpan& B)
	{
		if (A.DistanceCm.X!=B.DistanceCm.X) return A.DistanceCm.X<B.DistanceCm.X;
		if (A.DistanceCm.Y!=B.DistanceCm.Y) return A.DistanceCm.Y<B.DistanceCm.Y;
		return A.SurfaceId.LexicalLess(B.SurfaceId);
	};
	Hits.CenterSections.Sort([&](const auto& A,const auto& B)
	{
		if (Order(A,B)) return true;
		if (Order(B,A)) return false;
		if (A.ElevationCm.X!=B.ElevationCm.X) return A.ElevationCm.X<B.ElevationCm.X;
		return A.ElevationCm.Y<B.ElevationCm.Y;
	});
	Hits.CorridorSpans.Sort([&](const auto& A,const auto& B)
	{
		return A.SurfaceId==B.SurfaceId ? Order(A,B) : A.SurfaceId.LexicalLess(B.SurfaceId);
	});
	TArray<FPWGAuthoredSpan> Merged;
	for (const auto& H : Hits.CorridorSpans)
	{
		if (Merged.Num() && Merged.Last().SurfaceId==H.SurfaceId && H.DistanceCm.X<=Merged.Last().DistanceCm.Y+UE_DOUBLE_SMALL_NUMBER)
			Merged.Last().DistanceCm.Y=FMath::Max(Merged.Last().DistanceCm.Y,H.DistanceCm.Y);
		else Merged.Add(H);
	}
	Hits.CorridorSpans=MoveTemp(Merged);
	Hits.CorridorSpans.Sort(Order);
	Hits.Connections.Sort([](const auto& A,const auto& B)
	{
		if (A.DistanceCm.X!=B.DistanceCm.X) return A.DistanceCm.X<B.DistanceCm.X;
		if (A.DistanceCm.Y!=B.DistanceCm.Y) return A.DistanceCm.Y<B.DistanceCm.Y;
		return A.Connection.ConnectionId.LexicalLess(B.Connection.ConnectionId);
	});
	// The same endpoint can be hit by both incident route legs at a turn.
	for (int32 I=Hits.Connections.Num()-1; I>0; --I)
	{
		const auto& A=Hits.Connections[I-1];
		const auto& B=Hits.Connections[I];
		if (A.Connection.ConnectionId==B.Connection.ConnectionId && A.DistanceCm==B.DistanceCm)
			Hits.Connections.RemoveAt(I,1,EAllowShrinking::No);
	}
	Out=MoveTemp(Hits);
	return true;
}
