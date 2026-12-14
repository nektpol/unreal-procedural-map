// Developed by Neko Creative Technologies

#include "Profiling/PWGHitchCorrelation.h"

namespace
{
	struct FWorkInterval
	{
		const FTerrainProfilingSample* Sample = nullptr;
		double StartMs = 0.0;
		double EndMs = 0.0;
	};

	struct FIntervalEvent
	{
		double TimeMs = 0.0;
		int32 IntervalIndex = INDEX_NONE;
		bool bStart = false;
	};

	// For nested scopes, the shortest original duration is the innermost scope.
	// Use a stable tie break for indistinguishable or non-nested intervals.
	bool IsMoreSpecific(const FWorkInterval& A, const FWorkInterval& B)
	{
		if (A.Sample->DurationMs != B.Sample->DurationMs)
		{
			return A.Sample->DurationMs < B.Sample->DurationMs;
		}
		if (A.Sample->StartTimeSeconds != B.Sample->StartTimeSeconds)
		{
			return A.Sample->StartTimeSeconds > B.Sample->StartTimeSeconds;
		}
		return A.Sample->Sequence < B.Sample->Sequence;
	}
}

bool FPWGHitchCorrelator::IsGameThreadWork(ETerrainProfilingOperation Operation)
{
	// Explicit allowlist: publication thread alone cannot distinguish work from waits.
	switch (Operation)
	{
	case ETerrainProfilingOperation::TerrainUpdate:
	case ETerrainProfilingOperation::StreamingRequirementsUpdate:
	case ETerrainProfilingOperation::StreamingSourceCleanup:
	case ETerrainProfilingOperation::ChunkAcquisition:
	case ETerrainProfilingOperation::ChunkRelease:
	case ETerrainProfilingOperation::ChunkRecycling:
	case ETerrainProfilingOperation::MissingChunksGeneration:
	case ETerrainProfilingOperation::ChunkVisibilityUpdate:
	case ETerrainProfilingOperation::ReadinessUpdate:
	case ETerrainProfilingOperation::SchedulerPump:
	case ETerrainProfilingOperation::SchedulerTaskSelection:
	case ETerrainProfilingOperation::CompletedResultsProcessing:
	case ETerrainProfilingOperation::NoiseSubmission:
	case ETerrainProfilingOperation::MeshSubmission:
	case ETerrainProfilingOperation::CollisionSubmission:
	case ETerrainProfilingOperation::TextureCreation:
	case ETerrainProfilingOperation::TextureNoiseMapCopy:
	case ETerrainProfilingOperation::TexturePalettePreparation:
	case ETerrainProfilingOperation::TexturePixelColorGeneration:
	case ETerrainProfilingOperation::TextureCreateTransient:
	case ETerrainProfilingOperation::TextureResourceUpdate:
	case ETerrainProfilingOperation::TextureContentCacheHit:
	case ETerrainProfilingOperation::TextureResourceAllocation:
	case ETerrainProfilingOperation::TextureResourceReuse:
	case ETerrainProfilingOperation::TextureRegionUpdate:
	case ETerrainProfilingOperation::TextureUploadBudgetFallback:
	case ETerrainProfilingOperation::TextureResourceFallback:
	case ETerrainProfilingOperation::TextureResourceRelease:
	case ETerrainProfilingOperation::TextureResourceIncompatible:
	case ETerrainProfilingOperation::TextureResourceNotReady:
	case ETerrainProfilingOperation::TextureBackingUnavailable:
	case ETerrainProfilingOperation::CollisionCooking:
	case ETerrainProfilingOperation::ChunkReset:
	case ETerrainProfilingOperation::SurfaceEvaluation:
	case ETerrainProfilingOperation::DebugSnapshotCreation:
	case ETerrainProfilingOperation::DebugUpdate:
	case ETerrainProfilingOperation::TerrainGeneration:
	case ETerrainProfilingOperation::TerrainClear:
	case ETerrainProfilingOperation::ChunkSpawn:
	case ETerrainProfilingOperation::ChunkDestruction:
	case ETerrainProfilingOperation::ChunkDiscovery:
	case ETerrainProfilingOperation::ChunkAssignment:
	case ETerrainProfilingOperation::ProceduralSurfaceEvaluation:
	case ETerrainProfilingOperation::LoadedSurfaceEvaluation:
	case ETerrainProfilingOperation::ChunkParameterAssignment:
	case ETerrainProfilingOperation::ChunkRequestInvalidation:
	case ETerrainProfilingOperation::ChunkNoiseDataRelease:
	case ETerrainProfilingOperation::ChunkVisualMeshClear:
	case ETerrainProfilingOperation::ChunkCollisionMeshClear:
	case ETerrainProfilingOperation::ChunkVisibilityTransition:
	case ETerrainProfilingOperation::ChunkLODTransition:
	case ETerrainProfilingOperation::ChunkCollisionStateUpdate:
	case ETerrainProfilingOperation::ChunkMaterialInitialization:
	case ETerrainProfilingOperation::ChunkTextureRelease:
	case ETerrainProfilingOperation::ChunkDebugTintClear:
	case ETerrainProfilingOperation::ChunkEndPlay:
	case ETerrainProfilingOperation::VisualMeshSectionCreation:
	case ETerrainProfilingOperation::TextureMaterialAssignment:
	case ETerrainProfilingOperation::PlaneMeshCreation:
	case ETerrainProfilingOperation::MemorySnapshotCreation:
		return true;
	default:
		return false;
	}
}

