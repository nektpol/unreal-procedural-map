// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"

enum class ETerrainDebugGenerationState : uint8
{
	Idle,
	NoisePending,
	NoiseReady,
	MeshPending,
	LODTransition,
	VisualReady
};