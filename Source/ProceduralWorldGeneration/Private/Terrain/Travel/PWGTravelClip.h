// Developed by Neko Creative Technologies
#pragma once
#include "CoreMinimal.h"

namespace PWGTravelClip
{
	using FPolygon = TArray<FVector,TInlineAllocator<12>>;

	// Convex clipping preserves the linear elevation of each water triangle.
	inline void Clip(FPolygon& Poly,int32 Axis,double Edge,bool KeepHigher)
	{
		FPolygon Result;
		if (Poly.IsEmpty()) return;
		FVector A=Poly.Last();
		for (const FVector B : Poly)
		{
			const bool InsideA=KeepHigher ? A[Axis]>=Edge : A[Axis]<=Edge;
			const bool InsideB=KeepHigher ? B[Axis]>=Edge : B[Axis]<=Edge;
			if (InsideA!=InsideB)
			{
				auto P=FMath::Lerp(A,B,(Edge-A[Axis])/(B[Axis]-A[Axis]));
				P[Axis]=Edge;
				Result.Add(P);
			}
			if (InsideB) Result.Add(B);
			A=B;
		}
		Poly=MoveTemp(Result);
	}

	inline bool Project(FPolygon Poly,double Radius,double Length,FVector2D& Range,FVector2D& Levels)
	{
		Clip(Poly,1,-Radius,true); Clip(Poly,1,Radius,false);
		Clip(Poly,0,0,true); Clip(Poly,0,Length,false);
		if (Poly.IsEmpty()) return false;
		FVector Min=Poly[0], Max=Min;
		for (auto P : Poly)
		{
			if (P.X<Min.X) Min=P;
			if (P.X>Max.X) Max=P;
		}
		Range={Min.X,Max.X}; Levels={Min.Z,Max.Z};
		return Max.X-Min.X>UE_DOUBLE_SMALL_NUMBER;
	}
}
