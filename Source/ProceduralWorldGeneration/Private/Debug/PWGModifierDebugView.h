// Developed by Neko Creative Technologies
#pragma once
#include "Debug/PWGModifierDebugSettings.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"

struct FPWGModifierDebugView
{
	struct FLine { FVector A, B; FColor Color; bool bArrow; };
	struct FLabel { FVector Position; FString Text; FColor Color; };
	struct FBand { double Distance; FColor Color; };
	TArray<FLine> Lines;
	TArray<FLabel> Labels;
	TArray<FString> Status;
	FPWGModifierRequest Request;
	FPWGModifierRecord Preview;
	FPWGModifierDecision Decision;
	bool bPreview = false;
	bool bUpdate = false;
	int64 LastRevision = -1;
	int32 Shown = 0;
	bool bLimited = false;
	bool bUnloaded = false;

	static void Contours(const FPWGModifierRecord& Record, const FBox2D& View,
		const FPWGModifierDebugSettings& Settings, FColor Core, int32& Budget, bool& Limited,
		TFunctionRef<void(FVector2D,FVector2D,FColor)> Add);
};
