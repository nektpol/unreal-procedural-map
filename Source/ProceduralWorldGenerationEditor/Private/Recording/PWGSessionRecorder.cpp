// Developed by Neko Creative Technologies
#include "Recording/PWGSessionRecorder.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include "HAL/RunnableThread.h"
#include "HAL/Event.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include <initializer_list>

namespace
{
	FString ExportNumber(uint64 Value) { return FString::Printf(TEXT("%llu"), static_cast<unsigned long long>(Value)); }
	FString ExportNumber(int32 Value) { return FString::FromInt(Value); }
	FString ExportNumber(double Value) { return FMath::IsFinite(Value) ? FString::Printf(TEXT("%.9f"), Value) : TEXT("0"); }
	FString ExportBool(bool bValue) { return bValue ? TEXT("true") : TEXT("false"); }
	FString ExportQuoteJson(const FString& Value)
	{
		FString Result = TEXT("\"");
		for (TCHAR Character : Value)
		{
			switch (Character)
			{
			case TEXT('"'): Result += TEXT("\\\""); break;
			case TEXT('\\'): Result += TEXT("\\\\"); break;
			case TEXT('\n'): Result += TEXT("\\n"); break;
			case TEXT('\r'): Result += TEXT("\\r"); break;
			case TEXT('\t'): Result += TEXT("\\t"); break;
			default:
				if (static_cast<uint32>(Character) < 32u) Result += FString::Printf(TEXT("\\u%04x"), static_cast<uint32>(Character));
				else Result.AppendChar(Character);
				break;
			}
		}
		Result += TEXT("\"");
		return Result;
	}
	// CSV columns contain only numeric values, booleans and controlled enum names.
	void AppendExportRow(FString& Destination, std::initializer_list<FString> Fields)
	{
		bool bFirst = true;
		for (const FString& Field : Fields)
		{
			if (!bFirst) Destination.AppendChar(TEXT(','));
			Destination += Field;
			bFirst = false;
		}
		Destination.AppendChar(TEXT('\n'));
	}
	const TCHAR* ExportTaskName(ETerrainGenerationTaskType Type)
	{
		switch (Type)
		{
		case ETerrainGenerationTaskType::Noise: return TEXT("Noise");
		case ETerrainGenerationTaskType::Mesh: return TEXT("Mesh");
		case ETerrainGenerationTaskType::Collision: return TEXT("Collision");
		default: return TEXT("Unknown");
		}
	}
	const TCHAR* ExportMemoryCategoryName(ETerrainAsyncMemoryCategory Category)
	{
		switch (Category)
		{
		case ETerrainAsyncMemoryCategory::VisualMeshWorkerInput: return TEXT("VisualMeshWorkerInput");
		case ETerrainAsyncMemoryCategory::CollisionWorkerInput: return TEXT("CollisionWorkerInput");
		case ETerrainAsyncMemoryCategory::NoiseResult: return TEXT("NoiseResult");
		case ETerrainAsyncMemoryCategory::VisualMeshResult: return TEXT("VisualMeshResult");
		case ETerrainAsyncMemoryCategory::CollisionResult: return TEXT("CollisionResult");
		case ETerrainAsyncMemoryCategory::TextureUploadBuffer: return TEXT("TextureUploadBuffer");
		default: return TEXT("Unknown");
		}
	}
	const TCHAR* ExportModeName(EPWGMonitorRecordingMode Mode)
	{
		switch (Mode)
		{
		case EPWGMonitorRecordingMode::AutomaticPIE: return TEXT("AutomaticPIE");
		case EPWGMonitorRecordingMode::ManualEditor: return TEXT("ManualEditor");
		case EPWGMonitorRecordingMode::ManualPIE: return TEXT("ManualPIE");
		default: return TEXT("None");
		}
	}
	const TCHAR* ExportReasonName(EPWGMonitorRecordingEndReason Reason)
	{
		switch (Reason)
		{
		case EPWGMonitorRecordingEndReason::ManualStop: return TEXT("ManualStop");
		case EPWGMonitorRecordingEndReason::PIEStarted: return TEXT("PIEStarted");
		case EPWGMonitorRecordingEndReason::PIEEnded: return TEXT("PIEEnded");
		case EPWGMonitorRecordingEndReason::ManagerDestroyed: return TEXT("ManagerDestroyed");
		case EPWGMonitorRecordingEndReason::WorldDestroyed: return TEXT("WorldDestroyed");
		case EPWGMonitorRecordingEndReason::ModuleShutdown: return TEXT("ModuleShutdown");
		default: return TEXT("None");
		}
	}
	// Small JSON object builder; values are already encoded by ExportNumber/ExportBool/ExportQuoteJson.
	struct FPWGExportJsonFields
	{
		FString Text = TEXT("{\n");
		bool bFirst = true;
		void Add(const TCHAR* Key, const FString& Value)
		{
			if (!bFirst) Text += TEXT(",\n");
			Text += TEXT("  "); Text += ExportQuoteJson(Key); Text += TEXT(": "); Text += Value;
			bFirst = false;
		}
		FString Finish() { return Text + TEXT("\n}\n"); }
	};
}

bool FPWGSessionRecorder::FCursor::Accept(uint64 Sequence)
{
	if (Sequence <= Last) return false;
	Missing += Sequence - Last - 1;
	Last = Sequence;
	++Collected;
	return true;
}

