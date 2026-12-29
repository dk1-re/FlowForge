using UnrealBuildTool;

public class FlowForgeLabEditorTarget : TargetRules
{
    public FlowForgeLabEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V5;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_6;
        ExtraModuleNames.Add("FlowForgeLab");
        ExtraModuleNames.Add("FlowTools");
    }
}
