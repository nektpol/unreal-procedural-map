// Developed by Neko Creative Technologies

#include "Generation/PWGTerrainGenerationTask.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include "Async/Async.h"
#include "HAL/PlatformTime.h"

void FPWGTerrainGenerationTask::RequestNoiseMap(int32 Width, int32 Height, const FNoiseMapGenerationParameters& Parameters, TFunction<void(FNoiseMap)> Callback, FTerrainProfilingContext ProfilingContext)
{
	RequestTrackedNoiseMap(
		Width,
		Height,
		Parameters,
		[Callback = MoveTemp(Callback)](FTerrainTrackedNoiseMapPtr Payload) mutable
		{
			if (Callback && Payload.IsValid())
			{
				Callback(Payload->TakeData());
			}
		},
		MoveTemp(ProfilingContext));
}

void FPWGTerrainGenerationTask::RequestMeshData(const FNoiseMap& NoiseMap, float CellSize, float HeightMultiplier, const FRichCurve& HeightCurve, int32 LevelOfDetail, TFunction<void(FTerrainMeshData)> Callback, FTerrainProfilingContext ProfilingContext, bool bCollisionMesh)
{
	RequestTrackedMeshData(
		NoiseMap,
		CellSize,
		HeightMultiplier,
		HeightCurve,
		LevelOfDetail,
		[Callback = MoveTemp(Callback)](FTerrainTrackedMeshDataPtr Payload) mutable
		{
			if (Callback && Payload.IsValid())
			{
				Callback(Payload->TakeData());
			}
		},
		MoveTemp(ProfilingContext),
		bCollisionMesh);
}

void FPWGTerrainGenerationTask::RequestTrackedNoiseMap(int32 Width, int32 Height, const FNoiseMapGenerationParameters& Parameters, TFunction<void(FTerrainTrackedNoiseMapPtr)> Callback, FTerrainProfilingContext ProfilingContext, TFunction<void(FNoiseMap&)> HeightEdits, FNoiseMap Source)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_NoiseDispatch);
	const double DispatchTime = ProfilingContext.IsValid()
		? FPlatformTime::Seconds()
		: 0.0;

	ProfilingContext.MarkRequestDispatched();

	Async(EAsyncExecution::ThreadPool,
		[Width, Height, Parameters, DispatchTime, ProfilingContext, Callback = MoveTemp(Callback), HeightEdits = MoveTemp(HeightEdits), Source = MoveTemp(Source)]() mutable
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(PWG_NoiseWorker);
			if (DispatchTime > 0.0 && ProfilingContext.IsValid())
			{
				ProfilingContext.RecordDuration(
					ETerrainProfilingOperation::NoiseWorkerWait,
					DispatchTime,
					FPlatformTime::Seconds());
			}

			const double GenerationStartTime = (ProfilingContext.IsValid() || ProfilingContext.RequestTicket.IsValid())
				? FPlatformTime::Seconds()
				: 0.0;

			FNoiseMap NoiseMap = [&]() -> FNoiseMap
			{
				TRACE_CPUPROFILER_EVENT_SCOPE(PWG_NoiseGeneration);
				if (Source.IsValid()) return MoveTemp(Source);
				return FNoiseMap::GenerateNoiseMap(Width, Height, Parameters);
			}();
			if (HeightEdits) HeightEdits(NoiseMap);

			const double GenerationEndTime = GenerationStartTime > 0.0
				? FPlatformTime::Seconds()
				: 0.0;

			ProfilingContext.MarkRequestWorkerCompleted(GenerationStartTime, GenerationEndTime);

			FTerrainTrackedNoiseMapPtr Payload =
				MakeShared<TPWGTerrainTrackedPayload<FNoiseMap>, ESPMode::ThreadSafe>(
					ProfilingContext.MemoryTracker,
					ETerrainAsyncMemoryCategory::NoiseResult,
					MoveTemp(NoiseMap));

			if (GenerationStartTime > 0.0)
			{
				ProfilingContext.RecordDuration(
					ETerrainProfilingOperation::NoiseGeneration,
					GenerationStartTime,
					GenerationEndTime);
			}

			AsyncTask(ENamedThreads::GameThread,
				[Payload = MoveTemp(Payload), Callback = MoveTemp(Callback), ProfilingContext, GenerationEndTime]() mutable
				{
					TRACE_CPUPROFILER_EVENT_SCOPE(PWG_NoiseDeliveryCallback);
					if (GenerationEndTime > 0.0 && ProfilingContext.IsValid())
					{
						ProfilingContext.RecordDuration(
							ETerrainProfilingOperation::NoiseResultDelivery,
							GenerationEndTime,
							FPlatformTime::Seconds());
					}

					ProfilingContext.MarkRequestDelivered();

					if (Callback)
					{
						Callback(MoveTemp(Payload));
					}
				});
		});
}

