using UnrealBuildTool;

// The simulation core. Plain data only: no UObjects, no Actors, no editor dependencies.
// It may depend on Core and nothing else, so it stays testable from the command line.
public class AASim : ModuleRules
{
	public AASim(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core" });
	}
}