void FPWGSessionRecorder::FCursor::Finalize(uint64 Total)
{
	if (Total > Last)
	{
		Missing += Total - Last;
		Last = Total;
	}
}

uint64 FPWGSessionRecorder::FFileBatch::GetBytes() const
{
	uint64 Bytes = 0;
	for (const auto& Pair : Files)
	{
		Bytes += static_cast<uint64>(Pair.Key.GetAllocatedSize()) + static_cast<uint64>(Pair.Value.GetAllocatedSize());
	}
	return Bytes;
}

FPWGSessionRecorder::FPWGSessionRecorder(const FPWGMonitorRecordingInfo& Info, double HitchThresholdMs)
	: StartSeconds(Info.StartTimeSeconds), ThresholdMs(HitchThresholdMs)
{
	check(IsInGameThread());
	Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("ProceduralWorldGeneration/Profiling") /
		(FString(TEXT("Session_")) + Info.StartDateTime.ToString(TEXT("%Y%m%d_%H%M%S")) + TEXT("_") + Info.RecordingID.ToString()));
	WakeEvent = FPlatformProcess::GetSynchEventFromPool(false);
	FFileBatch Initial;
	Initial.bAppend = false;
	Initial.Files.Add(TEXT("SessionInfo.json"), BuildInfoJson(Info));
	Initial.Files.Add(TEXT("FrameMetrics.csv"), TEXT("sequence,frame,start_s,end_s,duration_ms,is_hitch\n"));
	Initial.Files.Add(TEXT("TerrainOperations.csv"), TEXT("sequence,operation,start_s,end_s,duration_ms,thread_id,has_chunk,chunk_x,chunk_y,lod,request_id\n"));
	Initial.Files.Add(TEXT("StreamingMetrics.csv"), TEXT("time_s,assigned,pooled,visible,noise_ready,visual_ready,collision_ready,sources,required_chunks,readiness_requests\n"));
	Initial.Files.Add(TEXT("SchedulerMetrics.csv"), TEXT("time_s,pending_noise,pending_mesh,pending_collision,outstanding_noise,outstanding_mesh,outstanding_collision,completed_results\n"));
	Initial.Files.Add(TEXT("GenerationRequests.csv"), TEXT("sequence,request_id,type,chunk_x,chunk_y,queued_lod,dispatched_lod,outcome,enqueue_s,dispatch_s,worker_start_s,worker_end_s,delivery_s,terminal_s,dispatched,worker_completed,delivered,generation_ms,latency_ms\n"));
	Initial.Files.Add(TEXT("MemoryMetrics.csv"), TEXT("time_s,measured_bytes,resident_bytes,async_bytes,peak_async_bytes,texture_estimate_bytes,assigned_bytes,pooled_bytes,noise_bytes,visual_mesh_bytes,collision_mesh_bytes,cached_mesh_bytes,manager_container_bytes,scheduler_container_bytes,profiler_bytes,texture_count,visual_vertices,visual_triangles,collision_vertices,collision_triangles\n"));
	Initial.Files.Add(TEXT("AsyncMemoryMetrics.csv"), TEXT("time_s,category,current_bytes,peak_bytes,total_registered_bytes,active_payloads,total_registered_payloads\n"));
	Initial.Files.Add(TEXT("Hitches.csv"), TEXT("correlation_sequence,frame_sequence,frame,start_s,end_s,duration_ms,threshold_ms,profiler_available,history_may_be_incomplete,recording_covers_frame,history_first_sequence,history_last_sequence,game_thread_samples,worker_samples,worker_overlap_ms,inclusive_ms,attributed_ms,unattributed_ms,correlation_cost_ms\n"));
	Initial.Files.Add(TEXT("HitchOperations.csv"), TEXT("correlation_sequence,frame_sequence,operation,sample_count,inclusive_ms,exclusive_ms\n"));
	Initial.Files.Add(TEXT("HitchLargestOverlaps.csv"), TEXT("correlation_sequence,frame_sequence,operation,sample_sequence,overlap_ms,has_chunk,chunk_x,chunk_y,lod,request_id\n"));
	Initial.Files.Add(TEXT("Events.log"), TEXT("# Relative monotonic seconds, event\n"));
	Enqueue(MoveTemp(Initial), true);
	WriterThread = FRunnableThread::Create(this, TEXT("PWGSessionWriter"), 0, TPri_BelowNormal);
	if (!WriterThread)
	{
		FScopeLock Lock(&QueueLock);
		++WriteFailures;
		LastError = TEXT("Could not start export writer thread");
		DroppedBatches += static_cast<uint64>(Queue.Num());
		Queue.Reset();
		QueuedBytes = 0;
		bWriterFinished = true;
	}
	Event(TEXT("RecordingStarted"));
}

FPWGSessionRecorder::~FPWGSessionRecorder()
{
	Wait();
	FPlatformProcess::ReturnSynchEventToPool(WakeEvent);
	WakeEvent = nullptr;
}

