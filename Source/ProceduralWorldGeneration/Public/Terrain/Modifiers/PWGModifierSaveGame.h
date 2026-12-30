// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Terrain/Modifiers/PWGModifierLibrary.h"
#include "PWGModifierSaveGame.generated.h"

UENUM(BlueprintType)
enum class EPWGModifierScope : uint8 { Persistent, TransientOnly, All };

/** A committed edit in world cm. Resolve profiles and curves by stable key and revision. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGSavedModifier
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Modifier")
	FPWGModifierRequest Request;

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Modifier")
	int32 DefinitionRevision = 0;

	/** Stored before the definition's height offset. Never resample a committed foundation. */
	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Modifier")
	double FoundationHeight = 0.;
};

/** Embed this value in a game save. A default, uncaptured state is deliberately invalid. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGModifierState
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Persistence")
	int32 SchemaVersion = 0;

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Persistence")
	int32 WorldSeed = 0;

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Persistence")
	int32 WorldRevision = 0;

	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Persistence")
	TArray<FPWGSavedModifier> Modifiers;
};

/** Optional standalone container for Unreal's Save Game to Slot and Load Game from Slot. */
UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGModifierSaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY(SaveGame, BlueprintReadWrite, Category="Persistence")
	FPWGModifierState State;
};

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGModifierRestoreResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Persistence")
	bool bSuccess = false;

	UPROPERTY(BlueprintReadOnly, Category="Persistence")
	int32 Restored = 0;

	UPROPERTY(BlueprintReadOnly, Category="Persistence")
	int32 Removed = 0;

	UPROPERTY(BlueprintReadOnly, Category="Persistence")
	FGuid FailedId;

	UPROPERTY(BlueprintReadOnly, Category="Persistence")
	FGuid ConflictId;

	UPROPERTY(BlueprintReadOnly, Category="Persistence")
	FString Error;
};
