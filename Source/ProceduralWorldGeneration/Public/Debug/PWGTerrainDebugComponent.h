// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Debug/PWGTerrainDebugSettings.h"
#include "Debug/PWGTerrainDebugSnapshot.h"
#include "Debug/PWGTerrainDebugGenerationState.h"
#include "Debug/PWGTerrainDebugCollisionState.h"
#include "Terrain/Modifiers/PWGModifierRegistry.h"
#include "PWGTerrainDebugComponent.generated.h"

class APWGTerrainManager;
class APWGTerrainChunk;
class UTextRenderComponent;
struct FTerrainSurfaceData;

UCLASS(ClassGroup = (Terrain), meta = (BlueprintSpawnableComponent))
class PROCEDURALWORLDGENERATION_API UPWGTerrainDebugComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPWGTerrainDebugComponent();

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

	/** Display a placement decision without registering it. Resubmit when the proposed geometry changes. */
	UFUNCTION(BlueprintCallable, Category="Terrain|Debug|Modifiers")
	FPWGModifierDecision ShowModifierPreview(const FPWGModifierRequest& Request, bool bUpdate = false);

	UFUNCTION(BlueprintCallable, Category="Terrain|Debug|Modifiers")
	void ClearModifierPreview();

	/** Number of grounded line segments at the last refresh. */
	UFUNCTION(BlueprintPure, Category="Terrain|Debug|Modifiers")
	int32 GetModifierDebugLineCount() const;

protected:
	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terrain|Debug",
		meta = (AllowPrivateAccess = "true",
			ToolTip = "Settings for this manager's terrain overlay, surface inspector, and debug drawing."))
	FTerrainDebugSettings DebugSettings;

	TWeakObjectPtr<APWGTerrainManager> TerrainManager;

	FTerrainDebugSnapshot DebugSnapshot;

	void ApplyDebugSettings();

	TSharedPtr<struct FPWGModifierDebugView> ModifierView;
	FDelegateHandle ModifierDrawHandle;
	void SyncModifierView(bool bEnable);
	void RefreshModifierView();
	void DrawModifierView(class UCanvas* Canvas, APlayerController* Controller);

	void RefreshDebugSnapshot();

	void DrawDebugInformation() const;
	
	bool ShouldDrawChunk(const FTerrainDebugChunkData& ChunkData) const;

	FColor GetChunkDebugColor(const FTerrainDebugChunkData& ChunkData) const;

	float GetDebugDrawLifetime() const;

	void DrawChunks() const;

	void DrawChunkBounds(const FTerrainDebugChunkData& ChunkData, const FColor& Color, const TSet<FIntPoint>& DrawnCoordinates) const;
	
	ETerrainDebugGenerationState GetChunkGenerationState(const FTerrainDebugChunkData& ChunkData) const;

	FColor GetChunkVisibilityColor(const FTerrainDebugChunkData& ChunkData) const;

	FColor GetChunkLODColor(const FTerrainDebugChunkData& ChunkData) const;

	FColor GetChunkGenerationColor(const FTerrainDebugChunkData& ChunkData) const;

	FString GetChunkGenerationStateText(const FTerrainDebugChunkData& ChunkData) const;

	FString FormatLOD(int32 LOD) const;

	FString BuildChunkDebugLabel(const FTerrainDebugChunkData& ChunkData) const;
	
	const FTerrainDebugChunkData* FindViewerChunk() const;

	uint64 GetScreenMessageKey(uint32 MessageIndex) const;

	void DrawCurrentChunkInformation() const;

	void ClearScreenMessages() const;
	
	TSet<TWeakObjectPtr<APWGTerrainChunk>> TintedChunks;

	void UpdateSurfaceTint();

	void ClearSurfaceTint();
	
	UPROPERTY(Transient)
	TMap<FIntPoint, TObjectPtr<UTextRenderComponent>> ChunkLabels;

	void UpdateChunkLabels();

	void ClearChunkLabels();

	void UpdateChunkLabel(const FTerrainDebugChunkData& ChunkData);
	
	void DrawStreamingDistances() const;

	void DrawStreamingSources() const;

	void DrawRadius(const FVector& Center, double Radius, const FColor& Color) const;

	FColor GetStreamingPriorityColor(ETerrainStreamingPriority Priority) const;
	
	ETerrainDebugCollisionState GetChunkCollisionState(const FTerrainDebugChunkData& ChunkData) const;

	FColor GetChunkCollisionColor(const FTerrainDebugChunkData& ChunkData) const;

	FString GetChunkCollisionStateText(const FTerrainDebugChunkData& ChunkData) const;
	
	bool TryGetInspectionLocation(FVector2D& OutLocation, FString& OutSelectionMethod) const;

	bool TryGetMouseInspectionLocation(FVector2D& OutLocation, FString& OutSelectionMethod) const;

	bool TryGetInspectionSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData, bool& bOutProcedural) const;

	void DrawSurfaceInspector() const;

	void DrawInspectionGeometry(const FTerrainSurfaceData& SurfaceData) const;

	void DrawInspectionInformation(const FTerrainSurfaceData& SurfaceData, bool bProcedural, const FString& SelectionMethod) const;

	void ShowInspectionMessage(const FString& Message) const;

	void ClearInspectorScreenMessage() const;
};
