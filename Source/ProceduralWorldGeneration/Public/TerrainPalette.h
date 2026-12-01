// Developed by Neko Creative technologies

#pragma once

#include "CoreMinimal.h"
#include "TerrainType.h"
#include "Engine/DataAsset.h"
#include "TerrainPalette.generated.h"

/**
 * 
 */
UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UTerrainPalette : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly,Category = "Terrain")
	TArray<FTerrainType> TerrainTypes;
};
