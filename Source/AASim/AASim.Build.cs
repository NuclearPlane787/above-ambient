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

		// The source files have helpers of the same names, each in a namespace of its own. Without this
		// the engine would compile several files as one as soon as the module has 32 of them.
		bUseUnity = false;

		PublicDependencyModuleNames.AddRange(new string[] { "Core" });
	}
}
