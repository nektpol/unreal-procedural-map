// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"
#include "Templates/Function.h"
#include "TerrainGenerationPriority.h"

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
	using FApplyResult = TFunction<void()>;

	using FPriorityProvider = TFunction<FTerrainGenerationPriority(const FIntPoint&, ETerrainGenerationTaskType)>;

	void Enqueue(ETerrainGenerationTaskType Type, const FIntPoint& ChunkCoord, TFunction<bool()> IsRequestValid, FStartTask StartTask);
	void EnqueueCompletedResult(ETerrainGenerationTaskType Type, const FIntPoint& ChunkCoord, TFunction<bool()> IsRequestValid, FApplyResult ApplyResult, FCompletion Completion);
	void SetPriorityProvider(FPriorityProvider InPriorityProvider);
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
		FIntPoint ChunkCoord = FIntPoint::ZeroValue;

		TFunction<bool()> IsRequestValid;
		FStartTask StartTask;
	};

	struct FCompletedTask
	{
		FIntPoint ChunkCoord = FIntPoint::ZeroValue;

		ETerrainGenerationTaskType Type = ETerrainGenerationTaskType::Noise;

		TFunction<bool()> IsRequestValid;

		FApplyResult ApplyResult;
		FCompletion Completion;
	};

	static constexpr int32 TaskTypeCount = static_cast<int32>(ETerrainGenerationTaskType::Count);

	TArray<FQueuedTask> Queues[TaskTypeCount];
	TArray<FCompletedTask> CompletedResults;

	FPriorityProvider PriorityProvider;

	int32 ActiveTasks[TaskTypeCount] = {};
	int32 MaxConcurrentTasks[TaskTypeCount] = {4, 4, 2};

	int32 MaxSubmissionsPerFrame = 2;
	double SubmissionTimeBudgetMs = 2.0;

	bool bSubmissionBudgetEnabled = true;
	bool bIsPumping = false;
	bool bIsProcessingResults = false;

	uint64 LastSubmissionFrame = MAX_uint64;

	void ProcessQueue(ETerrainGenerationTaskType Type);
	void OnTaskCompleted(ETerrainGenerationTaskType Type);

	int32 FindHighestPriorityTask(ETerrainGenerationTaskType Type, const TArray<FQueuedTask>& Queue) const;
	int32 FindHighestPriorityCompletedResult() const;

	void DiscardInvalidCompletedResults();

};