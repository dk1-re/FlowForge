using UnrealBuildTool;

public class FlowTools : ModuleRules
{
    public FlowTools(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "AssetRegistry", "UnrealEd", "FlowForge", "FlowForgeLab", "ProceduralMeshComponent",
            "MeshDescription", "StaticMeshDescription", "SkeletalMeshDescription", "MeshUtilities", "MeshBuilder", "RenderCore", "RHI", "ImageCore", "ImageWrapper", "AnimationCore"
        });
    }
}
