using UnrealBuildTool;

public class AboveAmbientEditorTarget : TargetRules
{
	public AboveAmbientEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		// Above Ambient builds with Visual Studio 2026. This PC also has Visual Studio 2022 (for an
		// unrelated UE 5.6 project), so the compiler is pinned here, per project, and not globally.
		// Compiler alone is not enough: UnrealBuildTool also considers VS 2022 toolchains for
		// VisualStudio2026 and ranks MSVC 14.44 above any 14.5x that is not on its preferred list.
		// "Latest" picks the newest installed release toolchain that UnrealBuildTool has not banned.
		WindowsPlatform.Compiler = WindowsCompiler.VisualStudio2026;
		WindowsPlatform.CompilerVersion = "Latest";

		ExtraModuleNames.AddRange(new string[] { "AboveAmbient", "AASim" });
	}
}
