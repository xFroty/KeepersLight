using UnrealBuildTool;

public class KeepersLight : ModuleRules
{
	public KeepersLight(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput"
		});

		PublicIncludePaths.Add(ModuleDirectory);
	}
}
