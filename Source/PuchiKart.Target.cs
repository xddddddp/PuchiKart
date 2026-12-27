using UnrealBuildTool;
public class PuchiKartTarget : TargetRules
{
    public PuchiKartTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("PuchiKart");
    }
}
