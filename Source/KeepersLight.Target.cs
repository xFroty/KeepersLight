using UnrealBuildTool;

public class KeepersLightTarget : TargetRules
{
	public KeepersLightTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("KeepersLight");
	}
}
