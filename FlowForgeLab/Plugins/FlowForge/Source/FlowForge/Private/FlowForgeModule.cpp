#include "Modules/ModuleManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "ShaderCore.h"
#include "DynamicRHI.h"
#include "RHIStats.h"
#include "HAL/PlatformMemory.h"
#include "FlowPortrait.h"

void UFlowPortraitComponent::ReportDevice()
{
    if(!GDynamicRHI) return;
    FTextureMemoryStats R;
    RHIGetTextureMemoryStats(R);
    const FPlatformMemoryStats P=FPlatformMemory::GetStats();
    UE_LOG(LogTemp,Display,TEXT("FF_DEVICE api=%s textures_stream=%llu textures_other=%llu texture_pool=%lld dedicated=%lld shared=%lld resident=%llu peak_resident=%llu"),
        GDynamicRHI->GetName(),uint64(R.StreamingMemorySize),uint64(R.NonStreamingMemorySize),
        int64(R.TexturePoolSize),int64(R.DedicatedVideoMemory),int64(R.SharedSystemMemory),
        uint64(P.UsedPhysical),uint64(P.PeakUsedPhysical));
}

class FFlowForgeModule final : public IModuleInterface
{
public:
    void StartupModule() override
    {
        const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("FlowForge"));
        check(Plugin.IsValid());
        AddShaderSourceDirectoryMapping(TEXT("/Plugin/FlowForge"),FPaths::Combine(Plugin->GetBaseDir(),TEXT("Shaders")));
    }
    bool SupportsDynamicReloading() override { return false; }
};

IMPLEMENT_MODULE(FFlowForgeModule, FlowForge)
