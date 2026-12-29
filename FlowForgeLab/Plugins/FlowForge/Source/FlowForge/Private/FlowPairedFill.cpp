#include "FlowPairedFill.h"

#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "FlowPassTimer.h"
#include "GlobalShader.h"
#include "PixelShaderUtils.h"
#include "PostProcess/PostProcessInputs.h"
#include "RenderGraphUtils.h"
#include "RHIStaticStates.h"
#include "SceneRendering.h"
#include "SceneViewExtension.h"
#include "ShaderParameterStruct.h"

class FFlowFillPS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowFillPS);
    SHADER_USE_PARAMETER_STRUCT(FFlowFillPS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters,View)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,FillA)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,FillB)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,FillC)
        SHADER_PARAMETER_ARRAY(FVector4f,FillAxis,[2])
        SHADER_PARAMETER_ARRAY(FVector4f,FillEnergy,[2])
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Params)
    {
        return IsFeatureLevelSupported(Params.Platform,ERHIFeatureLevel::SM5) && !IsMobilePlatform(Params.Platform);
    }
};
IMPLEMENT_GLOBAL_SHADER(FFlowFillPS,"/Plugin/FlowForge/Private/PairedFill.usf","ApplyFillPS",SF_Pixel);

namespace
{
    struct FFlowFillLight
    {
        FVector4f Axis,Energy;
        bool Read(const ADirectionalLight* Lamp)
        {
            if(!IsValid(Lamp)) return false;
            const auto* Beam=Cast<UDirectionalLightComponent>(Lamp->GetLightComponent());
            if(!Beam || Beam->CastShadows || Beam->LightFunctionMaterial || Beam->LightSourceSoftAngle!=0.f ||
                Beam->ContactShadowLength!=0.f || Beam->SpecularScale!=1.f || Beam->DiffuseScale!=1.f ||
                Beam->bUseTemperature) return false;
            Axis=FVector4f(FVector3f(-Lamp->GetActorForwardVector()),FMath::Sin(FMath::DegreesToRadians(Beam->LightSourceAngle)*.5f));
            const FLinearColor Hue=Beam->GetLightColor()*Beam->Intensity;
            Energy=FVector4f(Hue.R,Hue.G,Hue.B,0.f);
            return true;
        }
    };

    // Restricted to the opaque stage. This runs before ink and mist, on
    // one view at a time. No references to lamps escape the game thread.
    class FFlowFillView final : public FWorldSceneViewExtension, public IFlowPairedFill
    {
    public:
        FFlowFillView(const FAutoRegister& Reg,UWorld* World,FFlowFillLight A,FFlowFillLight B,bool Profile)
            : FWorldSceneViewExtension(Reg,World),Pair{A,B},bProfile(Profile) {}
        virtual int32 GetPriority() const override { return 40; }
        virtual uint32 Microseconds() const override { return Time.Load(); }
        virtual void SetProfile(bool Enable) override { bProfile.Store(Enable); }
        virtual void SetGain(float Scale) override
        {
            check(IsInGameThread());
            Scale=FMath::Clamp(Scale,0.f,4.f);
            if(Scale!=LastGain)
            {
                LastGain=Scale;
                ENQUEUE_RENDER_COMMAND(FFIlluminationGain)(
                    [Value=Gain,Scale](FRHICommandListImmediate&){ *Value=Scale; });
            }
        }

        virtual void PrePostProcessPass_RenderThread(FRDGBuilder& Graph,const FSceneView& View,
            const FPostProcessingInputs& Inputs) override
        {
            if(!Inputs.SceneTextures || !View.IsPerspectiveProjection() || View.bIsSceneCapture ||
                View.bIsPlanarReflection || View.bIsReflectionCapture || View.GetFeatureLevel()<ERHIFeatureLevel::SM5) return;
            const FIntRect Rect=static_cast<const FViewInfo&>(View).ViewRect;
            const auto& Scene=*Inputs.SceneTextures;
            auto* Color=Scene->SceneColorTexture;
            if(Rect.IsEmpty() || !Color || !Scene->GBufferATexture || !Scene->GBufferBTexture || !Scene->GBufferCTexture) return;
            const auto* Map=GetGlobalShaderMap(View.GetFeatureLevel());
            TShaderMapRef<FFlowFillPS> PS(Map);
            auto* P=Graph.AllocParameters<FFlowFillPS::FParameters>();
            P->View=View.ViewUniformBuffer;
            P->FillA=Scene->GBufferATexture;
            P->FillB=Scene->GBufferBTexture;
            P->FillC=Scene->GBufferCTexture;
            for(int32 I=0;I<2;++I)
            {
                P->FillAxis[I]=Pair[I].Axis;
                P->FillEnergy[I]=Pair[I].Energy*(*Gain);
            }
            P->RenderTargets[0]=FRenderTargetBinding(Color,ERenderTargetLoadAction::ELoad);
            auto* Stamp=Meter.Poll(bProfile.Load(),[this](const FTimer::FRecord& Rec,const uint32* US)
            {
                Time.Store(US[0]);
                UE_LOG(LogTemp,Display,TEXT("FF_FILL,%u,%u"),Rec.Frame,US[0]);
            });
            FTimer::Stamp(Graph,Stamp,0);
            auto* Blend=TStaticBlendState<CW_RGB,BO_Add,BF_One,BF_One>::GetRHI();
            FPixelShaderUtils::AddFullscreenPass(Graph,Map,RDG_EVENT_NAME("FlowForge.PairedFillPS"),PS,P,Rect,Blend);
            FTimer::Stamp(Graph,Stamp,1);
        }
    private:
        using FTimer=FlowForgeTiming::TPassTimer<2>;
        FFlowFillLight Pair[2];
        TSharedPtr<float,ESPMode::ThreadSafe> Gain=MakeShared<float,ESPMode::ThreadSafe>(1.f);
        float LastGain=1.f;
        TAtomic<bool> bProfile;
        TAtomic<uint32> Time{0};
        FTimer Meter;
    };
}

TSharedPtr<IFlowPairedFill> IFlowPairedFill::TryCreate(UWorld* World,
    const ADirectionalLight* First,const ADirectionalLight* Second,bool bProfile)
{
    check(IsInGameThread());
    FFlowFillLight A,B;
    if(!World || !World->IsGameWorld() || World->GetFeatureLevel()<ERHIFeatureLevel::SM5 ||
        IsForwardShadingEnabled(GMaxRHIShaderPlatform) || IsMobilePlatform(GMaxRHIShaderPlatform) ||
        !A.Read(First) || !B.Read(Second)) return {};
    return FSceneViewExtensions::NewExtension<FFlowFillView>(World,A,B,bProfile);
}
