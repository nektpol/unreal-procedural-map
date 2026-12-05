// Developed by Neko Creative Technologies
#include "Profiling/PWGTimelineHistory.h"
#include "Debug/PWGTerrainDebugSnapshot.h"
#include "Profiling/Memory/PWGTerrainMemoryTypes.h"

namespace
{
	template<typename T>
	void AppendBounded(TArray<T>& Array, const T& Sample, uint64& Dropped)
	{
		if (Array.Num() >= FPWGTimelineHistory::Capacity)
		{
			constexpr int32 RemoveCount = 1000;
			Array.RemoveAt(0, RemoveCount, EAllowShrinking::No);
			Dropped += RemoveCount;
		}
		Array.Add(Sample);
	}
}

void FPWGTimelineHistory::Reset()
{
	Terrain.Reset();
	Memory.Reset();
	DroppedTerrain = DroppedMemory = 0;
}

void FPWGTimelineHistory::CaptureTerrain(const FTerrainDebugSnapshot& Snapshot, double Timestamp, double Origin)
{
	const double Time = Timestamp - Origin;
	if (!FMath::IsFinite(Time) || Time < 0.0 || (!Terrain.IsEmpty() && Time <= Terrain.Last().TimeSeconds)) return;
	FPWGTerrainTimelineSample Sample;
	Sample.TimeSeconds = Time;
	Sample.Assigned = Snapshot.AssignedChunkCount;
	Sample.Pooled = Snapshot.PooledChunkCount;
	Sample.Visible = Snapshot.VisibleChunkCount;
	Sample.NoiseReady = Snapshot.NoiseReadyChunkCount;
	Sample.VisualReady = Snapshot.VisualReadyChunkCount;
	Sample.CollisionReady = Snapshot.CollisionReadyChunkCount;
	const auto& S = Snapshot.SchedulerData;
	Sample.Pending[0] = S.PendingNoiseTasks;
	Sample.Pending[1] = S.PendingMeshTasks;
	Sample.Pending[2] = S.PendingCollisionTasks;
	Sample.Outstanding[0] = S.ActiveNoiseTasks;
	Sample.Outstanding[1] = S.ActiveMeshTasks;
	Sample.Outstanding[2] = S.ActiveCollisionTasks;
	Sample.CompletedResults = S.CompletedResults;
	AppendBounded(Terrain, Sample, DroppedTerrain);
}

void FPWGTimelineHistory::CaptureMemory(const FTerrainMemorySnapshot& Snapshot, double Origin)
{
	const double Time = Snapshot.TimestampSeconds - Origin;
	if (!FMath::IsFinite(Time) || Time < 0.0 || (!Memory.IsEmpty() && Time <= Memory.Last().TimeSeconds)) return;
	FPWGMemoryTimelineSample Sample;
	Sample.TimeSeconds = Time;
	Sample.ResidentBytes = Snapshot.GetTotalResidentMeasuredBytes();
	Sample.AsyncBytes = Snapshot.GetTotalAsyncBytes();
	Sample.MeasuredBytes = Snapshot.GetTotalMeasuredBytes();
	Sample.TextureBytes = Snapshot.GetTotalEstimatedTextureBytes();
	AppendBounded(Memory, Sample, DroppedMemory);
}

FPWGTimelineStatistics FPWGTimelineStatistics::Build(TArray<double> Values)
{
	FPWGTimelineStatistics Result;
	Values.RemoveAll([](double V) { return !FMath::IsFinite(V); });
	if (Values.IsEmpty()) return Result;
	Values.Sort();
	Result.Count = Values.Num();
	Result.Min = Values[0];
	Result.Max = Values.Last();
	for (double V : Values) Result.Mean += V;
	Result.Mean /= Result.Count;
	auto Quantile = [&Values](double P)
	{
		const double Rank = P * (Values.Num() - 1);
		const int32 Low = FMath::FloorToInt(Rank);
		const int32 High = FMath::Min(Low + 1, Values.Num() - 1);
		return FMath::Lerp(Values[Low], Values[High], Rank - Low);
	};
	Result.Median = Quantile(0.5);
	Result.P95 = Quantile(0.95);
	Result.P99 = Quantile(0.99);
	return Result;
}