bool FPWGHitchCorrelator::IsWorkerGeneration(ETerrainProfilingOperation Operation)
{
	return Operation == ETerrainProfilingOperation::NoiseGeneration
		|| Operation == ETerrainProfilingOperation::MeshGeneration
		|| Operation == ETerrainProfilingOperation::CollisionGeneration;
}

FPWGHitchCorrelationRecord FPWGHitchCorrelator::Build(const FPWGHitchSample& Hitch, const TArray<FTerrainProfilingSample>& Samples, uint32 GameThreadID, bool bProfilerAvailable, bool bRecordingCoversFrame, bool bHistoryMayBeIncomplete)
{
	FPWGHitchCorrelationRecord Result;
	Result.Hitch = Hitch;
	Result.bProfilerAvailable = bProfilerAvailable;
	Result.bRecordingCoversFrame = bRecordingCoversFrame;
	Result.bHistoryMayBeIncomplete = bHistoryMayBeIncomplete;

	const double FrameStart = Hitch.Frame.StartTimeSeconds;
	const double FrameEnd = Hitch.Frame.EndTimeSeconds;
	const double FrameMs = (FrameEnd - FrameStart) * 1000.0;
	if (!FMath::IsFinite(FrameMs) || FrameMs <= 0.0)
	{
		Result.bProfilerAvailable = false;
		return Result;
	}
	Result.UnattributedMs = FrameMs;
	if (!bProfilerAvailable)
	{
		return Result;
	}

	if (!Samples.IsEmpty())
	{
		Result.HistoryFirstSequence = Samples[0].Sequence;
		Result.HistoryLastSequence = Samples.Last().Sequence;
	}

	constexpr int32 OperationCount = static_cast<int32>(ETerrainProfilingOperation::Count);
	TArray<FPWGHitchOperationStatistics> Stats;
	Stats.SetNum(OperationCount);
	TArray<FWorkInterval> Intervals;
	TArray<FIntervalEvent> Events;

	for (const FTerrainProfilingSample& Sample : Samples)
	{
		if (!FMath::IsFinite(Sample.StartTimeSeconds) || !FMath::IsFinite(Sample.DurationMs) || Sample.DurationMs <= 0.0)
		{
			continue;
		}
		const double StartMs = (Sample.StartTimeSeconds - FrameStart) * 1000.0;
		const double EndMs = StartMs + Sample.DurationMs;
		if (!FMath::IsFinite(StartMs) || !FMath::IsFinite(EndMs))
		{
			continue;
		}
		const double ClippedStart = FMath::Max(0.0, StartMs);
		const double ClippedEnd = FMath::Min(FrameMs, EndMs);
		const double Overlap = ClippedEnd - ClippedStart;
		if (Overlap <= 0.0)
		{
			continue;
		}
		if (Sample.ThreadID != GameThreadID)
		{
			if (IsWorkerGeneration(Sample.Operation))
			{
				++Result.ObservedWorkerSampleCount;
				Result.ObservedWorkerOverlapMs += Overlap;
			}
			continue;
		}
		if (!IsGameThreadWork(Sample.Operation))
		{
			continue;
		}

		const int32 OperationIndex = static_cast<int32>(Sample.Operation);
		FPWGHitchOperationStatistics& Entry = Stats[OperationIndex];
		Entry.Operation = Sample.Operation;
		++Entry.SampleCount;
		Entry.InclusiveMs += Overlap;
		++Result.GameThreadSampleCount;
		Result.InclusiveGameThreadMs += Overlap;

		const int32 Index = Intervals.Add({&Sample, ClippedStart, ClippedEnd});
		Events.Add({ClippedStart, Index, true});
		Events.Add({ClippedEnd, Index, false});
	}

	Events.Sort([](const FIntervalEvent& A, const FIntervalEvent& B)
	{
		return A.TimeMs < B.TimeMs;
	});

	// Sweep interval boundaries. Each elementary segment is counted only once.
	TArray<int32> Active;
	double PreviousMs = 0.0;
	for (const FIntervalEvent& Event : Events)
	{
		const double SpanMs = Event.TimeMs - PreviousMs;
		if (SpanMs > 0.0 && !Active.IsEmpty())
		{
			int32 Best = Active[0];
			for (const int32 Index : Active)
			{
				if (IsMoreSpecific(Intervals[Index], Intervals[Best]))
				{
					Best = Index;
				}
			}
			const int32 OperationIndex = static_cast<int32>(Intervals[Best].Sample->Operation);
			Stats[OperationIndex].ExclusiveMs += SpanMs;
			Result.AttributedGameThreadMs += SpanMs;
		}
		if (Event.bStart)
		{
			Active.Add(Event.IntervalIndex);
		}
		else
		{
			Active.RemoveSingleSwap(Event.IntervalIndex, EAllowShrinking::No);
		}
		PreviousMs = Event.TimeMs;
	}
	Result.UnattributedMs = FMath::Max(0.0, FrameMs - Result.AttributedGameThreadMs);
	for (const FPWGHitchOperationStatistics& Entry : Stats)
	{
		if (Entry.SampleCount > 0)
		{
			Result.Operations.Add(Entry);
		}
	}
	Result.Operations.Sort([](const FPWGHitchOperationStatistics& A, const FPWGHitchOperationStatistics& B)
	{
		if (A.ExclusiveMs != B.ExclusiveMs) return A.ExclusiveMs > B.ExclusiveMs;
		return static_cast<int32>(A.Operation) < static_cast<int32>(B.Operation);
	});

	// Preserve a bounded set of individual overlaps with chunk/request metadata.
	Intervals.Sort([](const FWorkInterval& A, const FWorkInterval& B)
	{
		const double OverlapA = A.EndMs - A.StartMs;
		const double OverlapB = B.EndMs - B.StartMs;
		if (OverlapA != OverlapB) return OverlapA > OverlapB;
		return A.Sample->Sequence < B.Sample->Sequence;
	});
	const int32 TopCount = FMath::Min(8, Intervals.Num());
	for (int32 Index = 0; Index < TopCount; ++Index)
	{
		const FWorkInterval& Interval = Intervals[Index];
		Result.LargestOverlaps.Add({*Interval.Sample, Interval.EndMs - Interval.StartMs});
	}
	return Result;
}

