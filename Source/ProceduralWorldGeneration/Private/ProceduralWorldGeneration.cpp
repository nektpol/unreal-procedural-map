// Copyright Epic Games, Inc. All Rights Reserved.

#include "ProceduralWorldGeneration.h"
#include "Debug/PWGTerrainDebugCommands.h"

#define LOCTEXT_NAMESPACE "FProceduralWorldGenerationModule"

void FProceduralWorldGenerationModule::StartupModule()
{
	FTerrainDebugCommands::Register();
}

void FProceduralWorldGenerationModule::ShutdownModule()
{
	FTerrainDebugCommands::Unregister();
}

#undef LOCTEXT_NAMESPACE
	
IMPLEMENT_MODULE(FProceduralWorldGenerationModule, ProceduralWorldGeneration)