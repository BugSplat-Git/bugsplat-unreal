// Copyright BugSplat. All Rights Reserved.

using UnrealBuildTool;

public class BugSplatReplay : ModuleRules
{
	public BugSplatReplay(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine"
			}
			);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Slate",
				"SlateCore",
				"Projects",
				"RHI",
				"RenderCore",
				"ImageWrapper",
				"BugSplatBreadcrumbs"
			}
			);
	}
}