void FPWGSessionRecorder::Enqueue(FFileBatch Batch, bool bForce)
{
	check(IsInGameThread());
	if (Batch.Files.IsEmpty()) return;
	const uint64 Bytes = Batch.GetBytes();
	{
		FScopeLock Lock(&QueueLock);
		check(!bSealed);
		if (bWriterFinished)
		{
			++DroppedBatches;
			return;
		}
		if (!bForce && (Queue.Num() >= MaxQueuedBatches || Bytes > MaxQueuedBytes || QueuedBytes > MaxQueuedBytes - Bytes))
		{
			++DroppedBatches;
			return;
		}
		QueuedBytes += Bytes;
		Queue.Add(MoveTemp(Batch));
	}
	WakeEvent->Trigger();
}

void FPWGSessionRecorder::Event(const TCHAR* Name)
{
	FFileBatch Batch;
	Batch.Files.Add(TEXT("Events.log"), ExportNumber(FPlatformTime::Seconds() - StartSeconds) + TEXT(",") + Name + TEXT("\n"));
	Enqueue(MoveTemp(Batch));
}

void FPWGSessionRecorder::RecordWriteFailure(const FString& Error)
{
	FScopeLock Lock(&QueueLock);
	++WriteFailures;
	LastError = Error;
}

uint32 FPWGSessionRecorder::Run()
{
	IFileManager& FileManager = IFileManager::Get();
	const bool bDirectoryReady = FileManager.MakeDirectory(*Directory, true) || FileManager.DirectoryExists(*Directory);
	if (!bDirectoryReady) RecordWriteFailure(TEXT("Could not create recording directory"));
	for (;;)
	{
		FFileBatch Batch;
		bool bHaveBatch = false;
		{
			FScopeLock Lock(&QueueLock);
			if (!Queue.IsEmpty())
			{
				QueuedBytes -= Queue[0].GetBytes();
				Batch = MoveTemp(Queue[0]);
				Queue.RemoveAt(0, 1, EAllowShrinking::No);
				bHaveBatch = true;
			}
			else if (bSealed) break;
		}
		if (!bHaveBatch)
		{
			WakeEvent->Wait();
			continue;
		}
		if (!bDirectoryReady) continue;
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ExportWriteBatch);
		for (const auto& Pair : Batch.Files)
		{
			const FString Path = Directory / Pair.Key;
			if (!FFileHelper::SaveStringToFile(Pair.Value, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
				&FileManager, Batch.bAppend ? FILEWRITE_Append : 0))
			{
				RecordWriteFailure(TEXT("Could not write ") + Pair.Key);
			}
		}
	}
	// Written last. No marker means export was not finalized (or final marker failed).
	if (bDirectoryReady)
	{
		FPWGExportJsonFields Status;
		{
			FScopeLock Lock(&QueueLock);
			Status.Add(TEXT("status"), ExportQuoteJson(DroppedBatches || WriteFailures || bKnownCaptureGap ? TEXT("partial") : TEXT("complete")));
			Status.Add(TEXT("dropped_batches"), ExportNumber(DroppedBatches));
			Status.Add(TEXT("write_failures"), ExportNumber(WriteFailures));
			Status.Add(TEXT("known_capture_gap"), ExportBool(bKnownCaptureGap));
			Status.Add(TEXT("last_error"), ExportQuoteJson(LastError));
		}
		const FString Path = Directory / TEXT("ExportStatus.json");
		if (!FFileHelper::SaveStringToFile(Status.Finish(), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
			RecordWriteFailure(TEXT("Could not write ExportStatus.json"));
	}
	FScopeLock Lock(&QueueLock);
	bWriterFinished = true;
	return 0;
}

void FPWGSessionRecorder::Wait()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ExportWaitForWriter);
	if (!WriterThread) return;
	{
		FScopeLock Lock(&QueueLock);
		if (!bSealed) { bSealed = true; bKnownCaptureGap = true; }
	}
	WakeEvent->Trigger();
	WriterThread->WaitForCompletion();
	delete WriterThread;
	WriterThread = nullptr;
}

bool FPWGSessionRecorder::IsFinished() const
{
	FScopeLock Lock(&QueueLock);
	return bWriterFinished;
}

FString FPWGSessionRecorder::GetStatusText() const
{
	FScopeLock Lock(&QueueLock);
	const bool bPartial = DroppedBatches || WriteFailures || bKnownCaptureGap;
	const TCHAR* State = bWriterFinished ? (bPartial ? TEXT("Partial export") : TEXT("Export complete")) : (bSealed ? TEXT("Finalizing export") : TEXT("Recording to disk"));
	return FString::Printf(TEXT("%s | Queued batches: %d | Dropped: %llu | Write failures: %llu%s%s"), State, Queue.Num(),
		static_cast<unsigned long long>(DroppedBatches), static_cast<unsigned long long>(WriteFailures), LastError.IsEmpty() ? TEXT("") : TEXT(" | "), *LastError);
}

