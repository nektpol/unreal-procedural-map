// Developed by Neko Creative Technologies

#include "Generation/TerrainGenerationTask.h"

#include "Async/Async.h"
#include "HAL/PlatformTime.h"

void FTerrainGenerationTask::RequestNoiseMap(int32 Width, int32 Height, const FNoiseMapGenerationParameters& Parameters, TFunction<void(FNoiseMap)> Callback, FTerrainProfilingContext ProfilingContext)
{
	const double DispatchTime = ProfilingContext.IsValid()
		? FPlatformTime::Seconds()
		: 0.0;

	Async(EAsyncExecution::ThreadPool,
		[Width, Height, Parameters, DispatchTime, ProfilingContext, Callback = MoveTemp(Callback)]() mutable
		{
			if (DispatchTime > 0.0 && ProfilingContext.IsValid())
			{
				ProfilingContext.RecordDuration(
					ETerrainProfilingOperation::NoiseWorkerWait,
					DispatchTime,
					FPlatformTime::Seconds());
			}

			const double GenerationStartTime = ProfilingContext.IsValid()
				? FPlatformTime::Seconds()
				: 0.0;

			FNoiseMap NoiseMap = FNoiseMap::GenerateNoiseMap(
				Width,
				Height,
				Parameters);

			const double GenerationEndTime = GenerationStartTime > 0.0
				? FPlatformTime::Seconds()
				: 0.0;

			if (GenerationStartTime > 0.0)
			{
				ProfilingContext.RecordDuration(
					ETerrainProfilingOperation::NoiseGeneration,
					GenerationStartTime,
					GenerationEndTime);
			}

			AsyncTask(ENamedThreads::GameThread,
				[NoiseMap = MoveTemp(NoiseMap), Callback = MoveTemp(Callback), ProfilingContext, GenerationEndTime]() mutable
				{
					if (GenerationEndTime > 0.0 && ProfilingContext.IsValid())
					{
						ProfilingContext.RecordDuration(
							ETerrainProfilingOperation::NoiseResultDelivery,
							GenerationEndTime,
							FPlatformTime::Seconds());
					}

					if (Callback)
					{
						Callback(MoveTemp(NoiseMap));
					}
				});
		});
}

void FTerrainGenerationTask::RequestMeshData(const FNoiseMap& NoiseMap, float CellSize, float HeightMultiplier, const FRichCurve& HeightCurve, int32 LevelOfDetail, TFunction<void(FTerrainMeshData)> Callback, FTerrainProfilingContext ProfilingContext, bool bCollisionMesh)
{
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

	const double DispatchTime = ProfilingContext.IsValid()
		? FPlatformTime::Seconds()
		: 0.0;

	Async(EAsyncExecution::ThreadPool,
		[NoiseMap, CellSize, HeightMultiplier, HeightCurve, LevelOfDetail, ProfilingContext, DispatchTime, WorkerWaitOperation, GenerationOperation, DeliveryOperation, Callback = MoveTemp(Callback)]() mutable
		{
			if (DispatchTime > 0.0 && ProfilingContext.IsValid())
			{
				ProfilingContext.RecordDuration(
					WorkerWaitOperation,
					DispatchTime,
					FPlatformTime::Seconds());
			}

			const double GenerationStartTime = ProfilingContext.IsValid()
				? FPlatformTime::Seconds()
				: 0.0;

			FTerrainMeshData MeshData(
				NoiseMap,
				CellSize,
				HeightMultiplier,
				HeightCurve,
				LevelOfDetail);

			const double GenerationEndTime = GenerationStartTime > 0.0
				? FPlatformTime::Seconds()
				: 0.0;

			if (GenerationStartTime > 0.0)
			{
				ProfilingContext.RecordDuration(
					GenerationOperation,
					GenerationStartTime,
					GenerationEndTime);
			}

			AsyncTask(ENamedThreads::GameThread,
				[MeshData = MoveTemp(MeshData), Callback = MoveTemp(Callback), ProfilingContext, GenerationEndTime, DeliveryOperation]() mutable
				{
					if (GenerationEndTime > 0.0 && ProfilingContext.IsValid())
					{
						ProfilingContext.RecordDuration(
							DeliveryOperation,
							GenerationEndTime,
							FPlatformTime::Seconds());
					}

					if (Callback)
					{
						Callback(MoveTemp(MeshData));
					}
				});
		});
}