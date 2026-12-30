// Developed by Neko Creative Technologies
#pragma once
#include "Hydrology/PWGWaterQuery.h"

class UPWGWaterDefinition;
struct FPWGWaterPatch
{
	FVector Points[4];
	FVector2D StartVelocity, EndVelocity;
	FName Id, Type;
	EPWGWaterBodyKind Kind;
	double Margin;
	FBox2D Bounds;
};

// Immutable after publication. Leaves hold four-corner sections with the same diagonal as the water mesh.
struct FPWGWaterQueryIndex
{
	struct FNode { FBox2D Bounds; int32 Left, Right, First, Count; };
	FBox2D Window;
	double Freeboard;
	int32 MaxPoints, MaxCandidates;
	TArray<FPWGWaterPatch> Patches;
	TArray<int32> Order;
	TArray<FNode> Nodes;
	void Add(const UPWGWaterDefinition& Body, EPWGWaterBodyKind Kind, FVector A, FVector B, FVector C, FVector D,
		FVector2D StartVelocity = FVector2D::ZeroVector, FVector2D EndVelocity = FVector2D::ZeroVector);
	bool AddLakeAndCoast(const class UPWGHydrologyGrid& Grid, const class UPWGHydrologyLibrary& Library,int32 FirstRow=0,int32 EndRow=MAX_int32);
	void Build();
	bool Visit(const FBox2D& Area, TFunctionRef<bool(const FPWGWaterPatch&)> Callback) const;
private:
	int32 Split(int32 First,int32 Count);
};
