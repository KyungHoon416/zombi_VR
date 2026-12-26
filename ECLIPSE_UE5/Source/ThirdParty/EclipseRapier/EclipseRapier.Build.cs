using System.IO;
using UnrealBuildTool;

// Rapier 3D 정적 라이브러리. Tools/Build-Rapier.ps1이 lib 폴더를 채운다.
public class EclipseRapier : ModuleRules
{
	public EclipseRapier(ReadOnlyTargetRules Target) : base(Target)
	{
		Type = ModuleType.External;
		PublicSystemIncludePaths.Add(Path.Combine(ModuleDirectory, "include"));

		string Lib;
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			Lib = Path.Combine(ModuleDirectory, "lib", "Win64", "eclipse_rapier.lib");
			// Rust 표준 라이브러리가 쓰는 시스템 라이브러리
			PublicSystemLibraries.AddRange(new[] { "synchronization.lib", "ntdll.lib", "userenv.lib", "ws2_32.lib", "bcrypt.lib" });
		}
		else if (Target.Platform == UnrealTargetPlatform.IOS)
		{
			Lib = Path.Combine(ModuleDirectory, "lib", "IOS", "libeclipse_rapier.a");
		}
		else if (Target.Platform == UnrealTargetPlatform.Android)
		{
			Lib = Path.Combine(ModuleDirectory, "lib", "Android", "libeclipse_rapier.a"); // arm64 전용
		}
		else
		{
			throw new BuildException("EclipseRapier: 지원하지 않는 플랫폼 " + Target.Platform);
		}

		if (!File.Exists(Lib))
		{
			throw new BuildException("EclipseRapier: " + Lib + " 이 없습니다. Tools/Build-Rapier.ps1을 실행하세요.");
		}
		PublicAdditionalLibraries.Add(Lib);
	}
}
