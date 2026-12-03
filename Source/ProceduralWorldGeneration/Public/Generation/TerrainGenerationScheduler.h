// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"
#include "Templates/Function.h"

enum class ETerrainGenerationTaskType : uint8
{
	Noise,
	Mesh,
	Collision,
	Count
};

class PROCEDURALWORLDGENERATION_API FTerrainGenerationScheduler : public TSharedFromThis<FTerrainGenerationScheduler, ESPMode::ThreadSafe>
{
public:
	using FCompletion = TFunction<void()>;
	using FStartTask = TFunction<void(FCompletion)>;

	void Enqueue(ETerrainGenerationTaskType Type, TFunction<bool()> IsRequestValid, FStartTask StartTask);

	void Pump();
	void ClearPendingTasks();

	int32 GetPendingTaskCount(ETerrainGenerationTaskType Type) const;
	int32 GetActiveTaskCount(ETerrainGenerationTaskType Type) const;

private:
	struct FQueuedTask
	{
		TFunction<bool()> IsRequestValid;
		FStartTask StartTask;
	};

	static constexpr int32 TaskTypeCount = static_cast<int32>(ETerrainGenerationTaskType::Count);

	TArray<FQueuedTask> Queues[TaskTypeCount];

	int32 ActiveTasks[TaskTypeCount] = {};
	int32 MaxConcurrentTasks[TaskTypeCount] = {4, 4, 2};

	bool bIsPumping = false;

	void ProcessQueue(ETerrainGenerationTaskType Type);
	void OnTaskCompleted(ETerrainGenerationTaskType Type);
};