FString FPWGSessionRecorder::BuildInfoJson(const FPWGMonitorRecordingInfo& Info) const
{
	FPWGExportJsonFields Json;
	Json.Add(TEXT("schema_version"), ExportNumber(1));
	Json.Add(TEXT("recording_id"), ExportQuoteJson(Info.RecordingID.ToString()));
	Json.Add(TEXT("mode"), ExportQuoteJson(ExportModeName(Info.Mode)));
	Json.Add(TEXT("world"), ExportQuoteJson(Info.WorldName));
	Json.Add(TEXT("manager"), ExportQuoteJson(Info.ManagerName));
	Json.Add(TEXT("manager_path"), ExportQuoteJson(Info.ManagerPath));
	Json.Add(TEXT("start_utc"), ExportQuoteJson(Info.StartDateTime.ToIso8601()));
	Json.Add(TEXT("end_utc"), Info.bCompleted ? ExportQuoteJson(Info.EndDateTime.ToIso8601()) : TEXT("null"));
	Json.Add(TEXT("end_reason"), ExportQuoteJson(ExportReasonName(Info.EndReason)));
	Json.Add(TEXT("monotonic_origin_seconds"), ExportNumber(StartSeconds));
	Json.Add(TEXT("duration_seconds"), ExportNumber(Info.GetDurationSeconds()));
	Json.Add(TEXT("hitch_threshold_ms"), ExportNumber(ThresholdMs));
	Json.Add(TEXT("recording_completed"), ExportBool(Info.bCompleted));
	Json.Add(TEXT("adopted_begin_play_terrain_recording"), ExportBool(Info.bAdoptedExistingTerrainRecording));
	Json.Add(TEXT("timestamp_convention"), ExportQuoteJson(TEXT("Seconds relative to monitor start; negative values may precede monitor start; absent request stage timestamps are empty.")));
	Json.Add(TEXT("finalization_marker"), ExportQuoteJson(TEXT("ExportStatus.json")));
	return Json.Finish();
}

