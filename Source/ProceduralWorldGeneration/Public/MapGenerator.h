// Developed by Neko Creative technologies

#pragma once

#include "CoreMinimal.h"
#include "DrawType.h"
#include "NoiseMap.h"
#include "GameFramework/Actor.h"
#include "MapGenerator.generated.h"

class UTerrainPalette;

UCLASS()
class PROCEDURALWORLDGENERATION_API AMapGenerator : public AActor
{
	GENERATED_BODY()
	
public:	

	AMapGenerator();
	
	UFUNCTION(CallInEditor, BlueprintCallable, BlueprintNativeEvent, Category = "Map Generation")
	void GenerateMap();
	
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true", ClampMin = "10"))
	int32 MapWidth = 100;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true", ClampMin = "10"))
	int32 MapHeight = 100;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true", ClampMin = "10"))
	float CellSize = 10.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	FNoiseMapGenerationParameters GenerationParameters;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	bool bAutoGenerate = true;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	ENoiseDrawType DrawType = ENoiseDrawType::Grayscale;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite,Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTerrainPalette> TerrainPalette;
};
