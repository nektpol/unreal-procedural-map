// Developed by Neko Creative Technologies

#include "Generation/TerrainGenerationScheduler.h"

#include "LogCategories.h"

void FTerrainGenerationScheduler::Enqueue(ETerrainGenerationTaskType Type, TFunction<bool()> IsRequestValid, FStartTask StartTask)
{
	check(IsInGameThread());

	const int32 Index = static_cast<int32>(Type);

	check(Index >= 0 && Index < TaskTypeCount);

	FQueuedTask Task;
	Task.IsRequestValid = MoveTemp(IsRequestValid);
	Task.StartTask = MoveTemp(StartTask);

	Queues[Index].Add(MoveTemp(Task));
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

void FTerrainGenerationScheduler::ProcessQueue(ETerrainGenerationTaskType Type)
{
	const int32 Index = static_cast<int32>(Type);

	TArray<FQueuedTask>& Queue = Queues[Index];

	// Remove invalidated requests before dispatching.
	Queue.RemoveAll([](const FQueuedTask& Task)
	{
		return !Task.IsRequestValid || !Task.IsRequestValid();
	});

	while (ActiveTasks[Index] < MaxConcurrentTasks[Index] && !Queue.IsEmpty())
	{
		FQueuedTask Task = MoveTemp(Queue[0]);

		Queue.RemoveAt(0, 1, EAllowShrinking::No);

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

	for (int32 Index = 0; Index < TaskTypeCount; Index++)
	{
		Queues[Index].Reset();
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