void FPWGHitchCorrelationHistory::Reset()
{
	*this = FPWGHitchCorrelationHistory();
}

void FPWGHitchCorrelationHistory::Add(FPWGHitchCorrelationRecord Record)
{
	++TotalRecords;
	if (!Record.bProfilerAvailable) ++UnavailableRecords;
	else if (!Record.HasCompleteAvailableHistory()) ++IncompleteRecords;
	TotalCorrelationCostMs += Record.CorrelationCostMs;
	MaxCorrelationCostMs = FMath::Max(MaxCorrelationCostMs, Record.CorrelationCostMs);
	if (TotalRecords == 1 || Record.Hitch.Frame.DurationMs > Worst.Hitch.Frame.DurationMs)
	{
		Worst = Record;
	}
	Latest = Record;
	if (Records.Num() < Capacity)
	{
		Records.Add(MoveTemp(Record));
	}
	else
	{
		Records[WriteIndex] = MoveTemp(Record);
	}
	WriteIndex = (WriteIndex + 1) % Capacity;
}

void FPWGHitchCorrelationHistory::CopyRecentRecords(TArray<FPWGHitchCorrelationRecord>& OutRecords) const
{
	OutRecords.Reset(Records.Num());
	const int32 Oldest = Records.Num() == Capacity ? WriteIndex : 0;
	for (int32 Index = 0; Index < Records.Num(); ++Index)
	{
		OutRecords.Add(Records[(Oldest + Index) % Records.Num()]);
	}
}
