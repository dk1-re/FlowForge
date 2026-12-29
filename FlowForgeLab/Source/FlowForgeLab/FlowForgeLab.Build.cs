using UnrealBuildTool;

public class FlowForgeLab : ModuleRules
{
    public FlowForgeLab(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore" });
        PrivateDependencyModuleNames.AddRange(new[] {
            "FlowForge", "UEFluid2DSample", "ProceduralMeshComponent", "RenderCore", "RHI", "Slate", "SlateCore", "ImageWrapper"
        });
    }
}
