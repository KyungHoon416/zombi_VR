using UnrealBuildTool;

public class ECLIPSE_UE5EditorTarget : TargetRules
{
	public ECLIPSE_UE5EditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("ECLIPSE_UE5");
	}
}
