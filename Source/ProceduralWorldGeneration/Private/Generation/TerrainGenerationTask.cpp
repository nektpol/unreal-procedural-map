// Developed by Neko Creative Technologies

#include "Generation/TerrainGenerationTask.h"
#include "Async/Async.h"

void FTerrainGenerationTask::RequestNoiseMap(int32 Width, int32 Height, const FNoiseMapGenerationParameters& Parameters, TFunction<void(FNoiseMap)> Callback)
{
	Async(EAsyncExecution::ThreadPool, [Width, Height, Parameters, Callback = MoveTemp(Callback)]() mutable
	{
		FNoiseMap NoiseMap = FNoiseMap::GenerateNoiseMap(Width, Height, Parameters);

		AsyncTask(ENamedThreads::GameThread, [NoiseMap = MoveTemp(NoiseMap), Callback = MoveTemp(Callback)]() mutable
		{
			if (Callback)
			{
				Callback(MoveTemp(NoiseMap));
			}
		});
	});
}

void FTerrainGenerationTask::RequestMeshData(const FNoiseMap& NoiseMap, float CellSize, float HeightMultiplier, 
	const FRichCurve& HeightCurve, int32 LevelOfDetail, TFunction<void(FTerrainMeshData)> Callback)
{
	Async(EAsyncExecution::ThreadPool, [NoiseMap, CellSize, HeightMultiplier, HeightCurve, LevelOfDetail, Callback = MoveTemp(Callback)]() mutable
	{
		FTerrainMeshData MeshData(NoiseMap, CellSize, HeightMultiplier, HeightCurve, LevelOfDetail);

		AsyncTask(ENamedThreads::GameThread, [MeshData = MoveTemp(MeshData), Callback = MoveTemp(Callback)]() mutable
		{
			if (Callback)
			{
				Callback(MoveTemp(MeshData));
			}
		});
	});
}