void FPWGTerrainGenerationTask::RequestTrackedMeshData(const FNoiseMap& NoiseMap, float CellSize, float HeightMultiplier, const FRichCurve& HeightCurve, int32 LevelOfDetail, TFunction<void(FTerrainTrackedMeshDataPtr)> Callback, FTerrainProfilingContext ProfilingContext, bool bCollisionMesh, TSharedPtr<const FPWGBiomeShading> Shading, int32 CollisionAxis)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_MeshOrCollisionDispatch);
	ProfilingContext.LOD = LevelOfDetail;

	const ETerrainProfilingOperation WorkerWaitOperation = bCollisionMesh
		? ETerrainProfilingOperation::CollisionWorkerWait
		: ETerrainProfilingOperation::MeshWorkerWait;

	const ETerrainProfilingOperation GenerationOperation = bCollisionMesh
		? ETerrainProfilingOperation::CollisionGeneration
		: ETerrainProfilingOperation::MeshGeneration;

	const ETerrainProfilingOperation DeliveryOperation = bCollisionMesh
		? ETerrainProfilingOperation::CollisionResultDelivery
		: ETerrainProfilingOperation::MeshResultDelivery;

	const ETerrainAsyncMemoryCategory InputMemoryCategory = bCollisionMesh
		? ETerrainAsyncMemoryCategory::CollisionWorkerInput
		: ETerrainAsyncMemoryCategory::VisualMeshWorkerInput;

	const ETerrainAsyncMemoryCategory ResultMemoryCategory = bCollisionMesh
		? ETerrainAsyncMemoryCategory::CollisionResult
		: ETerrainAsyncMemoryCategory::VisualMeshResult;

	const double DispatchTime = ProfilingContext.IsValid()
		? FPlatformTime::Seconds()
		: 0.0;

	FTerrainTrackedNoiseMapPtr InputPayload =
		MakeShared<TPWGTerrainTrackedPayload<FNoiseMap>, ESPMode::ThreadSafe>(
			ProfilingContext.MemoryTracker,
			InputMemoryCategory,
			NoiseMap);

	ProfilingContext.MarkRequestDispatched();

	Async(EAsyncExecution::ThreadPool,
		[CollisionAxis, InputPayload = MoveTemp(InputPayload), CellSize, HeightMultiplier, HeightCurve, LevelOfDetail, Shading = MoveTemp(Shading), ProfilingContext, DispatchTime, WorkerWaitOperation, GenerationOperation, DeliveryOperation, ResultMemoryCategory, Callback = MoveTemp(Callback)]() mutable
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(PWG_MeshOrCollisionWorker);
			if (DispatchTime > 0.0 && ProfilingContext.IsValid())
			{
				ProfilingContext.RecordDuration(
					WorkerWaitOperation,
					DispatchTime,
					FPlatformTime::Seconds());
			}

			const double GenerationStartTime = (ProfilingContext.IsValid() || ProfilingContext.RequestTicket.IsValid())
				? FPlatformTime::Seconds()
				: 0.0;

			FTerrainMeshData MeshData = [&]() -> FTerrainMeshData
			{
				if (GenerationOperation == ETerrainProfilingOperation::CollisionGeneration)
				{
					TRACE_CPUPROFILER_EVENT_SCOPE(PWG_CollisionGeneration);
					FTerrainMeshData Physics(InputPayload->GetData(), CellSize, HeightMultiplier, HeightCurve, LevelOfDetail);
					if (LevelOfDetail == 0 && CollisionAxis > 1) Physics.PartitionCollision(CollisionAxis);
					return Physics;
				}
				TRACE_CPUPROFILER_EVENT_SCOPE(PWG_MeshGeneration);
				FTerrainMeshData Visual(InputPayload->GetData(), CellSize, HeightMultiplier, HeightCurve, LevelOfDetail);
				if (Shading)
				{
					Visual.ApplyBiomeShading(*Shading);
					Visual.SurfaceGrid.Build(*Shading, InputPayload->GetData(), CellSize, HeightMultiplier, HeightCurve);
				}
				return Visual;
			}();

			const double GenerationEndTime = GenerationStartTime > 0.0
				? FPlatformTime::Seconds()
				: 0.0;

			ProfilingContext.MarkRequestWorkerCompleted(GenerationStartTime, GenerationEndTime);

			FTerrainTrackedMeshDataPtr ResultPayload =
				MakeShared<TPWGTerrainTrackedPayload<FTerrainMeshData>, ESPMode::ThreadSafe>(
					ProfilingContext.MemoryTracker,
					ResultMemoryCategory,
					MoveTemp(MeshData));

			if (GenerationStartTime > 0.0)
			{
				ProfilingContext.RecordDuration(
					GenerationOperation,
					GenerationStartTime,
					GenerationEndTime);
			}

			AsyncTask(ENamedThreads::GameThread,
				[ResultPayload = MoveTemp(ResultPayload), Callback = MoveTemp(Callback), ProfilingContext, GenerationEndTime, DeliveryOperation]() mutable
				{
					TRACE_CPUPROFILER_EVENT_SCOPE(PWG_MeshOrCollisionDeliveryCallback);
					if (GenerationEndTime > 0.0 && ProfilingContext.IsValid())
					{
						ProfilingContext.RecordDuration(
							DeliveryOperation,
							GenerationEndTime,
							FPlatformTime::Seconds());
					}

					ProfilingContext.MarkRequestDelivered();

					if (Callback)
					{
						Callback(MoveTemp(ResultPayload));
					}
				});
		});
}
