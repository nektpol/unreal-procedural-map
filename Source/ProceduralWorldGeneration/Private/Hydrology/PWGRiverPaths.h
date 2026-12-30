// Developed by Neko Creative Technologies
#pragma once
#include "Hydrology/PWGRiverNetwork.h"
#include "Curves/RichCurve.h"

class UPWGModifierLibrary;

struct FPWGRiverPaths
{
	struct FShape
	{
		FName Id, Modifier;
		float Width, Depth, Bank, Speed, Strength, Core;
		FRichCurve WidthCurve, DepthCurve, Section, Falloff;
	};
	struct FPiece
	{
		FVector2D A,B,C,D;
		int32 Shape=INDEX_NONE;
		int32 Next=INDEX_NONE;
		double Width=0, Depth=0, Length=0;
		int32 Intervals=0;
	};
	TArray<FShape> Shapes;
	TArray<FPiece> Pieces;
	bool Enabled=false;
	double Spacing=0, Scale=0, Amplitude=0, Handle=0, MaxDepth=0;
	bool AllowFalls=false;
	double FallDrop=0, FallGrade=0, FaceMeters=0, RapidStart=0, RapidFull=1, MixMeters=0;
	uint32 Seed=0;

	bool Capture(const UPWGHydrologyLibrary& Library,const UPWGModifierLibrary* Modifiers,int32 WorldSeed,FString& Error);
	void WriteKey(FArchive& Ar);
	static int64 ExtraBytes(int32 Cells);
	bool Build(const FPWGRiverNetwork& Network,const FPWGHydrologyLayout& Layout,FIntPoint Region,const TAtomic<bool>& Cancel);
	bool Sample(int32 Index,double T,FPWGRiverSection& Out) const;
	bool Offset(int32 Index,double T,double Meters,FVector2D& XY,double& Bed,double& Weight) const;
};