void FPWGSessionRecorder::Capture(const FPWGFrameProfiler& FrameProfiler, const FPWGFrameProfilingSnapshot& Frame,
	const FTerrainProfilerPtr& Profiler, const FTerrainProfilingSnapshot& Timing,
	const FTerrainRequestTrackerPtr& RequestTracker, const FPWGHitchCorrelationHistory& HitchHistory,
	const FTerrainDebugSnapshot* Terrain, double TerrainSnapshotTime, const FTerrainMemorySnapshot* Memory,
	bool bTimingEpochValid, bool bFinal, const FTerrainRequestSnapshot* FinalRequests,
	const TArray<FTerrainRequestRecord>* FinalRequestRecords)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ExportCollectAndSerialize);
	check(IsInGameThread());
	const double CaptureStart = FPlatformTime::Seconds();
	const auto Relative = [this](double Time) { return ExportNumber(Time - StartSeconds); };
	const auto StageTime = [&Relative](bool bExists, double Time) { return bExists ? Relative(Time) : FString(); };
	FFileBatch Batch;

	TArray<FPWGFrameSample> FrameSamples;
	if (Frame.TotalFrames > Frames.Last)
	{
		const int32 CopyCount = static_cast<int32>(FMath::Min<uint64>(Frame.TotalFrames - Frames.Last, static_cast<uint64>(Frame.StoredFrames)));
		FrameProfiler.CopyRecentFrames(FrameSamples, CopyCount);
	}
	for (const FPWGFrameSample& Sample : FrameSamples)
	{
		if (!Frames.Accept(Sample.Sequence)) continue;
		AppendExportRow(Batch.Files.FindOrAdd(TEXT("FrameMetrics.csv")), {ExportNumber(Sample.Sequence), ExportNumber(Sample.FrameNumber),
			Relative(Sample.StartTimeSeconds), Relative(Sample.EndTimeSeconds), ExportNumber(Sample.DurationMs), ExportBool(Sample.bIsHitch)});
	}
	if (bFinal) Frames.Finalize(Frame.TotalFrames);

	if (!bTimingEpochValid || !Profiler.IsValid()) bTimingEpochLost = true;
	if (!bTimingEpochLost)
	{
		TArray<FTerrainProfilingSample> Samples;
		if (Timing.TotalSamples > Operations.Last) Profiler->CopyRecentSamples(Samples);
		for (const FTerrainProfilingSample& Sample : Samples)
		{
			if (!Operations.Accept(Sample.Sequence)) continue;
			AppendExportRow(Batch.Files.FindOrAdd(TEXT("TerrainOperations.csv")), {ExportNumber(Sample.Sequence), GetTerrainProfilingOperationName(Sample.Operation),
				Relative(Sample.StartTimeSeconds), Relative(Sample.StartTimeSeconds + Sample.DurationMs / 1000.0), ExportNumber(Sample.DurationMs),
				ExportNumber(static_cast<uint64>(Sample.ThreadID)), ExportBool(Sample.bHasChunkCoordinate), ExportNumber(Sample.ChunkCoordinate.X),
				ExportNumber(Sample.ChunkCoordinate.Y), ExportNumber(Sample.LOD), ExportNumber(Sample.RequestID)});
		}
		if (bFinal) Operations.Finalize(Timing.TotalSamples);
	}

	FTerrainRequestSnapshot RequestData;
	TArray<FTerrainRequestRecord> RequestRecords;
	if (FinalRequests && FinalRequestRecords)
	{
		RequestData = *FinalRequests;
		RequestRecords = *FinalRequestRecords;
	}
	else if (RequestTracker.IsValid())
	{
		RequestTracker->BuildSnapshot(RequestData);
		if (RequestData.TotalTerminalRecords > Requests.Last) RequestTracker->BuildSnapshot(RequestData, &RequestRecords);
	}
	for (const FTerrainRequestRecord& Request : RequestRecords)
	{
		if (!Requests.Accept(Request.Sequence)) continue;
		AppendExportRow(Batch.Files.FindOrAdd(TEXT("GenerationRequests.csv")), {ExportNumber(Request.Sequence), ExportNumber(Request.RequestID), ExportTaskName(Request.Type),
			ExportNumber(Request.ChunkCoordinate.X), ExportNumber(Request.ChunkCoordinate.Y), ExportNumber(Request.QueuedLOD), ExportNumber(Request.DispatchedLOD),
			GetTerrainRequestOutcomeName(Request.Outcome), Relative(Request.EnqueueTimeSeconds), StageTime(Request.bDispatched, Request.DispatchTimeSeconds),
			StageTime(Request.bWorkerCompleted, Request.WorkerStartTimeSeconds), StageTime(Request.bWorkerCompleted, Request.WorkerEndTimeSeconds),
			StageTime(Request.bDelivered, Request.DeliveryTimeSeconds), Relative(Request.TerminalTimeSeconds), ExportBool(Request.bDispatched),
			ExportBool(Request.bWorkerCompleted), ExportBool(Request.bDelivered), ExportNumber(Request.GetGenerationDurationMs()), ExportNumber(Request.GetLatencyMs())});
	}
	if (bFinal) Requests.Finalize(RequestData.TotalTerminalRecords);

	TArray<FPWGHitchCorrelationRecord> Records;
	if (HitchHistory.TotalRecords > Hitches.Last) HitchHistory.CopyRecentRecords(Records);
	uint64 CorrelationSequence = HitchHistory.TotalRecords - static_cast<uint64>(Records.Num());
	for (const FPWGHitchCorrelationRecord& Record : Records)
	{
		++CorrelationSequence;
		if (!Hitches.Accept(CorrelationSequence)) continue;
		const FPWGFrameSample& HitchFrame = Record.Hitch.Frame;
		const FString SequenceText = ExportNumber(CorrelationSequence);
		const FString FrameSequenceText = ExportNumber(HitchFrame.Sequence);
		AppendExportRow(Batch.Files.FindOrAdd(TEXT("Hitches.csv")), {SequenceText, FrameSequenceText, ExportNumber(HitchFrame.FrameNumber),
			Relative(HitchFrame.StartTimeSeconds), Relative(HitchFrame.EndTimeSeconds), ExportNumber(HitchFrame.DurationMs), ExportNumber(Record.Hitch.ThresholdMs),
			ExportBool(Record.bProfilerAvailable), ExportBool(Record.bHistoryMayBeIncomplete), ExportBool(Record.bRecordingCoversFrame),
			ExportNumber(Record.HistoryFirstSequence), ExportNumber(Record.HistoryLastSequence), ExportNumber(Record.GameThreadSampleCount), ExportNumber(Record.ObservedWorkerSampleCount),
			ExportNumber(Record.ObservedWorkerOverlapMs), ExportNumber(Record.InclusiveGameThreadMs), ExportNumber(Record.AttributedGameThreadMs), ExportNumber(Record.UnattributedMs), ExportNumber(Record.CorrelationCostMs)});
		for (const FPWGHitchOperationStatistics& Entry : Record.Operations)
		{
			AppendExportRow(Batch.Files.FindOrAdd(TEXT("HitchOperations.csv")), {SequenceText, FrameSequenceText, GetTerrainProfilingOperationName(Entry.Operation),
				ExportNumber(Entry.SampleCount), ExportNumber(Entry.InclusiveMs), ExportNumber(Entry.ExclusiveMs)});
		}
		for (const FPWGHitchOperationOverlap& Overlap : Record.LargestOverlaps)
		{
			const FTerrainProfilingSample& Sample = Overlap.Sample;
			AppendExportRow(Batch.Files.FindOrAdd(TEXT("HitchLargestOverlaps.csv")), {SequenceText, FrameSequenceText, GetTerrainProfilingOperationName(Sample.Operation),
				ExportNumber(Sample.Sequence), ExportNumber(Overlap.OverlapMs), ExportBool(Sample.bHasChunkCoordinate), ExportNumber(Sample.ChunkCoordinate.X),
				ExportNumber(Sample.ChunkCoordinate.Y), ExportNumber(Sample.LOD), ExportNumber(Sample.RequestID)});
		}
	}
	if (bFinal) Hitches.Finalize(Frame.TotalHitches);

	if (Terrain && TerrainSnapshotTime > LastTerrainTime)
	{
		LastTerrainTime = TerrainSnapshotTime;
		const FString Time = Relative(TerrainSnapshotTime);
		AppendExportRow(Batch.Files.FindOrAdd(TEXT("StreamingMetrics.csv")), {Time, ExportNumber(Terrain->AssignedChunkCount), ExportNumber(Terrain->PooledChunkCount),
			ExportNumber(Terrain->VisibleChunkCount), ExportNumber(Terrain->NoiseReadyChunkCount), ExportNumber(Terrain->VisualReadyChunkCount), ExportNumber(Terrain->CollisionReadyChunkCount),
			ExportNumber(Terrain->StreamingSourceCount), ExportNumber(Terrain->StreamingRequirementCount), ExportNumber(Terrain->ReadinessRequestCount)});
		const FTerrainDebugSchedulerData& Scheduler = Terrain->SchedulerData;
		AppendExportRow(Batch.Files.FindOrAdd(TEXT("SchedulerMetrics.csv")), {Time, ExportNumber(Scheduler.PendingNoiseTasks), ExportNumber(Scheduler.PendingMeshTasks),
			ExportNumber(Scheduler.PendingCollisionTasks), ExportNumber(Scheduler.ActiveNoiseTasks), ExportNumber(Scheduler.ActiveMeshTasks), ExportNumber(Scheduler.ActiveCollisionTasks),
			ExportNumber(Scheduler.CompletedResults)});
	}
	if (Memory && Memory->TimestampSeconds > LastMemoryTime)
	{
		LastMemoryTime = Memory->TimestampSeconds;
		const FString Time = Relative(LastMemoryTime);
		const FTerrainChunkMemoryData& Assigned = Memory->AssignedChunks;
		const FTerrainChunkMemoryData& Pooled = Memory->PooledChunks;
		AppendExportRow(Batch.Files.FindOrAdd(TEXT("MemoryMetrics.csv")), {Time, ExportNumber(Memory->GetTotalMeasuredBytes()), ExportNumber(Memory->GetTotalResidentMeasuredBytes()),
			ExportNumber(Memory->GetTotalAsyncBytes()), ExportNumber(Memory->GetPeakAsyncBytes()), ExportNumber(Memory->GetTotalEstimatedTextureBytes()),
			ExportNumber(Memory->GetAssignedChunkBytes()), ExportNumber(Memory->GetPooledChunkBytes()), ExportNumber(Memory->GetTotalNoiseBytes()),
			ExportNumber(Memory->GetTotalVisualMeshBytes()), ExportNumber(Memory->GetTotalCollisionMeshBytes()), ExportNumber(Assigned.CachedMeshDataBytes + Pooled.CachedMeshDataBytes),
			ExportNumber(Memory->ManagerContainerBytes), ExportNumber(Memory->SchedulerContainerBytes), ExportNumber(Memory->ProfilerAllocatedBytes), ExportNumber(Assigned.TextureCount + Pooled.TextureCount),
			ExportNumber(Assigned.VisualMesh.VertexCount + Pooled.VisualMesh.VertexCount), ExportNumber(Assigned.VisualMesh.GetTriangleCount() + Pooled.VisualMesh.GetTriangleCount()),
			ExportNumber(Assigned.CollisionMesh.VertexCount + Pooled.CollisionMesh.VertexCount), ExportNumber(Assigned.CollisionMesh.GetTriangleCount() + Pooled.CollisionMesh.GetTriangleCount())});
		auto AddMemoryCategory = [&Batch, &Time](const TCHAR* Name, const FTerrainAsyncMemoryStatistics& Stats)
		{
			AppendExportRow(Batch.Files.FindOrAdd(TEXT("AsyncMemoryMetrics.csv")), {Time, Name, ExportNumber(Stats.CurrentBytes), ExportNumber(Stats.PeakBytes),
				ExportNumber(Stats.TotalRegisteredBytes), ExportNumber(Stats.ActivePayloads), ExportNumber(Stats.TotalRegisteredPayloads)});
		};
		AddMemoryCategory(TEXT("Total"), Memory->AsyncMemory.Total);
		for (int32 Index = 0; Index < static_cast<int32>(ETerrainAsyncMemoryCategory::Count); ++Index)
		{
			const auto Category = static_cast<ETerrainAsyncMemoryCategory>(Index);
			AddMemoryCategory(ExportMemoryCategoryName(Category), Memory->AsyncMemory.GetStatistics(Category));
		}
	}
	Enqueue(MoveTemp(Batch));
	const double CostMs = (FPlatformTime::Seconds() - CaptureStart) * 1000.0;
	++CaptureCount;
	TotalCaptureCostMs += CostMs;
	MaxCaptureCostMs = FMath::Max(MaxCaptureCostMs, CostMs);
}

