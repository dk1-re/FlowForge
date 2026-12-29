using UnrealBuildTool;
using System.IO;

public class FlowForge : ModuleRules
{
    public FlowForge(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.AddRange(new[] { "Projects", "Renderer", "RenderCore", "RHI" });
        // FPostProcessingInputs and FViewInfo used by the pre-tonemap hook in 5.6.
        string Renderer = Path.Combine(EngineDirectory, "Source", "Runtime", "Renderer");
        PrivateIncludePaths.Add(Path.Combine(Renderer, "Private"));
        PrivateIncludePaths.Add(Path.Combine(Renderer, "Internal"));
    }
}
