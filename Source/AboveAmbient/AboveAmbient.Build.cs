using UnrealBuildTool;

// Game module. Reads from AASim; AASim never depends on this module.
public class AboveAmbient : ModuleRules
{
	public AboveAmbient(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "EngineSettings", "RHI", "RenderCore", "Json", "Slate", "SlateCore", "AASim" });
	}
}