FString FPWGSessionRecorder::BuildSummaryJson(const FPWGMonitorCompletedRecording& Recording) const
{
	FPWGExportJsonFields Json;
	const auto& Frame = Recording.FrameSnapshot;
	const auto& Timing = Recording.ProfilingSnapshot;
	const auto& Memory = Recording.MemorySnapshot;
	const auto& Request = Recording.RequestSnapshot;
	const auto& Correlation = Recording.HitchCorrelation;
	Json.Add(TEXT("recording_id"), ExportQuoteJson(Recording.RecordingInfo.RecordingID.ToString()));
	Json.Add(TEXT("duration_seconds"), ExportNumber(Recording.RecordingInfo.GetDurationSeconds()));
	Json.Add(TEXT("frame_count"), ExportNumber(Frame.TotalFrames));
	Json.Add(TEXT("average_fps"), ExportNumber(Frame.AverageFPS));
	Json.Add(TEXT("average_frame_ms"), ExportNumber(Frame.AverageFrameTimeMs));
	Json.Add(TEXT("min_frame_ms"), ExportNumber(Frame.MinFrameTimeMs));
	Json.Add(TEXT("max_frame_ms"), ExportNumber(Frame.MaxFrameTimeMs));
	Json.Add(TEXT("hitch_count"), ExportNumber(Frame.TotalHitches));
	Json.Add(TEXT("total_hitch_frame_ms"), ExportNumber(Frame.TotalHitchTimeMs));
	Json.Add(TEXT("max_hitch_ms"), ExportNumber(Frame.MaxHitchTimeMs));
	Json.Add(TEXT("hitch_threshold_ms"), ExportNumber(Frame.HitchThresholdMs));
	Json.Add(TEXT("has_terrain_snapshot"), ExportBool(Recording.bHasTerrainSnapshot));
	Json.Add(TEXT("has_timing_snapshot"), ExportBool(Recording.bHasProfilingSnapshot && !bTimingEpochLost));
	Json.Add(TEXT("has_memory_snapshot"), ExportBool(Recording.bHasMemorySnapshot));
	Json.Add(TEXT("has_request_snapshot"), ExportBool(Recording.bHasRequestSnapshot));
	Json.Add(TEXT("timing_epoch_lost"), ExportBool(bTimingEpochLost));
	Json.Add(TEXT("terrain_timing_start_s"), Recording.bHasProfilingSnapshot && !bTimingEpochLost ? ExportNumber(Timing.StartTimeSeconds - StartSeconds) : TEXT("null"));
	Json.Add(TEXT("terrain_timing_duration_s"), Recording.bHasProfilingSnapshot && !bTimingEpochLost ? ExportNumber(Timing.DurationSeconds) : TEXT("null"));
	Json.Add(TEXT("terrain_timing_total_samples"), Recording.bHasProfilingSnapshot && !bTimingEpochLost ? ExportNumber(Timing.TotalSamples) : TEXT("null"));
	Json.Add(TEXT("timing_ring_overwritten"), Recording.bHasProfilingSnapshot && !bTimingEpochLost ? ExportNumber(Timing.OverwrittenSamples) : TEXT("null"));
	Json.Add(TEXT("terminal_requests"), ExportNumber(Request.TotalTerminalRecords));
	Json.Add(TEXT("request_ring_overwritten"), ExportNumber(Request.OverwrittenRecords));
	Json.Add(TEXT("correlated_hitches"), ExportNumber(Correlation.TotalRecords));
	Json.Add(TEXT("incomplete_hitch_correlations"), ExportNumber(Correlation.IncompleteRecords));
	Json.Add(TEXT("unavailable_hitch_correlations"), ExportNumber(Correlation.UnavailableRecords));
	Json.Add(TEXT("correlation_cost_total_ms"), ExportNumber(Correlation.TotalCorrelationCostMs));
	Json.Add(TEXT("correlation_cost_max_ms"), ExportNumber(Correlation.MaxCorrelationCostMs));
	Json.Add(TEXT("worst_hitch_frame_sequence"), ExportNumber(Correlation.Worst.Hitch.Frame.Sequence));
	Json.Add(TEXT("worst_hitch_attributed_ms"), ExportNumber(Correlation.Worst.AttributedGameThreadMs));
	Json.Add(TEXT("worst_hitch_unattributed_ms"), ExportNumber(Correlation.Worst.UnattributedMs));
	Json.Add(TEXT("worst_hitch_profiler_available"), ExportBool(Correlation.Worst.bProfilerAvailable));
	Json.Add(TEXT("worst_hitch_history_complete"), ExportBool(Correlation.Worst.HasCompleteAvailableHistory()));
	Json.Add(TEXT("observed_peak_measured_bytes"), ExportNumber(Recording.PeakMeasuredMemoryBytes));
	Json.Add(TEXT("observed_peak_texture_estimate_bytes"), ExportNumber(Recording.PeakEstimatedTextureBytes));
	Json.Add(TEXT("final_measured_bytes"), Recording.bHasMemorySnapshot ? ExportNumber(Memory.GetTotalMeasuredBytes()) : TEXT("null"));
	Json.Add(TEXT("scheduler_lifetime_peak_async_bytes"), Recording.bHasMemorySnapshot ? ExportNumber(Memory.GetPeakAsyncBytes()) : TEXT("null"));
	Json.Add(TEXT("last_terrain_snapshot_time_s"), LastTerrainTime >= 0.0 ? ExportNumber(LastTerrainTime - StartSeconds) : TEXT("null"));
	Json.Add(TEXT("final_memory_snapshot_time_s"), Recording.bHasMemorySnapshot ? ExportNumber(Memory.TimestampSeconds - StartSeconds) : TEXT("null"));
	Json.Add(TEXT("frame_rows_collected"), ExportNumber(Frames.Collected));
	Json.Add(TEXT("operation_rows_collected"), ExportNumber(Operations.Collected));
	Json.Add(TEXT("request_rows_collected"), ExportNumber(Requests.Collected));
	Json.Add(TEXT("hitch_rows_collected"), ExportNumber(Hitches.Collected));
	Json.Add(TEXT("missing_frame_sequences"), ExportNumber(Frames.Missing));
	Json.Add(TEXT("missing_operation_sequences"), ExportNumber(Operations.Missing));
	Json.Add(TEXT("missing_request_sequences"), ExportNumber(Requests.Missing));
	Json.Add(TEXT("missing_hitch_sequences"), ExportNumber(Hitches.Missing));
	Json.Add(TEXT("capture_count"), ExportNumber(CaptureCount));
	Json.Add(TEXT("capture_average_ms"), ExportNumber(CaptureCount ? TotalCaptureCostMs / static_cast<double>(CaptureCount) : 0.0));
	Json.Add(TEXT("capture_max_ms"), ExportNumber(MaxCaptureCostMs));
	return Json.Finish();
}

