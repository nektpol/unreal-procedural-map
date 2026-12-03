// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"

struct FChunkStreamingRequirements
{
	bool bRequired = false;
	bool bRequiresVisual = false;
	bool bRequiresCollision = false;

	int32 VisualLOD = INDEX_NONE;

	void AddSource(const bool bVisual, const bool bCollision, const int32 LOD)
	{
		bRequired = true;
		bRequiresCollision |= bCollision;

		if (bVisual)
		{
			bRequiresVisual = true;

			const int32 ValidLOD = FMath::Clamp(LOD, 0, 6);

			VisualLOD = VisualLOD == INDEX_NONE
				? ValidLOD
				: FMath::Min(VisualLOD, ValidLOD);
		}
	}
};