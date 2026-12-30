// Developed by Neko Creative Technologies
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "PWGHydrologySaveGame.generated.h"

/** Game-owned intent. Exclusions use the global link IDs returned by Get River Link ID. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGHydrologyRuntimeSettings
{
	GENERATED_BODY()
	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Hydrology")
	bool bEnableHydrology = false;

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Hydrology")
	FIntPoint CenterRegion = FIntPoint::ZeroValue;

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Hydrology")
	TArray<FGuid> ExcludedRiverLinks;
};

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGHydrologyState
{
	GENERATED_BODY()
	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Hydrology")
	int32 SchemaVersion = 0;

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Hydrology")
	int32 WorldSeed = 0;

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Hydrology")
	int32 WorldRevision = 0;

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Hydrology")
	int32 HydrologyRevision = 0;

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Hydrology")
	FString HydrologyLibraryPath;

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Hydrology")
	FString ModifierLibraryPath;

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Hydrology")
	bool bPublished = false;

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Hydrology")
	int64 GridSignature = 0;

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Hydrology")
	FPWGHydrologyRuntimeSettings Settings;
};

/** Optional standalone container. Games may embed the state alongside their terrain modifier state. */
UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGHydrologySaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Hydrology")
	FPWGHydrologyState State;
};
