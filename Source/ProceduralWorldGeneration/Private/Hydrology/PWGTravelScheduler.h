// Developed by Neko Creative Technologies
#pragma once
#include "Hydrology/PWGTravelCorridor.h"
#include "Hydrology/PWGWaterQueryIndex.h"
#include "UObject/StrongObjectPtr.h"

struct FPWGTravelScheduler
{
	bool Submit(APWGTerrainManager& Manager,UPWGTravelCorridor& Query,FString& Error);
	void Sync(APWGTerrainManager& Manager);
	void Invalidate();
	friend class APWGTerrainManager;
	void InvalidateAreas(TConstArrayView<FBox2D> Bounds);
	FPWGTravelStats Stats;
private:
	struct FJob
	{
		TStrongObjectPtr<UPWGHydrologyGrid> Grid;
		TSharedPtr<FPWGWaterQueryIndex> Index;
		int32 NextRiver=0, NextRow=0, Deliveries=0;
		bool Ready=false;
	};
	struct FCached
	{
		FIntPoint Owner;
		TSharedPtr<FPWGWaterQueryIndex> Index;
		int64 Bytes;
	};
	TArray<TWeakObjectPtr<UPWGTravelCorridor>> Handles,Pending;
	TArray<FCached> Cache;
	TMap<FIntPoint,FJob> Jobs;
	TArray<uint8> Inputs;
	TArray<FGuid> Excluded;
	int32 Cursor=0;
	bool Ticking=false;
	bool Pump(APWGTerrainManager& Manager);
	void Prune(const UPWGTravelBudgetProfile& Budget);
	void Trim(int64 Limit);
	void Step(APWGTerrainManager& Manager,UPWGTravelCorridor& Query,const UPWGTravelBudgetProfile& Budget);
};