void FPWGSessionRecorder::Finish(const FPWGMonitorCompletedRecording& Recording)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_ExportFinalize);
	check(IsInGameThread());
	Event(TEXT("RecordingStopped"));
	FFileBatch Final;
	Final.bAppend = false;
	Final.Files.Add(TEXT("SessionInfo.json"), BuildInfoJson(Recording.RecordingInfo));
	Final.Files.Add(TEXT("Summary.json"), BuildSummaryJson(Recording));
	FString& OperationSummary = Final.Files.Add(TEXT("OperationSummary.csv"), TEXT("operation,count,total_ms,average_ms,min_ms,max_ms,last_ms\n"));
	if (Recording.bHasProfilingSnapshot && !bTimingEpochLost)
	{
		for (int32 Index = 0; Index < static_cast<int32>(ETerrainProfilingOperation::Count); ++Index)
		{
			const auto Operation = static_cast<ETerrainProfilingOperation>(Index);
			const FTerrainProfilingStatistics* Stats = Recording.ProfilingSnapshot.FindStatistics(Operation);
			if (!Stats || !Stats->HasSamples()) continue;
			AppendExportRow(OperationSummary, {GetTerrainProfilingOperationName(Operation), ExportNumber(Stats->SampleCount), ExportNumber(Stats->TotalDurationMs),
				ExportNumber(Stats->GetAverageDurationMs()), ExportNumber(Stats->MinDurationMs), ExportNumber(Stats->MaxDurationMs), ExportNumber(Stats->LastDurationMs)});
		}
	}
	FString& RequestSummary = Final.Files.Add(TEXT("RequestSummary.csv"), TEXT("type,enqueued,dispatched,worker_completed,delivered,outstanding,terminal,terminal_without_dispatch,discarded_after_generation,total_worker_ms,applied_generation_ms,discarded_generation_ms,avg_terminal_latency_ms,avg_applied_latency_ms,max_terminal_latency_ms\n"));
	// Use a local string because inserting a second TMap entry could invalidate the first reference.
	FString Outcomes = TEXT("type,outcome,count\n");
	if (Recording.bHasRequestSnapshot)
	{
		for (int32 Index = 0; Index < static_cast<int32>(ETerrainGenerationTaskType::Count); ++Index)
		{
			const auto Type = static_cast<ETerrainGenerationTaskType>(Index);
			const FTerrainRequestStatistics& Stats = Recording.RequestSnapshot.GetStatistics(Type);
			AppendExportRow(RequestSummary, {ExportTaskName(Type), ExportNumber(Stats.Enqueued), ExportNumber(Stats.Dispatched), ExportNumber(Stats.WorkerCompleted), ExportNumber(Stats.Delivered),
				ExportNumber(Stats.Outstanding), ExportNumber(Stats.Terminal), ExportNumber(Stats.TerminalWithoutDispatch), ExportNumber(Stats.DiscardedAfterGeneration), ExportNumber(Stats.TotalWorkerGenerationMs),
				ExportNumber(Stats.AppliedGenerationMs), ExportNumber(Stats.DiscardedGenerationMs), ExportNumber(Stats.GetAverageTerminalLatencyMs()), ExportNumber(Stats.GetAverageAppliedLatencyMs()), ExportNumber(Stats.MaxTerminalLatencyMs)});
			for (int32 OutcomeIndex = 1; OutcomeIndex < static_cast<int32>(ETerrainRequestOutcome::Count); ++OutcomeIndex)
			{
				const auto Outcome = static_cast<ETerrainRequestOutcome>(OutcomeIndex);
				AppendExportRow(Outcomes, {ExportTaskName(Type), GetTerrainRequestOutcomeName(Outcome), ExportNumber(Stats.GetOutcomeCount(Outcome))});
			}
		}
	}
	Final.Files.Add(TEXT("RequestOutcomes.csv"), MoveTemp(Outcomes));
	FString WorstOperations = TEXT("frame_sequence,operation,sample_count,inclusive_ms,exclusive_ms\n");
	if (Recording.HitchCorrelation.TotalRecords > 0)
	{
		const FPWGHitchCorrelationRecord& Worst = Recording.HitchCorrelation.Worst;
		for (const FPWGHitchOperationStatistics& Entry : Worst.Operations)
		{
			AppendExportRow(WorstOperations, {ExportNumber(Worst.Hitch.Frame.Sequence), GetTerrainProfilingOperationName(Entry.Operation),
				ExportNumber(Entry.SampleCount), ExportNumber(Entry.InclusiveMs), ExportNumber(Entry.ExclusiveMs)});
		}
	}
	Final.Files.Add(TEXT("WorstHitchOperations.csv"), MoveTemp(WorstOperations));
	Enqueue(MoveTemp(Final), true);
	{
		FScopeLock Lock(&QueueLock);
		bKnownCaptureGap = bTimingEpochLost || !Recording.bHasTerrainSnapshot || !Recording.bHasMemorySnapshot || !Recording.bHasRequestSnapshot || !Recording.bHasProfilingSnapshot || Frames.Missing || Operations.Missing || Requests.Missing || Hitches.Missing;
		bSealed = true;
	}
	WakeEvent->Trigger();
}
