// Developed by Neko Creative technologies

#pragma once

#include "CoreMinimal.h"
#include "DrawType.generated.h"

UENUM(BlueprintType)
enum class ENoiseDrawType : uint8
{
	Grayscale UMETA(DisplayName = "Grayscale"),
	Color UMETA(DisplayName = "Color")
};
