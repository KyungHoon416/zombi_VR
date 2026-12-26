using UnrealBuildTool;

public class ECLIPSE_UE5Target : TargetRules
{
	public ECLIPSE_UE5Target(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("ECLIPSE_UE5");
	}
}
