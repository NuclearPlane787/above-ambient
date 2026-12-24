using UnrealBuildTool;

// Game module. Reads from AASim; AASim never depends on this module.
public class AboveAmbient : ModuleRules
{
	public AboveAmbient(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "EngineSettings", "RHI", "RenderCore", "PhysicsCore", "Chaos", "Json", "Slate", "SlateCore", "AASim" });
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("MeshDescription");  // a test reads the machines' meshes as they were modelled
		}
	}
}
