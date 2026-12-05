// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"
#include "Templates/Function.h"
#include "Generation/PWGTerrainGenerationPriority.h"
#include "Profiling/PWGTerrainProfilingContext.h"

class PROCEDURALWORLDGENERATION_API FPWGTerrainGenerationScheduler : public TSharedFromThis<FPWGTerrainGenerationScheduler, ESPMode::ThreadSafe>
{
public:
	using FCompletion = TFunction<void()>;
	using FStartTask = TFunction<void(FCompletion, FTerrainProfilingContext)>;
	using FApplyResult = TFunction<ETerrainRequestOutcome()>;

	using FPriorityProvider = TFunction<FTerrainGenerationPriority(const FIntPoint&, ETerrainGenerationTaskType)>;

	void Enqueue(ETerrainGenerationTaskType Type, const FIntPoint& ChunkCoord, TFunction<bool()> IsRequestValid, FStartTask StartTask, int32 LOD = INDEX_NONE);
	void EnqueueCompletedResult(ETerrainGenerationTaskType Type, const FIntPoint& ChunkCoord, TFunction<bool()> IsRequestValid, FApplyResult ApplyResult, FCompletion Completion, const FTerrainProfilingContext& ProfilingContext);
	void SetProfiler(const FTerrainProfilerPtr& InProfiler);
	void SetRequestTracker(const FTerrainRequestTrackerPtr& InTracker);
	void SetPriorityProvider(FPriorityProvider InPriorityProvider);
	void SetConcurrencyLimits(int32 NoiseLimit, int32 MeshLimit, int32 CollisionLimit);
	void SetSubmissionBudget(int32 MaxSubmissions, double TimeBudgetMs, bool bEnabled);

	void Pump();
	void ProcessCompletedResults();
	void ClearPendingTasks();

	int32 GetPendingTaskCount(ETerrainGenerationTaskType Type) const;
	int32 GetActiveTaskCount(ETerrainGenerationTaskType Type) const;
	int32 GetCompletedResultCount() const;
	
	FTerrainProfilerPtr GetProfiler() const;
	uint64 GetContainerAllocatedBytes() const;
	FTerrainAsyncMemoryTrackerPtr GetMemoryTracker() const;
	void BuildAsyncMemorySnapshot(FTerrainAsyncMemorySnapshot& OutSnapshot) const;

private:
	
	static void ApplyProfiledResult(ETerrainGenerationTaskType Type, const FTerrainProfilingContext& ProfilingContext, FApplyResult& ApplyResult);
	
	struct FQueuedTask
	{
		FIntPoint ChunkCoord = FIntPoint::ZeroValue;
		FTerrainProfilingContext ProfilingContext;
		double EnqueueTimeSeconds = 0.0;

		TFunction<bool()> IsRequestValid;
		FStartTask StartTask;
	};

	struct FCompletedTask
	{
		FIntPoint ChunkCoord = FIntPoint::ZeroValue;
		FTerrainProfilingContext ProfilingContext;
		double EnqueueTimeSeconds = 0.0;

		ETerrainGenerationTaskType Type = ETerrainGenerationTaskType::Noise;

		TFunction<bool()> IsRequestValid;

		FApplyResult ApplyResult;
		FCompletion Completion;
	};

	static constexpr int32 TaskTypeCount = static_cast<int32>(ETerrainGenerationTaskType::Count);

	TArray<FQueuedTask> Queues[TaskTypeCount];
	TArray<FCompletedTask> CompletedResults;

	FPriorityProvider PriorityProvider;
	FTerrainProfilerPtr Profiler;
	FTerrainRequestTrackerPtr RequestTracker;
	uint64 NextProfilingRequestID = 0;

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
	
	FTerrainAsyncMemoryTrackerPtr MemoryTracker = MakeShared<FPWGTerrainAsyncMemoryTracker, ESPMode::ThreadSafe>();

};