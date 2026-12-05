// Developed by Neko Creative Technologies

#include "Generation/PWGTerrainGenerationScheduler.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "CoreGlobals.h"
#include "HAL/PlatformTime.h"
#include "Profiling/PWGTerrainProfilingScope.h"

namespace
{
	ETerrainProfilingOperation GetQueueWaitOperation(ETerrainGenerationTaskType Type)
	{
		switch (Type)
		{
		case ETerrainGenerationTaskType::Noise: return ETerrainProfilingOperation::NoiseQueueWait;
		case ETerrainGenerationTaskType::Mesh: return ETerrainProfilingOperation::MeshQueueWait;
		case ETerrainGenerationTaskType::Collision: return ETerrainProfilingOperation::CollisionQueueWait;
		default: return ETerrainProfilingOperation::Count;
		}
	}

	ETerrainProfilingOperation GetSubmissionWaitOperation(ETerrainGenerationTaskType Type)
	{
		switch (Type)
		{
		case ETerrainGenerationTaskType::Noise: return ETerrainProfilingOperation::NoiseSubmissionWait;
		case ETerrainGenerationTaskType::Mesh: return ETerrainProfilingOperation::MeshSubmissionWait;
		case ETerrainGenerationTaskType::Collision: return ETerrainProfilingOperation::CollisionSubmissionWait;
		default: return ETerrainProfilingOperation::Count;
		}
	}
	
	ETerrainProfilingOperation GetSubmissionOperation(ETerrainGenerationTaskType Type)
	{
		switch (Type)
		{
		case ETerrainGenerationTaskType::Noise:
			return ETerrainProfilingOperation::NoiseSubmission;

		case ETerrainGenerationTaskType::Mesh:
			return ETerrainProfilingOperation::MeshSubmission;

		case ETerrainGenerationTaskType::Collision:
			return ETerrainProfilingOperation::CollisionSubmission;

		default:
			return ETerrainProfilingOperation::Count;
		}
	}
}

void FPWGTerrainGenerationScheduler::SetProfiler(const FTerrainProfilerPtr& InProfiler)
{
	check(IsInGameThread());

	Profiler = InProfiler;
}

void FPWGTerrainGenerationScheduler::SetRequestTracker(const FTerrainRequestTrackerPtr& InTracker)
{
	check(IsInGameThread());
	RequestTracker = InTracker;
}

void FPWGTerrainGenerationScheduler::Enqueue(ETerrainGenerationTaskType Type, const FIntPoint& ChunkCoord, TFunction<bool()> IsRequestValid, FStartTask StartTask, int32 LOD)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_SchedulerEnqueue);
	check(IsInGameThread());

	const int32 Index = static_cast<int32>(Type);

	check(Index >= 0 && Index < TaskTypeCount);

	FQueuedTask Task;

	Task.ChunkCoord = ChunkCoord;

	Task.IsRequestValid = MoveTemp(IsRequestValid);

	Task.StartTask = MoveTemp(StartTask);

	Task.ProfilingContext.ChunkCoordinate = ChunkCoord;
	Task.ProfilingContext.LOD = LOD;
	Task.ProfilingContext.RequestID = ++NextProfilingRequestID;

	Task.ProfilingContext.MemoryTracker = MemoryTracker;

	if (Profiler.IsValid())
	{
		const uint64 Token = Profiler->GetRecordingToken();

		if (Token != 0)
		{
			Task.ProfilingContext.Profiler = Profiler;

			Task.ProfilingContext.RecordingToken = Token;

			Task.EnqueueTimeSeconds = FPlatformTime::Seconds();

			if (RequestTracker.IsValid())
			{
				Task.ProfilingContext.RequestTicket = RequestTracker->RegisterRequest(Type, Task.ProfilingContext.RequestID, ChunkCoord, LOD);
			}
		}
	}

	Queues[Index].Add(MoveTemp(Task));
}

void FPWGTerrainGenerationScheduler::EnqueueCompletedResult(ETerrainGenerationTaskType Type, const FIntPoint& ChunkCoord, TFunction<bool()> IsRequestValid, FApplyResult ApplyResult, FCompletion Completion, const FTerrainProfilingContext& ProfilingContext)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_SchedulerResultArrival);
	check(IsInGameThread());

	if (!IsRequestValid || !IsRequestValid())
	{
		ProfilingContext.FinishRequest(ETerrainRequestOutcome::InvalidatedAfterDispatch);

		if (Completion)
		{
			Completion();
		}

		return;
	}

	if (!bSubmissionBudgetEnabled)
	{
		ApplyProfiledResult(Type, ProfilingContext, ApplyResult);

		if (Completion)
		{
			Completion();
		}

		return;
	}

	FCompletedTask Task;

	Task.ChunkCoord = ChunkCoord;
	Task.Type = Type;
	Task.ProfilingContext = ProfilingContext;

	if (ProfilingContext.IsValid())
	{
		Task.EnqueueTimeSeconds = FPlatformTime::Seconds();
	}

	Task.IsRequestValid = MoveTemp(IsRequestValid);
	Task.ApplyResult = MoveTemp(ApplyResult);
	Task.Completion = MoveTemp(Completion);

	CompletedResults.Add(MoveTemp(Task));
}

