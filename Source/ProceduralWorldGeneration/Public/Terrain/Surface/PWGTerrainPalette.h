// Developed by Neko Creative technologies

#pragma once

#include "CoreMinimal.h"
#include "Terrain/Surface/PWGTerrainType.h"
#include "Engine/DataAsset.h"
#include "PWGTerrainPalette.generated.h"

/**
 * 
 */
UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGTerrainPalette : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly,Category = "Terrain",
		meta = (ToolTip = "Terrain classifications and colors selected from normalized noise using each entry's upper threshold."))
	TArray<FTerrainType> TerrainTypes;
};
