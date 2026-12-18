using UnrealBuildTool;

public class XianYingEditorTarget : TargetRules
{
	public XianYingEditorTarget(TargetInfo Target) : base(Target)
	{
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		Type = TargetType.Editor;
		ExtraModuleNames.Add("XianYing");
	}
}
