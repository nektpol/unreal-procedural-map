// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "TerrainDebugInspectionMode.generated.h"

UENUM(BlueprintType)
enum class ETerrainDebugInspectionMode : uint8
{
	Mouse,
	Viewer,
	Fixed
};