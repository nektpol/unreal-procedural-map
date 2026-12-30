// Copyright Epic Games, Inc. All Rights Reserved.

#include "ProceduralWorldGeneration.h"
#include "Debug/PWGTerrainDebugCommands.h"
#include "NoiseMap/PWGNoiseMap.h"
#include "Interfaces/IPluginManager.h"
#include "GameplayTagsManager.h"

#define LOCTEXT_NAMESPACE "FProceduralWorldGenerationModule"

void FProceduralWorldGenerationModule::StartupModule()
{
	if (const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("ProceduralWorldGeneration")))
		UGameplayTagsManager::Get().AddTagIniSearchPath(Plugin->GetBaseDir() / TEXT("Config/Tags"));
	FPWGTerrainDebugCommands::Register();
}

void FProceduralWorldGenerationModule::ShutdownModule()
{
	FNoiseMap::FlushPendingTextureUploads();
	FPWGTerrainDebugCommands::Unregister();
}

#undef LOCTEXT_NAMESPACE
	
IMPLEMENT_MODULE(FProceduralWorldGenerationModule, ProceduralWorldGeneration)
