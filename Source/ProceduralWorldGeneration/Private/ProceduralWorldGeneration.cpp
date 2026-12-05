// Copyright Epic Games, Inc. All Rights Reserved.

#include "ProceduralWorldGeneration.h"
#include "Debug/PWGTerrainDebugCommands.h"

#define LOCTEXT_NAMESPACE "FProceduralWorldGenerationModule"

void FProceduralWorldGenerationModule::StartupModule()
{
	FPWGTerrainDebugCommands::Register();
}

void FProceduralWorldGenerationModule::ShutdownModule()
{
	FPWGTerrainDebugCommands::Unregister();
}

#undef LOCTEXT_NAMESPACE
	
IMPLEMENT_MODULE(FProceduralWorldGenerationModule, ProceduralWorldGeneration)