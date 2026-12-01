// Developed by Neko Creative technologies

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MapGenerator.generated.h"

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
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	int32 MapWidth = 100;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	int32 MapHeight = 100;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation", meta = (AllowPrivateAccess = "true"))
	float NoiseScale = 20.0f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Generation",meta = (AllowPrivateAccess = "true", ClampMin = "0.01"))
	float CellSize = 100.0f;
	
	UPROPERTY(EditAnywhere, Category = "Map Generation")
	bool bAutoGenerate = true;
};
