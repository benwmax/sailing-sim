using UnrealBuildTool;

public class SailingSim : ModuleRules
{
	public SailingSim(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "RenderCore", "InputCore", "EnhancedInput", "SailingPhysics",
			"ProceduralMeshComponent" // SailCloth.h keeps FProcMeshTangent arrays (docs/sail-wrinkles-cost/)
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"RHI", "SailingShaders", "AudioExtensions", "AudioMixer", "Json", "MeshDescription", "StaticMeshDescription", "HairStrandsCore", "Slate", "SlateCore", "ApplicationCore", "PhysicsControl", "PhysicsCore", "AssetRegistry", "ImageWrapper", "HTTP",
			"UMG" // FWidgetRenderer draws the name on the hull into a texture (HullName.cpp)
		});

		// The credits screen reads CREDITS.md at runtime (SailCatalog::Credits): stage the repo's own file into the pak,
		// in every configuration, so it stays the single source.
		RuntimeDependencies.Add("$(ProjectDir)/CREDITS.md", StagedFileType.UFS);
		// The Bahamas' GSHHG shorelines are LGPL data: their notice, both licences and the rebuild instructions ship beside the
		// game as plain files (the credits name them), outside the pak so a player can read them.
		foreach (string Notice in new[] { "GSHHG/LICENSE.TXT", "GSHHG/COPYING.LESSERv3", "GSHHG/COPYINGv3", "bahamas.md" })
			RuntimeDependencies.Add("$(ProjectDir)/docs/world-streaming/" + Notice, StagedFileType.NonUFS);

		// Crash and bug reports (docs/sentry): the Sentry plugin exists for the Mac and Win64 only (SailingSim.uproject).
		bool bSentry = Target.Platform == UnrealTargetPlatform.Mac || Target.Platform == UnrealTargetPlatform.Win64;
		if (bSentry) PrivateDependencyModuleNames.Add("Sentry");
		PrivateDefinitions.Add("WITH_SAILING_SENTRY=" + (bSentry ? "1" : "0"));
	}
}
