// Developed by Neko Creative Technologies
#pragma once
#include "Terrain/Modifiers/PWGModifierLibrary.h"

class APWGTerrainManager;
struct FNoiseMap;
struct FPWGFoundationPreview;
struct FPWGCorridorPreview;
struct FChunkGenerationParameters;

/** Game-thread capture, worker-safe application. Coordinates are always relative to the full chunk grid. */
struct FPWGHeightEdits
{
	struct FEdit
	{
		FPWGModifierRecord Record;
		FBox2D Bounds;
	};
	static int32 GetWorldSeed(const APWGTerrainManager& Manager);
	static void PreviewCorridor(const APWGTerrainManager& Manager, const FPWGModifierRecord& Record, FPWGCorridorPreview& Out);
	static void PreviewFoundation(const APWGTerrainManager& Manager, const FBox2D& Core,
		FPWGModifierRecord& Record, FPWGFoundationPreview& Out);
	static TFunction<void(FNoiseMap&)> Capture(const APWGTerrainManager* Manager, const FChunkGenerationParameters& Params,
		FVector Center, FIntPoint Start, int32 Size, FGuid IgnoreId = FGuid());
	static void Apply(FNoiseMap& Map, const TArray<FEdit>& Edits, const FRichCurve& Curve,
		float Multiplier, double Cell, int32 FullSize, FVector Center, FIntPoint Start);
};
