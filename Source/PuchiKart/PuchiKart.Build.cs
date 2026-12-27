using UnrealBuildTool;

public class PuchiKart : ModuleRules
{
    public PuchiKart(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        bUseUnity = false;
        PublicDependencyModuleNames.AddRange(new string[] {
            "Core", "CoreUObject", "Engine", "InputCore", "ProceduralMeshComponent", "ImageWrapper", "PhysicsCore"
        });
    }
}
