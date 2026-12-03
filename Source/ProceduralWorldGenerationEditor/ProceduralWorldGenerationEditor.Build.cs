using UnrealBuildTool;

public class ProceduralWorldGenerationEditor : ModuleRules
{
	public ProceduralWorldGenerationEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"InputCore",
				"Slate",
				"SlateCore",
				"UnrealEd",
				"ToolMenus",
				"ProceduralWorldGeneration"
			}
		);
	}
}