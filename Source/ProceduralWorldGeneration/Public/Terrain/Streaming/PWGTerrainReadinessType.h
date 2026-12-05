// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "PWGTerrainReadinessType.generated.h"

UENUM(BlueprintType)
enum class ETerrainReadinessType : uint8
{
	Noise,
	Visual,
	Collision,
	Full
};