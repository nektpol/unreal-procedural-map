// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ProceduralWorldGeneration : ModuleRules
{
	public ProceduralWorldGeneration(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
		
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new[] { "ImageCore", "AssetRegistry" });
		}

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core", 
				"CoreUObject",
				"Engine",
				"GameplayTags",
				"ProceduralMeshComponent",
			}
			);
			
		
		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Projects",
				"PhysicsCore",
				"NavigationSystem",
				"Slate",
				"SlateCore",
				"RHI",
				"RenderCore",
			}
			);
	}
}
