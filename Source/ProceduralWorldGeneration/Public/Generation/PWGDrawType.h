// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "PWGDrawType.generated.h"

UENUM(BlueprintType)
enum class ENoiseDrawType : uint8
{
	Grayscale UMETA(DisplayName = "Grayscale"),
	Color UMETA(DisplayName = "Color"),
	Mesh UMETA(DisplayName = "Mesh")
};
