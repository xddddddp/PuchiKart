using UnrealBuildTool;
public class PuchiKartEditorTarget : TargetRules
{
    public PuchiKartEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("PuchiKart");
    }
}
