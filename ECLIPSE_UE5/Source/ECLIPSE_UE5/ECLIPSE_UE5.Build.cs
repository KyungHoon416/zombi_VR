using UnrealBuildTool;

public class ECLIPSE_UE5 : ModuleRules
{
	public ECLIPSE_UE5(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "UMG" });
		PrivateDependencyModuleNames.AddRange(new[] { "Slate", "SlateCore", "AugmentedReality", "EclipseRapier" });
	}
}
