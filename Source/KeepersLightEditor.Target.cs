using UnrealBuildTool;

public class KeepersLightEditorTarget : TargetRules
{
	public KeepersLightEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("KeepersLight");
	}
}
