using UnrealBuildTool;

public class PuchiKart : ModuleRules
{
    public PuchiKart(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        bUseUnity = false;
        // The TCP simulation runs on the same fixed tick on every peer.
        if (Target.Platform == UnrealTargetPlatform.Win64)
            PublicSystemLibraries.AddRange(new string[] { "ws2_32.lib", "user32.lib", "Xinput9_1_0.lib" });
        PublicDependencyModuleNames.AddRange(new string[] {
            "Core", "CoreUObject", "Engine", "InputCore", "ProceduralMeshComponent", "ImageWrapper", "PhysicsCore"
        });
    }
}
