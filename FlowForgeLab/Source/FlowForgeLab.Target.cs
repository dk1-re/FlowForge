using UnrealBuildTool;

public class FlowForgeLabTarget : TargetRules
{
    public FlowForgeLabTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V5;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_6;
        ExtraModuleNames.Add("FlowForgeLab");
    }
}
