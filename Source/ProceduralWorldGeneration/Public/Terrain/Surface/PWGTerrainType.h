// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "PWGTerrainType.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FTerrainType
{
	GENERATED_BODY()
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ToolTip = "Name used to identify this terrain classification in query results and debug readouts."))
	FString Name;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "0.0", ClampMax = "1.0",
			ToolTip = "Inclusive upper bound on normalized noise used to select this terrain type."))
	float HeightThreshold = 0.5f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ToolTip = "Color used for this terrain type in generated palette-colored textures."))
	FColor Color = FColor::White;
};
