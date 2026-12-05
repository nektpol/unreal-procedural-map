// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "Profiling/Requests/PWGTerrainRequestTypes.h"

struct FTerrainDebugSnapshot;
struct FTerrainMemorySnapshot;

// Compact history independent of the dashboard tab and export writer.
struct FPWGTerrainTimelineSample
{
	double TimeSeconds = 0.0;
	int32 Assigned = 0, Pooled = 0, Visible = 0;
	int32 NoiseReady = 0, VisualReady = 0, CollisionReady = 0;
	int32 Pending[3] = {};
	int32 Outstanding[3] = {};
	int32 CompletedResults = 0;
};

struct FPWGMemoryTimelineSample
{
	double TimeSeconds = 0.0;
	uint64 ResidentBytes = 0, AsyncBytes = 0, MeasuredBytes = 0, TextureBytes = 0;
};

struct FPWGTimelinePoint
{
	double TimeSeconds = 0.0;
	double Value = 0.0;
	bool bBreakBefore = false;
};

struct FPWGTimelineSeries
{
	FString Name;
	FLinearColor Color = FLinearColor::White;
	TArray<FPWGTimelinePoint> Points;
	bool bStep = false;
	bool bPointsOnly = false;
};

struct FPWGTimelineHistory
{
	static constexpr int32 Capacity = 18000;
	TArray<FPWGTerrainTimelineSample> Terrain;
	TArray<FPWGMemoryTimelineSample> Memory;
	uint64 DroppedTerrain = 0;
	uint64 DroppedMemory = 0;
	void Reset();
	void CaptureTerrain(const FTerrainDebugSnapshot& Snapshot, double Timestamp, double Origin);
	void CaptureMemory(const FTerrainMemorySnapshot& Snapshot, double Origin);
};

struct FPWGTimelineStatistics
{
	int32 Count = 0;
	double Min = 0.0, Max = 0.0, Mean = 0.0, Median = 0.0, P95 = 0.0, P99 = 0.0;
	static FPWGTimelineStatistics Build(TArray<double> Values);
};

namespace PWGTimeline
{
	// Only retained terminal records are represented. Pending: enqueue -> dispatch
	// (or terminal if never dispatched). Dispatched: dispatch -> terminal.
	void BuildRequestOccupancy(const TArray<FTerrainRequestRecord>& Records, ETerrainGenerationTaskType Type, double Origin, bool bDispatched, TArray<FPWGTimelinePoint>& OutPoints);
	void ClipSeries(const FPWGTimelineSeries& Series, double Start, double End, TArray<FPWGTimelinePoint>& OutPoints);
	// Preserve first/min/max/last in timestamp order per horizontal bucket.
	void ReducePoints(const TArray<FPWGTimelinePoint>& Points, double Start, double End, int32 BucketCount, TArray<FPWGTimelinePoint>& OutPoints);
}
