// Copyright BugSplat. All Rights Reserved.

using System.IO;
using System.Text.RegularExpressions;
using UnrealBuildTool;

public class BugSplatBreadcrumbs : ModuleRules
{
	public BugSplatBreadcrumbs(ReadOnlyTargetRules Target) : base(Target)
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
				"SlateCore"
			}
			);

		// Breadcrumbs can be written before the plugin manager knows the plugin's version.
		string Descriptor = File.ReadAllText(Path.Combine(PluginDirectory, "BugSplat.uplugin"));
		Match VersionName = Regex.Match(Descriptor, "\"VersionName\"\\s*:\\s*\"([^\"]*)\"");
		PrivateDefinitions.Add("BUGSPLAT_BREADCRUMBS_SDK_VERSION=\"" + (VersionName.Success ? VersionName.Groups[1].Value : "") + "\"");
	}
}
