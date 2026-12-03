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
	using FGetPriority = TFunction<double(const FVector2D&)>;
	using FApplyResult = TFunction<void()>;

	void Enqueue(ETerrainGenerationTaskType Type, TFunction<bool()> IsRequestValid, FGetPriority GetPriority, FStartTask StartTask);
	void EnqueueCompletedResult(FApplyResult ApplyResult, FCompletion Completion);

	void SetViewerPosition(const FVector2D& InViewerPosition);
	void SetConcurrencyLimits(int32 NoiseLimit, int32 MeshLimit, int32 CollisionLimit);
	void SetSubmissionBudget(int32 MaxSubmissions, double TimeBudgetMs, bool bEnabled);

	void Pump();
	void ProcessCompletedResults();
	void ClearPendingTasks();

	int32 GetPendingTaskCount(ETerrainGenerationTaskType Type) const;
	int32 GetActiveTaskCount(ETerrainGenerationTaskType Type) const;
	int32 GetCompletedResultCount() const;

private:
	struct FQueuedTask
	{
		TFunction<bool()> IsRequestValid;
		FGetPriority GetPriority;
		FStartTask StartTask;
	};

	struct FCompletedTask
	{
		FApplyResult ApplyResult;
		FCompletion Completion;
	};

	static constexpr int32 TaskTypeCount = static_cast<int32>(ETerrainGenerationTaskType::Count);

	TArray<FQueuedTask> Queues[TaskTypeCount];
	TArray<FCompletedTask> CompletedResults;

	int32 ActiveTasks[TaskTypeCount] = {};
	int32 MaxConcurrentTasks[TaskTypeCount] = {4, 4, 2};

	int32 MaxSubmissionsPerFrame = 2;
	double SubmissionTimeBudgetMs = 2.0;

	bool bSubmissionBudgetEnabled = true;
	bool bIsPumping = false;
	bool bIsProcessingResults = false;

	uint64 LastSubmissionFrame = MAX_uint64;

	FVector2D ViewerPosition = FVector2D::ZeroVector;

	void ProcessQueue(ETerrainGenerationTaskType Type);
	void OnTaskCompleted(ETerrainGenerationTaskType Type);

	int32 FindHighestPriorityTask(const TArray<FQueuedTask>& Queue) const;
};