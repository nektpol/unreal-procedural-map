// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "PWGTerrainDebugColorMode.generated.h"

UENUM(BlueprintType)
enum class ETerrainDebugColorMode : uint8
{
	Visibility,
	LOD,
	GenerationState,
	CollisionState
};