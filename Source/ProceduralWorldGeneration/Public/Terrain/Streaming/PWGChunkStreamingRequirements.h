// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Generation/PWGTerrainGenerationPriority.h"

struct FChunkStreamingRequirements
{
	bool bRequired = false;
	bool bRequiresVisual = false;
	bool bRequiresCollision = false;
	bool bRequiresNavigation = false;

	int32 VisualLOD = INDEX_NONE;

	FTerrainGenerationPriority NoisePriority;
	FTerrainGenerationPriority MeshPriority;
	FTerrainGenerationPriority CollisionPriority;

	void AddSource(bool bVisual, bool bCollision, int32 LOD, const FTerrainGenerationPriority& SourcePriority)
	{
		if (!bRequired || SourcePriority.IsHigherPriorityThan(NoisePriority))
		{
			NoisePriority = SourcePriority;
		}

		bRequired = true;

		if (bVisual)
		{
			if (!bRequiresVisual || SourcePriority.IsHigherPriorityThan(MeshPriority))
			{
				MeshPriority = SourcePriority;
			}

			bRequiresVisual = true;

			const int32 ValidLOD = FMath::Clamp(LOD, 0, 6);

			VisualLOD = VisualLOD == INDEX_NONE
				? ValidLOD
				: FMath::Min(VisualLOD, ValidLOD);
		}

		if (bCollision)
		{
			if (!bRequiresCollision || SourcePriority.IsHigherPriorityThan(CollisionPriority))
			{
				CollisionPriority = SourcePriority;
			}

			bRequiresCollision = true;
		}
	}
};