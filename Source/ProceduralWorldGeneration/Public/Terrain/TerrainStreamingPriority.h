// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "TerrainStreamingPriority.generated.h"

UENUM(BlueprintType)
enum class ETerrainStreamingPriority : uint8
{
	Low,
	Normal,
	High,
	Critical
};