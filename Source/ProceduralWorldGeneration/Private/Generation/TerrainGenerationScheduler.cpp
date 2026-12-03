// Developed by Neko Creative Technologies

#include "Generation/TerrainGenerationScheduler.h"
#include "CoreGlobals.h"
#include "HAL/PlatformTime.h"

void FTerrainGenerationScheduler::Enqueue(ETerrainGenerationTaskType Type, const FIntPoint& ChunkCoord, TFunction<bool()> IsRequestValid, FStartTask StartTask)
{
	check(IsInGameThread());

	const int32 Index = static_cast<int32>(Type);

	check(Index >= 0 && Index < TaskTypeCount);

	FQueuedTask Task;

	Task.ChunkCoord = ChunkCoord;
	Task.IsRequestValid = MoveTemp(IsRequestValid);
	Task.StartTask = MoveTemp(StartTask);

	Queues[Index].Add(MoveTemp(Task));
}

void FTerrainGenerationScheduler::EnqueueCompletedResult(ETerrainGenerationTaskType Type, const FIntPoint& ChunkCoord, TFunction<bool()> IsRequestValid, FApplyResult ApplyResult, FCompletion Completion)
{
	check(IsInGameThread());

	if (!IsRequestValid || !IsRequestValid())
	{
		if (Completion)
		{
			Completion();
		}

		return;
	}

	if (!bSubmissionBudgetEnabled)
	{
		if (ApplyResult)
		{
			ApplyResult();
		}

		if (Completion)
		{
			Completion();
		}

		return;
	}

	FCompletedTask Task;

	Task.ChunkCoord = ChunkCoord;
	Task.Type = Type;
	Task.IsRequestValid = MoveTemp(IsRequestValid);
	Task.ApplyResult = MoveTemp(ApplyResult);
	Task.Completion = MoveTemp(Completion);

	CompletedResults.Add(MoveTemp(Task));
}

void FTerrainGenerationScheduler::SetConcurrencyLimits(int32 NoiseLimit, int32 MeshLimit, int32 CollisionLimit)
{
	check(IsInGameThread());

	MaxConcurrentTasks[static_cast<int32>(ETerrainGenerationTaskType::Noise)] = FMath::Max(1, NoiseLimit);
	MaxConcurrentTasks[static_cast<int32>(ETerrainGenerationTaskType::Mesh)] = FMath::Max(1, MeshLimit);
	MaxConcurrentTasks[static_cast<int32>(ETerrainGenerationTaskType::Collision)] = FMath::Max(1, CollisionLimit);
}

void FTerrainGenerationScheduler::SetSubmissionBudget(int32 MaxSubmissions, double TimeBudgetMs, bool bEnabled)
{
	check(IsInGameThread());

	MaxSubmissionsPerFrame = FMath::Max(1, MaxSubmissions);
	SubmissionTimeBudgetMs = FMath::Max(0.0, TimeBudgetMs);

	bSubmissionBudgetEnabled = bEnabled;
}

int32 FTerrainGenerationScheduler::FindHighestPriorityTask(ETerrainGenerationTaskType Type, const TArray<FQueuedTask>& Queue) const
{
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

void FTerrainGenerationScheduler::Pump()
{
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

void FTerrainGenerationScheduler::ProcessCompletedResults()
{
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
			Task.ApplyResult();

			++ProcessedResults;
		}

		if (Task.Completion)
		{
			Task.Completion();
		}
	}
}

void FTerrainGenerationScheduler::ProcessQueue(ETerrainGenerationTaskType Type)
{
	const int32 Index = static_cast<int32>(Type);

	TArray<FQueuedTask>& Queue = Queues[Index];

	Queue.RemoveAll([](const FQueuedTask& Task)
	{
		return !Task.IsRequestValid || !Task.IsRequestValid();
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

		const TWeakPtr<FTerrainGenerationScheduler, ESPMode::ThreadSafe> WeakThis = AsShared();

		Task.StartTask([WeakThis, Type]()
		{
			if (const auto Scheduler = WeakThis.Pin())
			{
				Scheduler->OnTaskCompleted(Type);
			}
		});
	}
}

void FTerrainGenerationScheduler::OnTaskCompleted(ETerrainGenerationTaskType Type)
{
	check(IsInGameThread());

	const int32 Index = static_cast<int32>(Type);

	check(ActiveTasks[Index] > 0);

	--ActiveTasks[Index];

	Pump();
	
	
}

void FTerrainGenerationScheduler::ClearPendingTasks()
{
	check(IsInGameThread());

	TGuardValue<bool> PumpGuard(bIsPumping, true);

	for (int32 Index = 0; Index < TaskTypeCount; Index++)
	{
		Queues[Index].Reset();
	}

	TArray<FCompletedTask> ResultsToDiscard = MoveTemp(CompletedResults);

	CompletedResults.Reset();

	for (FCompletedTask& Task : ResultsToDiscard)
	{
		if (Task.Completion)
		{
			Task.Completion();
		}
	}
}

int32 FTerrainGenerationScheduler::GetPendingTaskCount(ETerrainGenerationTaskType Type) const
{
	return Queues[static_cast<int32>(Type)].Num();
}

int32 FTerrainGenerationScheduler::GetActiveTaskCount(ETerrainGenerationTaskType Type) const
{
	return ActiveTasks[static_cast<int32>(Type)];
}

int32 FTerrainGenerationScheduler::GetCompletedResultCount() const
{
	return CompletedResults.Num();
}

void FTerrainGenerationScheduler::SetPriorityProvider(FPriorityProvider InPriorityProvider)
{
	check(IsInGameThread());

	PriorityProvider = MoveTemp(InPriorityProvider);
}

int32 FTerrainGenerationScheduler::FindHighestPriorityCompletedResult() const
{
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

void FTerrainGenerationScheduler::DiscardInvalidCompletedResults()
{
	check(IsInGameThread());

	TArray<FCompletion> DiscardedCompletions;

	for (int32 Index = CompletedResults.Num() - 1; Index >= 0; Index--)
	{
		FCompletedTask& Task = CompletedResults[Index];

		if (Task.IsRequestValid && Task.IsRequestValid())
		{
			continue;
		}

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