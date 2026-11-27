// TrueLimit for Unreal Engine. MIT License. Copyright (c) 2026 Brekem.
using UnrealBuildTool;

public class TrueLimit : ModuleRules
{
	public TrueLimit(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		// truelimit.h is copied next to the module sources (ThirdParty) so the plugin is self-contained.
		PrivateIncludePaths.Add(System.IO.Path.Combine(ModuleDirectory, "ThirdParty"));
	}
}