void PWGTimeline::BuildRequestOccupancy(const TArray<FTerrainRequestRecord>& Records, ETerrainGenerationTaskType Type, double Origin, bool bDispatched, TArray<FPWGTimelinePoint>& OutPoints)
{
	struct FEvent { double Time; int32 Delta; };
	TArray<FEvent> Events;
	OutPoints.Reset();
	for (const auto& R : Records)
	{
		if (R.Type != Type || R.Outcome == ETerrainRequestOutcome::Pending || (bDispatched && !R.bDispatched)) continue;
		const double Start = (bDispatched ? R.DispatchTimeSeconds : R.EnqueueTimeSeconds) - Origin;
		const double End = ((!bDispatched && R.bDispatched) ? R.DispatchTimeSeconds : R.TerminalTimeSeconds) - Origin;
		if (!FMath::IsFinite(Start) || !FMath::IsFinite(End) || End <= Start) continue;
		Events.Add({Start, 1});
		Events.Add({End, -1});
	}
	Events.Sort([](const FEvent& A, const FEvent& B) { return A.Time < B.Time; });
	int32 Count = 0;
	// A baseline before the first event, including negative BeginPlay timestamps.
	OutPoints.Add({Events.IsEmpty() ? 0.0 : FMath::Min(0.0, Events[0].Time), 0.0, false});
	for (int32 Index = 0; Index < Events.Num();)
	{
		const double Time = Events[Index].Time;
		int32 Delta = 0;
		do { Delta += Events[Index++].Delta; } while (Index < Events.Num() && Events[Index].Time == Time);
		Count += Delta;
		if (Delta != 0) OutPoints.Add({Time, static_cast<double>(Count), false});
	}
}

void PWGTimeline::ClipSeries(const FPWGTimelineSeries& Series, double Start, double End, TArray<FPWGTimelinePoint>& OutPoints)
{
	OutPoints.Reset();
	if (End <= Start) return;
	const FPWGTimelinePoint* Before = nullptr;
	for (const auto& P : Series.Points)
	{
		if (!FMath::IsFinite(P.TimeSeconds) || !FMath::IsFinite(P.Value)) continue;
		if (P.TimeSeconds < Start) { Before = &P; continue; }
		if (P.TimeSeconds > End) break;
		if (Series.bStep && OutPoints.IsEmpty() && Before && P.TimeSeconds > Start)
		{
			OutPoints.Add({Start, Before->Value, false});
		}
		OutPoints.Add(P);
	}
	if (Series.bStep)
	{
		if (OutPoints.IsEmpty() && Before) OutPoints.Add({Start, Before->Value, false});
		if (!OutPoints.IsEmpty() && OutPoints.Last().TimeSeconds < End)
		{
			const double LastValue = OutPoints.Last().Value;
			OutPoints.Add({End, LastValue, false});
		}
	}
}

void PWGTimeline::ReducePoints(const TArray<FPWGTimelinePoint>& Points, double Start, double End, int32 BucketCount, TArray<FPWGTimelinePoint>& OutPoints)
{
	OutPoints.Reset();
	if (Points.IsEmpty() || End <= Start || BucketCount <= 0) return;
	int32 First = INDEX_NONE, Min = INDEX_NONE, Max = INDEX_NONE, Last = INDEX_NONE, Bucket = INDEX_NONE;
	auto Flush = [&]()
	{
		if (First == INDEX_NONE) return;
		int32 Indices[] = {First, Min, Max, Last};
		// Four elements: avoid heap allocation and preserve sample order.
		for (int32 I = 1; I < 4; ++I)
			for (int32 J = I; J > 0 && Indices[J] < Indices[J - 1]; --J) Swap(Indices[J], Indices[J - 1]);
		for (int32 I = 0; I < 4; ++I)
			if (I == 0 || Indices[I] != Indices[I - 1]) OutPoints.Add(Points[Indices[I]]);
		First = INDEX_NONE;
	};
	for (int32 I = 0; I < Points.Num(); ++I)
	{
		const auto& P = Points[I];
		const int32 NewBucket = FMath::Clamp(FMath::FloorToInt((P.TimeSeconds - Start) / (End - Start) * BucketCount), 0, BucketCount - 1);
		if (First == INDEX_NONE || NewBucket != Bucket || P.bBreakBefore)
		{
			Flush();
			Bucket = NewBucket;
			First = Min = Max = Last = I;
		}
		else
		{
			Last = I;
			if (P.Value < Points[Min].Value) Min = I;
			if (P.Value > Points[Max].Value) Max = I;
		}
	}
	Flush();
}
