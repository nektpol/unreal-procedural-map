// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Debug/TerrainDebugSettings.h"
#include "Debug/TerrainDebugSnapshot.h"
#include "TerrainDebugComponent.generated.h"

class ATerrainManager;

UCLASS(ClassGroup = (Terrain), meta = (BlueprintSpawnableComponent))
class PROCEDURALWORLDGENERATION_API UTerrainDebugComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerrainDebugComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "Terrain|Debug")
	void SetDebugEnabled(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "Terrain|Debug")
	bool IsDebugEnabled() const;

	UFUNCTION(BlueprintCallable, Category = "Terrain|Debug")
	void SetDebugSettings(const FTerrainDebugSettings& InSettings);

	UFUNCTION(BlueprintPure, Category = "Terrain|Debug")
	FTerrainDebugSettings GetDebugSettings() const;

	const FTerrainDebugSnapshot& GetDebugSnapshot() const;

protected:
	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain|Debug", meta = (AllowPrivateAccess = "true"))
	FTerrainDebugSettings DebugSettings;

	TWeakObjectPtr<ATerrainManager> TerrainManager;

	FTerrainDebugSnapshot DebugSnapshot;

	void ApplyDebugSettings();

	void RefreshDebugSnapshot();

	void DrawDebugInformation() const;
	
	bool ShouldDrawChunk(const FTerrainDebugChunkData& ChunkData) const;

	FColor GetChunkDebugColor(const FTerrainDebugChunkData& ChunkData) const;

	float GetDebugDrawLifetime() const;

	void DrawChunks() const;

	void DrawChunkBounds(const FTerrainDebugChunkData& ChunkData, const FColor& Color) const;

	void DrawChunkCoordinates(const FTerrainDebugChunkData& ChunkData) const;
};