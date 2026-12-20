using UnrealBuildTool;

// The simulation core. Plain data only: no UObjects, no Actors, no editor dependencies.
// It may depend on Core and nothing else, so it stays testable from the command line.
public class AASim : ModuleRules
{
	public AASim(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// The sim promises bitwise-repeatable results, and its solver relies on the exact order of
		// its float sums (for example for mirror symmetry). Game targets default to imprecise
		// float semantics on MSVC, which lets the compiler reorder them, so ask for precise here.
		FPSemantics = FPSemanticsMode.Precise;

		PublicDependencyModuleNames.AddRange(new string[] { "Core" });
	}
}