void FPWGTerrainGenerationScheduler::SetConcurrencyLimits(int32 NoiseLimit, int32 MeshLimit, int32 CollisionLimit)
{
	check(IsInGameThread());

	MaxConcurrentTasks[static_cast<int32>(ETerrainGenerationTaskType::Noise)] = FMath::Max(1, NoiseLimit);
	MaxConcurrentTasks[static_cast<int32>(ETerrainGenerationTaskType::Mesh)] = FMath::Max(1, MeshLimit);
	MaxConcurrentTasks[static_cast<int32>(ETerrainGenerationTaskType::Collision)] = FMath::Max(1, CollisionLimit);
}

void FPWGTerrainGenerationScheduler::SetSubmissionBudget(int32 MaxSubmissions, double TimeBudgetMs, bool bEnabled)
{
	check(IsInGameThread());

	MaxSubmissionsPerFrame = FMath::Max(1, MaxSubmissions);
	SubmissionTimeBudgetMs = FMath::Max(0.0, TimeBudgetMs);

	bSubmissionBudgetEnabled = bEnabled;
}

int32 FPWGTerrainGenerationScheduler::FindHighestPriorityTask(ETerrainGenerationTaskType Type, const TArray<FQueuedTask>& Queue) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_SchedulerTaskSelection);
	PWG_PROFILE_SCOPE(Profiler, SchedulerTaskSelection);

	int32 BestIndex = INDEX_NONE;

	FTerrainGenerationPriority BestPriority;

	for (int32 Index = 0; Index < Queue.Num(); Index++)
	{
		const FQueuedTask& Task = Queue[Index];

		if (!Task.IsRequestValid || !Task.IsRequestValid())
		{
			continue;
		}

		const FTerrainGenerationPriority Priority = PriorityProvider
			? PriorityProvider(Task.ChunkCoord, Type)
			: FTerrainGenerationPriority();

		if (!FMath::IsFinite(Priority.DistanceSquared))
		{
			continue;
		}

		if (BestIndex == INDEX_NONE || Priority.IsHigherPriorityThan(BestPriority))
		{
			BestIndex = Index;
			BestPriority = Priority;
		}
	}

	return BestIndex;
}

void FPWGTerrainGenerationScheduler::Pump()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_SchedulerPump);
	PWG_PROFILE_SCOPE(Profiler, SchedulerPump);

	check(IsInGameThread());

	if (bIsPumping)
	{
		return;
	}

	TGuardValue<bool> PumpGuard(bIsPumping, true);

	ProcessQueue(ETerrainGenerationTaskType::Collision);
	ProcessQueue(ETerrainGenerationTaskType::Noise);
	ProcessQueue(ETerrainGenerationTaskType::Mesh);
}

void FPWGTerrainGenerationScheduler::ProcessCompletedResults()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_CompletedResultsProcessing);
	PWG_PROFILE_SCOPE(Profiler, CompletedResultsProcessing);

	check(IsInGameThread());

	if (bIsProcessingResults || CompletedResults.IsEmpty())
	{
		return;
	}

	if (LastSubmissionFrame == GFrameCounter)
	{
		return;
	}

	LastSubmissionFrame = GFrameCounter;

	TGuardValue<bool> ProcessingGuard(bIsProcessingResults, true);

	const double StartTime = FPlatformTime::Seconds();

	int32 ProcessedResults = 0;

	DiscardInvalidCompletedResults();

	while (!CompletedResults.IsEmpty() && ProcessedResults < MaxSubmissionsPerFrame)
	{
		if (ProcessedResults > 0 && SubmissionTimeBudgetMs > 0.0)
		{
			const double ElapsedMs = (FPlatformTime::Seconds() - StartTime) * 1000.0;

			if (ElapsedMs >= SubmissionTimeBudgetMs)
			{
				break;
			}
		}

		const int32 TaskIndex = FindHighestPriorityCompletedResult();

		if (TaskIndex == INDEX_NONE)
		{
			break;
		}

		FCompletedTask Task = MoveTemp(CompletedResults[TaskIndex]);

		CompletedResults.RemoveAt(TaskIndex, 1, EAllowShrinking::No);

		if (Task.IsRequestValid && Task.IsRequestValid() && Task.ApplyResult)
		{
			if (Task.ProfilingContext.IsValid())
			{
				Task.ProfilingContext.RecordDuration(
					GetSubmissionWaitOperation(Task.Type),
					Task.EnqueueTimeSeconds,
					FPlatformTime::Seconds());
			}

			ApplyProfiledResult(
				Task.Type,
				Task.ProfilingContext,
				Task.ApplyResult);

			++ProcessedResults;
		}
		else
		{
			Task.ProfilingContext.FinishRequest(
				Task.ApplyResult ? ETerrainRequestOutcome::InvalidatedAfterDispatch : ETerrainRequestOutcome::Abandoned);
		}

		if (Task.Completion)
		{
			Task.Completion();
		}
	}
}

