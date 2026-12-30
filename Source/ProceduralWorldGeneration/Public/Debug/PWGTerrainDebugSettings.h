// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Debug/PWGTerrainDebugColorMode.h"
#include "Debug/PWGTerrainDebugInspectionMode.h"
#include "Debug/PWGModifierDebugSettings.h"
#include "PWGTerrainDebugSettings.generated.h"

USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FTerrainDebugSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug",
		meta = (ToolTip = "Enables the terrain debug overlay and its periodic updates."))
	bool bEnabled = false;

	/** Can run independently of the chunk overlay. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug|Modifiers")
	bool bShowModifiers = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug|Modifiers")
	FPWGModifierDebugSettings Modifiers;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Chunks",
		meta = (ToolTip = "Draws the boundaries of assigned chunks within the debug draw distance."))
	bool bDrawChunkBounds = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Chunks",
		meta = (ToolTip = "Adds the chunk grid coordinate to each world-space label."))
	bool bDrawChunkCoordinates = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Chunks",
		meta = (ToolTip = "Adds the current, desired, and requested LOD to each chunk label."))
	bool bDrawChunkLOD = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Chunks",
		meta = (ToolTip = "Adds the noise and visual generation state to each chunk label."))
	bool bDrawGenerationState = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Chunks",
		meta = (ToolTip = "Adds the collision state to each chunk label."))
	bool bDrawCollisionState = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Streaming",
		meta = (ToolTip = "Draws a marker for each gameplay streaming source and a ring for each positive radius."))
	bool bDrawStreamingSources = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Streaming",
		meta = (ToolTip = "Draws the effective chunk retention radius around the viewer."))
	bool bDrawRetentionDistance = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Streaming",
		meta = (ToolTip = "Draws the maximum visual streaming radius around the viewer."))
	bool bDrawViewDistance = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Statistics",
		meta = (ToolTip = "Reserved for an overlay statistics display. PWG Monitor shows the available runtime statistics."))
	bool bShowRuntimeStatistics = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing",
		meta = (ClampMin = "0.01", ToolTip = "Time in seconds between terrain debug updates."))
	float RefreshInterval = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing",
		meta = (ClampMin = "0.0",
			ToolTip = "Maximum distance in centimetres from the viewer to a chunk's bounds for bounds, labels, and tint."))
	float DebugDrawDistance = 150000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing",
		meta = (ClampMin = "0.0", ToolTip = "Line thickness for chunk boundaries and streaming rings."))
	float LineThickness = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing",
		meta = (ToolTip = "Vertical offset in centimetres for chunk bounds, world labels, and streaming visualization."))
	float VerticalOffset = 100.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing",
		meta = (ClampMin = "0.1", ToolTip = "Scale of world-space chunk labels."))
	float TextScale = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing",
		meta = (ToolTip = "Draws debug primitives with foreground depth priority."))
	bool bDrawInForeground = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors",
		meta = (ToolTip = "Color of a visible chunk in Visibility mode when no gameplay streaming source requires it."))
	FColor VisibleChunkColor = FColor::Green;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors",
		meta = (ToolTip = "Color of a hidden chunk in Visibility mode when no gameplay streaming source requires it."))
	FColor HiddenChunkColor = FColor(100, 100, 100);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors",
		meta = (ToolTip = "Color that takes priority in Visibility mode for chunks required by a gameplay streaming source."))
	FColor StreamingSourceChunkColor = FColor::Orange;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors",
		meta = (ToolTip = "Color of world-space chunk labels and on-screen debug text."))
	FColor TextColor = FColor::White;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing",
		meta = (ToolTip = "Selects how chunk bounds and tint show visibility, LOD, generation, or collision."))
	ETerrainDebugColorMode ColorMode = ETerrainDebugColorMode::Visibility;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|LOD",
		meta = (ToolTip = "Colors indexed by the current visual LOD, starting with LOD 0."))
	TArray<FColor> LODColors = {
		FColor(0, 220, 83),
		FColor(140, 219, 70),
		FColor(228, 216, 66),
		FColor(242, 161, 60),
		FColor(237, 83, 83),
		FColor(172, 101, 220),
		FColor(77, 140, 219)
	};

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|LOD",
		meta = (ToolTip = "Fallback color in LOD mode when the current LOD has no entry in the color array."))
	FColor InvalidLODColor = FColor(100, 100, 100);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Generation",
		meta = (ToolTip = "Color in Generation mode for a chunk with neither ready noise nor a noise request."))
	FColor IdleColor = FColor(100, 100, 100);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Generation",
		meta = (ToolTip = "Color in Generation mode while a chunk waits for requested noise."))
	FColor NoisePendingColor = FColor(230, 200, 60);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Generation",
		meta = (ToolTip = "Color in Generation mode when noise is ready and the chunk has neither a ready visual nor a pending mesh request."))
	FColor NoiseReadyColor = FColor(0, 200, 200);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Generation",
		meta = (ToolTip = "Color in Generation mode while the chunk waits for its first visual mesh."))
	FColor MeshPendingColor = FColor(77, 140, 219);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Generation",
		meta = (ToolTip = "Color in Generation mode while a replacement LOD is requested and the previous visual is ready."))
	FColor LODTransitionColor = FColor(172, 101, 220);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Generation",
		meta = (ToolTip = "Color in Generation mode when the visual is ready and no LOD change is pending."))
	FColor VisualReadyColor = FColor(0, 220, 83);
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Screen",
		meta = (ToolTip = "Shows the viewer's chunk coordinate, LODs, generation and collision state, and streaming source coverage on screen."))
	bool bShowCurrentChunk = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Screen",
		meta = (ClampMin = "0.1", ToolTip = "Scale of the current-chunk and surface inspector readouts."))
	float ScreenTextScale = 1.5f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing",
		meta = (ToolTip = "Applies the selected debug color to terrain materials that use the debug tint parameters."))
	bool bDrawSurfaceTint = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing",
		meta = (ClampMin = "0.0", ClampMax = "1.0",
			ToolTip = "Strength passed to the terrain material, from 0 for no tint to 1 for full tint."))
	float SurfaceTintStrength = 0.65f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Streaming",
		meta = (ToolTip = "Draws the viewer's collision request radius."))
	bool bDrawCollisionDistance = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Drawing",
		meta = (ClampMin = "12", ClampMax = "256", ToolTip = "Number of line segments used to draw each debug ring."))
	int32 CircleSegments = 96;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Streaming",
		meta = (ToolTip = "Color of the viewer's maximum visual streaming radius."))
	FColor ViewDistanceColor = FColor::Blue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Streaming",
		meta = (ToolTip = "Color of the viewer's effective chunk retention radius."))
	FColor RetentionDistanceColor = FColor::Purple;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Streaming",
		meta = (ToolTip = "Color of the viewer's collision request radius."))
	FColor CollisionDistanceColor = FColor::Cyan;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Priority",
		meta = (ToolTip = "Color of markers and rings for Low priority streaming sources."))
	FColor LowPriorityColor = FColor(100, 100, 100);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Priority",
		meta = (ToolTip = "Color of markers and rings for Normal priority streaming sources."))
	FColor NormalPriorityColor = FColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Priority",
		meta = (ToolTip = "Color of markers and rings for High priority streaming sources."))
	FColor HighPriorityColor = FColor::Orange;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Priority",
		meta = (ToolTip = "Color of markers and rings for Critical priority streaming sources."))
	FColor CriticalPriorityColor = FColor::Red;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Collision",
		meta = (ToolTip = "Color in Collision mode when required collision is ready."))
	FColor CollisionReadyColor = FColor::Green;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Collision",
		meta = (ToolTip = "Color in Collision mode while required collision is requested and still pending."))
	FColor CollisionPendingColor = FColor::Yellow;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Collision",
		meta = (ToolTip = "Color in Collision mode when collision is required but is neither ready nor requested."))
	FColor CollisionMissingColor = FColor::Red;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Colors|Collision",
		meta = (ToolTip = "Color in Collision mode when the chunk does not currently require collision."))
	FColor CollisionNotRequiredColor = FColor(100, 100, 100);
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Inspector",
		meta = (ToolTip = "Shows the terrain sample readout and any enabled inspection markers and arrows."))
	bool bShowSurfaceInspector = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Inspector",
		meta = (ToolTip = "Chooses the sample location from the mouse cursor, the viewer, or a fixed world position."))
	ETerrainDebugInspectionMode InspectionMode = ETerrainDebugInspectionMode::Mouse;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Inspector",
		meta = (ToolTip = "World XY coordinates in centimetres to sample in Fixed mode."))
	FVector2D InspectionLocation = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Inspector",
		meta = (ToolTip = "Evaluates procedural terrain at the inspection point when the loaded terrain query fails."))
	bool bAllowProceduralInspection = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Inspector",
		meta = (ToolTip = "Draws a crosshair at the inspected terrain position."))
	bool bDrawInspectionMarker = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Inspector",
		meta = (ToolTip = "Draws an arrow along the inspected surface normal."))
	bool bDrawSurfaceNormal = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Inspector",
		meta = (ToolTip = "Draws an arrow down the inspected slope when a downhill direction exists."))
	bool bDrawDownhillDirection = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Inspector",
		meta = (ClampMin = "1.0", ToolTip = "Half-width of the inspection crosshair in centimetres."))
	float InspectionMarkerSize = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Inspector",
		meta = (ClampMin = "1.0", ToolTip = "Length in centimetres of the surface normal and downhill arrows."))
	float InspectionNormalLength = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Inspector",
		meta = (ClampMin = "1.0",
			ToolTip = "Maximum mouse ray distance in centimetres for the terrain trace and reference-plane fallback."))
	float InspectionTraceDistance = 10000000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Inspector",
		meta = (ToolTip = "World Z in centimetres of the fallback plane used by Mouse mode."))
	float InspectionPlaneHeight = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Inspector",
		meta = (ToolTip = "Color of the crosshair at the inspected surface point."))
	FColor InspectionMarkerColor = FColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Inspector",
		meta = (ToolTip = "Color of the arrow that shows the inspected surface normal."))
	FColor InspectionNormalColor = FColor::Yellow;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Inspector",
		meta = (ToolTip = "Color of the arrow that shows the downhill direction."))
	FColor InspectionDownhillColor = FColor::Red;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug|Inspector",
		meta = (ClampMin = "0.0", ToolTip = "Line thickness for the inspection crosshair and arrows."))
	float InspectionLineThickness = 2.f;
};
