using UnrealBuildTool;

public class PuchiKart : ModuleRules
{
    public PuchiKart(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        bUseUnity = false;
        if (Target.Platform == UnrealTargetPlatform.Win64)
        {
            RuntimeDependencies.Add("$(ProjectDir)/ThirdParty/SDL3/SDL3.dll", StagedFileType.NonUFS);
            RuntimeDependencies.Add("$(ProjectDir)/ThirdParty/SDL3/LICENSE.txt", StagedFileType.NonUFS);
            PublicSystemLibraries.AddRange(new string[] { "ws2_32.lib", "user32.lib", "Xinput9_1_0.lib" });
        }
        PublicDependencyModuleNames.AddRange(new string[] {
            "Core", "CoreUObject", "Engine", "InputCore", "ProceduralMeshComponent", "ImageWrapper", "PhysicsCore"
        });
    }
}