void FPWGTerrainGenerationScheduler::ProcessQueue(ETerrainGenerationTaskType Type)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_SchedulerProcessQueue);
	const int32 Index = static_cast<int32>(Type);

	TArray<FQueuedTask>& Queue = Queues[Index];

	Queue.RemoveAll([](const FQueuedTask& Task)
	{
		const bool bInvalid = !Task.IsRequestValid || !Task.IsRequestValid();
		if (bInvalid)
		{
			Task.ProfilingContext.FinishRequest(ETerrainRequestOutcome::CancelledPending);
		}
		return bInvalid;
	});

	while (ActiveTasks[Index] < MaxConcurrentTasks[Index] && !Queue.IsEmpty())
	{
		const int32 TaskIndex = FindHighestPriorityTask(Type, Queue);

		if (TaskIndex == INDEX_NONE)
		{
			break;
		}

		FQueuedTask Task = MoveTemp(Queue[TaskIndex]);

		Queue.RemoveAt(TaskIndex, 1, EAllowShrinking::No);

		++ActiveTasks[Index];

		const TWeakPtr<FPWGTerrainGenerationScheduler, ESPMode::ThreadSafe> WeakThis = AsShared();

		if (Task.ProfilingContext.IsValid())
		{
			Task.ProfilingContext.RecordDuration(GetQueueWaitOperation(Type), Task.EnqueueTimeSeconds, FPlatformTime::Seconds());
		}

		if (!Task.StartTask)
		{
			Task.ProfilingContext.FinishRequest(ETerrainRequestOutcome::Abandoned);
			OnTaskCompleted(Type);
			continue;
		}

		Task.StartTask([WeakThis, Type]()
		{
			if (const auto Scheduler = WeakThis.Pin())
			{
				Scheduler->OnTaskCompleted(Type);
			}
		}, MoveTemp(Task.ProfilingContext));
	}
}

void FPWGTerrainGenerationScheduler::OnTaskCompleted(ETerrainGenerationTaskType Type)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_SchedulerCompletion);
	check(IsInGameThread());

	const int32 Index = static_cast<int32>(Type);

	check(ActiveTasks[Index] > 0);

	--ActiveTasks[Index];

	Pump();
	
	
}

void FPWGTerrainGenerationScheduler::ClearPendingTasks()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_SchedulerClearPending);
	check(IsInGameThread());

	TGuardValue<bool> PumpGuard(bIsPumping, true);

	for (int32 Index = 0; Index < TaskTypeCount; Index++)
	{
		for (const FQueuedTask& Task : Queues[Index])
		{
			Task.ProfilingContext.FinishRequest(ETerrainRequestOutcome::CancelledPending);
		}
		Queues[Index].Reset();
	}

	TArray<FCompletedTask> ResultsToDiscard = MoveTemp(CompletedResults);

	CompletedResults.Reset();

	for (FCompletedTask& Task : ResultsToDiscard)
	{
		Task.ProfilingContext.FinishRequest(ETerrainRequestOutcome::CancelledCompleted);
		if (Task.Completion)
		{
			Task.Completion();
		}
	}
}

int32 FPWGTerrainGenerationScheduler::GetPendingTaskCount(ETerrainGenerationTaskType Type) const
{
	return Queues[static_cast<int32>(Type)].Num();
}

int32 FPWGTerrainGenerationScheduler::GetActiveTaskCount(ETerrainGenerationTaskType Type) const
{
	return ActiveTasks[static_cast<int32>(Type)];
}

int32 FPWGTerrainGenerationScheduler::GetCompletedResultCount() const
{
	return CompletedResults.Num();
}

FTerrainProfilerPtr FPWGTerrainGenerationScheduler::GetProfiler() const
{
	check(IsInGameThread());

	return Profiler;
}

