// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "TerrainType.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FTerrainType
{
	GENERATED_BODY()
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString Name;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeightThreshold = 0.5f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FColor Color = FColor::White;
};