uint64 FPWGTerrainGenerationScheduler::GetContainerAllocatedBytes() const
{
	check(IsInGameThread());

	uint64 AllocatedBytes = static_cast<uint64>(
		CompletedResults.GetAllocatedSize());

	for (int32 Index = 0; Index < TaskTypeCount; ++Index)
	{
		AllocatedBytes += static_cast<uint64>(
			Queues[Index].GetAllocatedSize());
	}

	return AllocatedBytes;
}

void FPWGTerrainGenerationScheduler::SetPriorityProvider(FPriorityProvider InPriorityProvider)
{
	check(IsInGameThread());

	PriorityProvider = MoveTemp(InPriorityProvider);
}

int32 FPWGTerrainGenerationScheduler::FindHighestPriorityCompletedResult() const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_SchedulerTaskSelection);
	PWG_PROFILE_SCOPE(Profiler, SchedulerTaskSelection);

	int32 BestIndex = INDEX_NONE;

	FTerrainGenerationPriority BestPriority;

	for (int32 Index = 0; Index < CompletedResults.Num(); Index++)
	{
		const FCompletedTask& Task = CompletedResults[Index];

		if (!Task.IsRequestValid || !Task.IsRequestValid())
		{
			continue;
		}

		const FTerrainGenerationPriority Priority = PriorityProvider
			? PriorityProvider(Task.ChunkCoord, Task.Type)
			: FTerrainGenerationPriority();

		if (!FMath::IsFinite(Priority.DistanceSquared))
		{
			continue;
		}

		if (BestIndex == INDEX_NONE || Priority.IsHigherPriorityThan(BestPriority))
		{
			BestIndex = Index;
			BestPriority = Priority;
		}
	}

	return BestIndex;
}

void FPWGTerrainGenerationScheduler::DiscardInvalidCompletedResults()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_SchedulerDiscardCompleted);
	check(IsInGameThread());

	TArray<FCompletion> DiscardedCompletions;

	for (int32 Index = CompletedResults.Num() - 1; Index >= 0; Index--)
	{
		FCompletedTask& Task = CompletedResults[Index];

		if (Task.IsRequestValid && Task.IsRequestValid())
		{
			continue;
		}

		Task.ProfilingContext.FinishRequest(ETerrainRequestOutcome::InvalidatedAfterDispatch);

		if (Task.Completion)
		{
			DiscardedCompletions.Add(MoveTemp(Task.Completion));
		}

		CompletedResults.RemoveAt(Index, 1, EAllowShrinking::No);
	}

	for (FCompletion& Completion : DiscardedCompletions)
	{
		Completion();
	}
}

void FPWGTerrainGenerationScheduler::ApplyProfiledResult(ETerrainGenerationTaskType Type, const FTerrainProfilingContext& ProfilingContext, FApplyResult& ApplyResult)
{
	check(IsInGameThread());

	if (!ApplyResult)
	{
		ProfilingContext.FinishRequest(ETerrainRequestOutcome::Abandoned);
		return;
	}

	const bool bMeasure = ProfilingContext.IsValid();
	const double StartTime = bMeasure ? FPlatformTime::Seconds() : 0.0;

	const ETerrainRequestOutcome Outcome = [&]() -> ETerrainRequestOutcome
	{
		switch (Type)
		{
		case ETerrainGenerationTaskType::Noise:
			{
				TRACE_CPUPROFILER_EVENT_SCOPE(PWG_NoiseSubmission);
				return ApplyResult();
			}
		case ETerrainGenerationTaskType::Mesh:
			{
				TRACE_CPUPROFILER_EVENT_SCOPE(PWG_MeshSubmission);
				return ApplyResult();
			}
		case ETerrainGenerationTaskType::Collision:
			{
				TRACE_CPUPROFILER_EVENT_SCOPE(PWG_CollisionSubmission);
				return ApplyResult();
			}
		default:
			return ApplyResult();
		}
	}();

	if (bMeasure)
	{
		ProfilingContext.RecordDuration(GetSubmissionOperation(Type), StartTime, FPlatformTime::Seconds());
	}

	ProfilingContext.FinishRequest(Outcome);
}

FTerrainAsyncMemoryTrackerPtr FPWGTerrainGenerationScheduler::GetMemoryTracker() const
{
	check(IsInGameThread());

	return MemoryTracker;
}

void FPWGTerrainGenerationScheduler::BuildAsyncMemorySnapshot(FTerrainAsyncMemorySnapshot& OutSnapshot) const
{
	check(IsInGameThread());

	OutSnapshot = FTerrainAsyncMemorySnapshot();

	if (MemoryTracker.IsValid())
	{
		MemoryTracker->BuildSnapshot(OutSnapshot);
	}
}