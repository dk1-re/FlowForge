#include "FlowLantern.h"
#include "FlowForgeView.h"
#include "CommonRenderResources.h"
#include "DataDrivenShaderPlatformInfo.h"
#include "GlobalShader.h"
#include "PipelineStateCache.h"
#include "PixelShaderUtils.h"
#include "PostProcess/PostProcessInputs.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"
#include "RenderGraphUtils.h"
#include "RenderResource.h"
#include "RHIStaticStates.h"
#include "SceneRendering.h"
#include "ShaderParameterStruct.h"
#include "ShaderParameterUtils.h"
#include "TextureResource.h"

DECLARE_GPU_STAT_NAMED(FlowLights,TEXT("FlowForge.Lights"));

class FFlowBeamVS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowBeamVS);
    SHADER_USE_PARAMETER_STRUCT(FFlowBeamVS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(FMatrix44f,BlockTransform)
        SHADER_PARAMETER(FVector4f,BeamCenter)
        SHADER_PARAMETER(FVector4f,BeamRight)
        SHADER_PARAMETER(FVector4f,BeamUp)
        SHADER_PARAMETER(FVector4f,BeamForward)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>,BeamVertices)
        RDG_BUFFER_ACCESS(IndexBuffer,ERHIAccess::VertexOrIndexBuffer)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5) && !IsMobilePlatform(P.Platform);
    }
};
class FFlowBeamPS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowBeamPS);
    SHADER_USE_PARAMETER_STRUCT(FFlowBeamPS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    { return FFlowBeamVS::ShouldCompilePermutation(P); }
};
class FFlowBeamTestPS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowBeamTestPS);
    SHADER_USE_PARAMETER_STRUCT(FFlowBeamTestPS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,BeamSource)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    { return FFlowBeamVS::ShouldCompilePermutation(P); }
};
IMPLEMENT_GLOBAL_SHADER(FFlowBeamVS,"/Plugin/FlowForge/Private/Lantern.usf","BeamVS",SF_Vertex);
IMPLEMENT_GLOBAL_SHADER(FFlowBeamPS,"/Plugin/FlowForge/Private/Lantern.usf","BeamPS",SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FFlowBeamTestPS,"/Plugin/FlowForge/Private/Lantern.usf","BeamTestPS",SF_Pixel);

class FFlowBeamReceiverPS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowBeamReceiverPS);
    SHADER_USE_PARAMETER_STRUCT(FFlowBeamReceiverPS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(FMatrix44f,BeamToWorld)
        SHADER_PARAMETER(FIntPoint,AuditMin)
        SHADER_PARAMETER(FIntPoint,AuditSize)
        SHADER_PARAMETER(FVector3f,ScreenKey)
        SHADER_PARAMETER(FVector3f,ScreenCenter)
        SHADER_PARAMETER(FVector3f,ScreenPlate)
        SHADER_PARAMETER(float,InvExposure)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,BeamSource)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float>,AuditDepth)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float>,AuditCustom)
        SHADER_PARAMETER_RDG_TEXTURE_SRV(Texture2D<uint2>,AuditIDs)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,AuditColor)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    { return FFlowBeamVS::ShouldCompilePermutation(P); }
};
class FFlowBeamAtlasPS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowBeamAtlasPS);
    SHADER_USE_PARAMETER_STRUCT(FFlowBeamAtlasPS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(FIntPoint,AuditMin)
        SHADER_PARAMETER(FIntPoint,AuditSize)
        SHADER_PARAMETER(FIntPoint,AuditAtlasSize)
        SHADER_PARAMETER(float,InvExposure)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,BeamSource)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    { return FFlowBeamVS::ShouldCompilePermutation(P); }
};
IMPLEMENT_GLOBAL_SHADER(FFlowBeamReceiverPS,"/Plugin/FlowForge/Private/Lantern.usf","BeamReceiverPS",SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FFlowBeamAtlasPS,"/Plugin/FlowForge/Private/Lantern.usf","BeamAtlasPS",SF_Pixel);

class FFlowLampSkinCS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowLampSkinCS);
    SHADER_USE_PARAMETER_STRUCT(FFlowLampSkinCS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint4>,LampSkin)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>,LampPalette)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>,LampWorld)
        SHADER_PARAMETER(uint32,LampCountVS)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    { return FFlowBeamVS::ShouldCompilePermutation(P); }
};
class FFlowBeamHeaderPS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowBeamHeaderPS);
    SHADER_USE_PARAMETER_STRUCT(FFlowBeamHeaderPS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>,HeaderValues)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    { return FFlowBeamVS::ShouldCompilePermutation(P); }
};
class FFlowBeamFloorPS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowBeamFloorPS);
    SHADER_USE_PARAMETER_STRUCT(FFlowBeamFloorPS,FGlobalShader);
    class FListed : SHADER_PERMUTATION_BOOL("FF_SCREEN_LIST");
    class FIsolate : SHADER_PERMUTATION_BOOL("FF_ISOLATE");
    using FPermutationDomain=TShaderPermutationDomain<FListed,FIsolate>;
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters,View)
        SHADER_PARAMETER(FVector4f,FloorOwners)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float>,FloorCustom)
        SHADER_PARAMETER_RDG_TEXTURE_SRV(Texture2D<uint2>,FloorIDs)
        SHADER_PARAMETER(FMatrix44f,FloorToWorld)
        SHADER_PARAMETER(FVector3f,FloorEye)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint2>,FloorTiles)
        SHADER_PARAMETER(FIntPoint,FloorGrid)
        SHADER_PARAMETER(uint32,FloorMask)
        SHADER_PARAMETER(int32,FloorDebug)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,FloorAtlas)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,FloorTable)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float>,FloorDepth)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,FloorA)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,FloorB)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,FloorC)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    { return FFlowBeamVS::ShouldCompilePermutation(P); }
};
class FFlowBeamCoveragePS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowBeamCoveragePS);
    SHADER_USE_PARAMETER_STRUCT(FFlowBeamCoveragePS,FGlobalShader);
    class FListed : SHADER_PERMUTATION_BOOL("FF_SCREEN_LIST");
    using FPermutationDomain=TShaderPermutationDomain<FListed>;
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters,View)
        SHADER_PARAMETER(FMatrix44f,FloorToWorld)
        SHADER_PARAMETER(FVector3f,FloorEye)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint2>,FloorTiles)
        SHADER_PARAMETER(FIntPoint,FloorGrid)
        SHADER_PARAMETER(uint32,FloorMask)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,FloorTable)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float>,FloorDepth)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    { return FFlowBeamVS::ShouldCompilePermutation(P); }
};
IMPLEMENT_GLOBAL_SHADER(FFlowBeamCoveragePS,"/Plugin/FlowForge/Private/LanternFloor.usf","BeamCoveragePS",SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FFlowLampSkinCS,"/Plugin/FlowForge/Private/Lantern.usf","BeamSkinCS",SF_Compute);
IMPLEMENT_GLOBAL_SHADER(FFlowBeamHeaderPS,"/Plugin/FlowForge/Private/Lantern.usf","BeamHeaderPS",SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FFlowBeamFloorPS,"/Plugin/FlowForge/Private/LanternFloor.usf","BeamFloorPS",SF_Pixel);

namespace Portrait
{
    // Optional proof path only. An empty visible ID alone cannot distinguish
    // an occluded actor from one outside the camera. Test *all* current
    // vertices against each clip half-space, including the off-screen ones.
    // Negative maximum for a plane => the entire triangle set is outside.
    static void FrustumProof(const FSceneView& View,const FPacket& Packet)
    {
        const auto& Rig=Packet.Lights;
        const auto VP=FMatrix44f(View.ViewMatrices.GetViewProjectionMatrix());
        const int32 Eye=View.Family->Views.IndexOfByKey(&View);
        uint32 Away=0;
        for(int32 I=0;I<Rig.Lamps.Num();++I)
        {
            const auto P=VP.TransformFVector4(FVector4f(FVector3f(Rig.Lamps[I].Position),1.f));
            if(P.W<FMath::Abs(P.X) || P.W<FMath::Abs(P.Y) || P.Z<0.f || P.Z>P.W) Away|=1u<<I;
        }
        for(const auto& P:Packet.Pose)
        {
            if(!P.Active()) continue;
            float Maxima[6];
            for(float& X:Maxima) X=-FLT_MAX;
            const auto& Vertices=P.Mesh->Points;
            for(int32 Base=0;Base<Vertices.Num();Base+=8)
            {
                const uint32* Data=Vertices.GetData()+Base;
                FVector3f Local;
                FMemory::Memcpy(&Local,Data,3*sizeof(float));
                FVector3f World=FVector3f::ZeroVector;
                float Total=0;
                for(int32 K=0;K<4;++K)
                {
                    const uint32 J=(Data[3+K/2]>>(16*(K%2)))&65535u;
                    const float Weight=float((Data[5+K/2]>>(16*(K%2)))&65535u);
                    if(!Weight) continue;
                    Total+=Weight;
                    for(int32 D=0;D<3;++D)
                    {
                        const FVector4f& R=P.Rows[J*3+D];
                        World[D]+=Weight*(Local.X*R.X+Local.Y*R.Y+Local.Z*R.Z+R.W);
                    }
                }
                const FVector4f Q=VP.TransformFVector4(FVector4f(World/FMath::Max(1.f,Total),1.f));
                const float Test[]={Q.W+Q.X,Q.W-Q.X,Q.W+Q.Y,Q.W-Q.Y,Q.Z,Q.W-Q.Z};
                for(int32 J=0;J<6;++J) Maxima[J]=FMath::Max(Maxima[J],Test[J]);
            }
            int32 Outside=0;
            // Ignore roundoff near a homogeneous plane.
            for(int32 J=0;J<6;++J) if(Maxima[J]<-.01f) Outside|=1<<J;
            UE_LOG(LogTemp,Display,TEXT("FF_CLIP,%d,%d,%d,%d,%d,%u,%u,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f"),
                Rig.Step,Eye,int32(P.EyeId.W),Vertices.Num()/8,Outside,Away,P.CandidateMask,
                Maxima[0],Maxima[1],Maxima[2],Maxima[3],Maxima[4],Maxima[5]);
        }
    }
    void FBeamWork::Surface(FRDGBuilder& Graph,const FSceneView& View,const FPostProcessingInputs& Inputs,const FPacket& Packet,FGauge& Gauge)
    {
        if(!Inputs.SceneTextures || !View.State || !View.IsPerspectiveProjection() || View.bIsSceneCapture ||
            View.bIsPlanarReflection || View.bIsReflectionCapture) return;
        const auto* Live=FFlowLightGraph::Find(Graph,View.Family);
        if(!Live) return;
        const auto& Scene=*Inputs.SceneTextures;
        const auto& Info=static_cast<const FViewInfo&>(View);
        const FIntRect Rect=Info.ViewRect;
        auto* Color=Scene->SceneColorTexture;
        if(Rect.IsEmpty() || !Color || !Scene->SceneDepthTexture || Color->Desc.NumSamples>1) return;
        const auto* Map=GetGlobalShaderMap(View.GetFeatureLevel());
        if(!Packet.Lights.Audit.IsEmpty()) FrustumProof(View,Packet);
        const int32 Debug=int32(Live->Plate.Z);
        if(Live->Table && (Live->Mask || Debug>=4) && Scene->GBufferATexture && Scene->GBufferBTexture &&
            Scene->GBufferCTexture && (Packet.Lights.bOnGround || Packet.Lights.bOnFog || Debug>=4))
        {
            RDG_EVENT_SCOPE(Graph,"FlowForge.Illumination");
            auto* Clock=Meter.Poll(Packet.bProfile,[&Gauge](const FPost::FRecord& Rec,const uint32* US)
            {
                Gauge.ListUS.Store(US[0]); Gauge.DirectUS.Store(US[1]);
                UE_LOG(LogTemp,Display,TEXT("FF_LAMPS,%u,%d,%u,%u,%d"),Rec.Frame,Rec.Step,US[0],US[1],Rec.Tag);
            });
            if(Clock) { Clock->Step=Packet.Lights.Lamps.Num(); Clock->Tag=Debug; }
            FPost::Stamp(Graph,Clock,0);
            const double Begin=Packet.bProfile?FPlatformTime::Seconds():0.;
            const FFlowLampGrid Grid=AssignLamps(Graph,View,Scene->SceneDepthTexture,*Live,Packet);
            auto* Board=Graph.Blackboard.GetMutable<FFlowLightGraph>();
            Board->Grids.Add(&View,Grid);
            Gauge.ListMode.Store(Grid.Active() && !Grid.bVolume?5:Grid.Path);
            if(Packet.bProfile)
            {
                const double US=(FPlatformTime::Seconds()-Begin)*1.e6;
                UE_LOG(LogTemp,Display,TEXT("FF_LIST,%u,%d,%d,%d,%d,%.2f,%d"),GFrameNumberRenderThread,
                    Grid.Path,Grid.Side,Grid.Cells.X,Grid.Cells.Y,US,int32(Grid.Active() && Grid.bVolume && !Live->Medium));
            }
            FFlowBeamFloorPS::FPermutationDomain Perm;
            Perm.Set<FFlowBeamFloorPS::FListed>(Grid.Active());
            const bool bIsolate=(Debug==4 || Debug==5) && Scene->CustomDepthTexture && Scene->CustomStencilTexture;
            Perm.Set<FFlowBeamFloorPS::FIsolate>(bIsolate);
            TShaderMapRef<FFlowBeamFloorPS> PS(Map,Perm);
            auto* P=Graph.AllocParameters<FFlowBeamFloorPS::FParameters>();
            P->View=View.ViewUniformBuffer;
            P->FloorToWorld=FMatrix44f(View.ViewMatrices.GetInvViewProjectionMatrix());
            P->FloorEye=FVector3f(View.ViewMatrices.GetViewOrigin());
            P->FloorMask=(Packet.Lights.bOnGround || Debug>=6)?Live->Mask:0u;
            P->FloorDebug=Debug;
            P->FloorOwners=FVector4f(0,0,0,0);
            if(bIsolate)
            {
                for(int32 J=0;J<Capacity;++J)
                    if(Packet.Pose[J].Active() && Packet.Lights.bOnPeople)
                        P->FloorOwners[J]=Packet.Pose[J].EyeId.W;
                P->FloorCustom=Scene->CustomDepthTexture;
                P->FloorIDs=Scene->CustomStencilTexture;
            }
            P->FloorTiles=Grid.Buffer;
            P->FloorGrid=FIntPoint(Grid.Side,Grid.Cells.X);
            P->FloorAtlas=Live->Atlas; P->FloorTable=Live->Table;
            P->FloorDepth=Scene->SceneDepthTexture;
            P->FloorA=Scene->GBufferATexture; P->FloorB=Scene->GBufferBTexture; P->FloorC=Scene->GBufferCTexture;
            P->RenderTargets[0]=FRenderTargetBinding(Color,ERenderTargetLoadAction::ELoad);
            FPost::Stamp(Graph,Clock,1);
            auto* Add=TStaticBlendState<CW_RGB,BO_Add,BF_One,BF_One>::GetRHI();
            auto* Separate=TStaticBlendState<CW_RGB,BO_Add,BF_One,BF_SourceAlpha>::GetRHI();
            FPixelShaderUtils::AddFullscreenPass(Graph,Map,RDG_EVENT_NAME("Lantern.LocalDirect %d",Packet.Lights.Lamps.Num()),
                PS,P,Rect,Debug>=4 && Debug<=8?Separate:Add);
            FPost::Stamp(Graph,Clock,2);
            if(!Packet.Lights.Dump.IsEmpty())
            {
                FFlowBeamCoveragePS::FPermutationDomain Coverage;
                Coverage.Set<FFlowBeamCoveragePS::FListed>(Grid.Active());
                TShaderMapRef<FFlowBeamCoveragePS> Check(Map,Coverage);
                auto* Data=Graph.CreateTexture(FRDGTextureDesc::Create2D(Rect.Size(),PF_FloatRGBA,
                    FClearValueBinding::Transparent,TexCreate_ShaderResource|TexCreate_RenderTargetable),TEXT("Lantern.Counts"));
                auto* Test=Graph.AllocParameters<FFlowBeamCoveragePS::FParameters>();
                Test->View=View.ViewUniformBuffer;
                Test->FloorToWorld=FMatrix44f(View.ViewMatrices.GetInvViewProjectionMatrix());
                Test->FloorEye=FVector3f(View.ViewMatrices.GetViewOrigin());
                Test->FloorMask=Live->Mask;
                Test->FloorTiles=Grid.Buffer;
                Test->FloorGrid=FIntPoint(Grid.Side,Grid.Cells.X);
                Test->FloorTable=Live->Table;
                Test->FloorDepth=Scene->SceneDepthTexture;
                Test->RenderTargets[0]=FRenderTargetBinding(Data,ERenderTargetLoadAction::ENoAction);
                FPixelShaderUtils::AddFullscreenPass(Graph,Map,RDG_EVENT_NAME("Lantern.CoverageCheck"),Check,Test,
                    FIntRect(FIntPoint::ZeroValue,Rect.Size()));
                int32 Which=View.Family->Views.IndexOfByKey(&View);
                FlowForge::DumpRGBA(Graph,Data,Packet.Lights.Dump+FString::Printf(TEXT("-Counts%d.f16"),Which));
            }
        }
        for(int32 Pass=0;Pass<2;++Pass)
        {
            const bool bAudit=Pass==1;
            if(!Scene->CustomDepthTexture || !Scene->CustomStencilTexture) break;
            if(bAudit?Packet.Lights.Audit.IsEmpty():(!Packet.Lights.Dump.Len() || View.Family->Views.Num()!=1)) continue;
            auto* Out=Graph.CreateTexture(FRDGTextureDesc::Create2D(Rect.Size(),PF_FloatRGBA,
                FClearValueBinding::Transparent,TexCreate_ShaderResource|TexCreate_RenderTargetable),TEXT("Lantern.Receivers"));
            TShaderMapRef<FFlowBeamReceiverPS> PS(Map);
            auto* P=Graph.AllocParameters<FFlowBeamReceiverPS::FParameters>();
            P->BeamToWorld=FMatrix44f(View.ViewMatrices.GetInvViewProjectionMatrix());
            P->AuditMin=Rect.Min; P->AuditSize=Rect.Size();
            P->ScreenCenter=Live->Center; P->ScreenKey=Live->Key; P->ScreenPlate=Live->Plate;
            if(bAudit) P->ScreenPlate.Z=-1.f;
            P->InvExposure=1.f/FMath::Max(Info.PreExposure,.0001f);
            P->BeamSource=Live->Atlas; P->AuditIDs=Scene->CustomStencilTexture;
            P->AuditDepth=Scene->SceneDepthTexture; P->AuditCustom=Scene->CustomDepthTexture;
            P->AuditColor=Color;
            P->RenderTargets[0]=FRenderTargetBinding(Out,ERenderTargetLoadAction::ENoAction);
            FPixelShaderUtils::AddFullscreenPass(Graph,Map,RDG_EVENT_NAME("Lantern.CrossCheck"),PS,P,
                FIntRect(FIntPoint::ZeroValue,Rect.Size()));
            const int32 Which=View.Family->Views.IndexOfByKey(&View);
            const FString Path=bAudit ? Packet.Lights.Audit+FString::Printf(TEXT("-Opaque%d.f16"),Which) :
                Packet.Lights.Dump+TEXT("-People.f16");
            FlowForge::DumpRGBA(Graph,Out,Path);
        }
        if(Live->Plate.Z==2.f)
        {
            TShaderMapRef<FFlowBeamAtlasPS> PS(Map);
            auto* P=Graph.AllocParameters<FFlowBeamAtlasPS::FParameters>();
            P->AuditMin=Rect.Min; P->AuditSize=Rect.Size();
            P->AuditAtlasSize=Live->Atlas->Desc.Extent;
            P->InvExposure=1.f/FMath::Max(Info.PreExposure,.0001f);
            P->BeamSource=Live->Atlas;
            P->RenderTargets[0]=FRenderTargetBinding(Color,ERenderTargetLoadAction::ELoad);
            FPixelShaderUtils::AddFullscreenPass(Graph,Map,RDG_EVENT_NAME("Lantern.AtlasPreview"),PS,P,Rect);
        }
    }
    struct FBeamDraw
    {
        FRDGBufferSRVRef Points;
        FRDGBufferRef Index;
        FMatrix44f Transform;
        uint32 Count,Triangles;
    };
    struct FProjection
    {
        FVector4f Center,Right,Up,Forward;
        FIntRect Tile;
    };
    static void WriteBeam(FRDGBuilder& Graph,const FGlobalShaderMap* Map,FRDGTextureRef Atlas,
        const FProjection& Lens,const FBeamDraw& Geo,int32 ID)
    {
        TShaderMapRef<FFlowBeamVS> VS(Map);
        TShaderMapRef<FFlowBeamPS> PS(Map);
        auto* P=Graph.AllocParameters<FFlowBeamVS::FParameters>();
        P->BlockTransform=Geo.Transform;
        P->BeamCenter=Lens.Center; P->BeamRight=Lens.Right; P->BeamUp=Lens.Up; P->BeamForward=Lens.Forward;
        P->BeamVertices=Geo.Points;
        P->IndexBuffer=Geo.Index;
        P->RenderTargets[0]=FRenderTargetBinding(Atlas,ERenderTargetLoadAction::ELoad);
        Graph.AddPass(RDG_EVENT_NAME("Lantern.Depth ID%d %d triangles",ID,Geo.Triangles),P,ERDGPassFlags::Raster,
            [P,VS,PS,R=Lens.Tile,Vertices=Geo.Count,Tris=Geo.Triangles](FRHICommandList& Cmd)
            {
                Cmd.SetViewport(R.Min.X,R.Min.Y,0,R.Max.X,R.Max.Y,1);
                FGraphicsPipelineStateInitializer Init;
                Cmd.ApplyCachedRenderTargets(Init);
                Init.BlendState=TStaticBlendState<CW_RED,BO_Max,BF_One,BF_One>::GetRHI();
                Init.RasterizerState=TStaticRasterizerState<FM_Solid,CM_None>::GetRHI();
                Init.DepthStencilState=TStaticDepthStencilState<false,CF_Always>::GetRHI();
                Init.BoundShaderState.VertexDeclarationRHI=GEmptyVertexDeclaration.VertexDeclarationRHI;
                Init.BoundShaderState.VertexShaderRHI=VS.GetVertexShader();
                Init.BoundShaderState.PixelShaderRHI=PS.GetPixelShader();
                Init.PrimitiveType=PT_TriangleList;
                SetGraphicsPipelineState(Cmd,Init,0);
                SetShaderParameters(Cmd,VS,VS.GetVertexShader(),*P);
                Cmd.DrawIndexedPrimitive(P->IndexBuffer->GetRHI(),0,0,Vertices,0,Tris,1);
            });
    }

    static FRDGBufferRef BeamIndex(FRDGBuilder& Graph,TRefCountPtr<FRDGPooledBuffer>& Pool,const TArray<uint32>& Data)
    {
        if(Pool) return Graph.RegisterExternalBuffer(Pool,TEXT("Lantern.Indices"));
        auto Desc=FRDGBufferDesc::CreateBufferDesc(4,Data.Num());
        Desc.Usage=EBufferUsageFlags::Static|EBufferUsageFlags::IndexBuffer;
        auto* B=Graph.CreateBuffer(Desc,TEXT("Lantern.Indices"));
        Graph.QueueBufferUpload(B,Data.GetData(),uint64(Data.Num())*4);
        Pool=Graph.ConvertToExternalBuffer(B);
        return B;
    }
    static FBeamDraw BeamRigid(FRDGBuilder& Graph,FFixedGPU& Slot)
    {
        const auto& Mesh=*Slot.Source;
        if(!Slot.VB)
        {
            auto* B=CreateStructuredBuffer(Graph,TEXT("Lantern.Position"),16,Mesh.Vertices.Num(),
                Mesh.Vertices.GetData(),uint64(Mesh.Vertices.Num())*16);
            Slot.VB=Graph.ConvertToExternalBuffer(B);
        }
        return {Graph.CreateSRV(Graph.RegisterExternalBuffer(Slot.VB,TEXT("Lantern.Position"))),
            BeamIndex(Graph,Slot.IB,Mesh.Indices),Slot.LocalToWorld,uint32(Mesh.Vertices.Num()),uint32(Mesh.Indices.Num()/3)};
    }

    // One world palette evaluation per active caster and family, independent
    // of the number of lights and of the camera frustum. No readback in play.
    static FBeamDraw BeamWorld(FRDGBuilder& Graph,const FGlobalShaderMap* Map,FEmitterGPU& GPU,const FPose& Pose)
    {
        if(GPU.Source!=Pose.Mesh) { GPU=FEmitterGPU(); GPU.Source=Pose.Mesh; }
        const auto& Model=*Pose.Mesh;
        const uint32 Count=Model.Points.Num()/8;
        if(!GPU.Bind)
        {
            auto* B=CreateStructuredBuffer(Graph,TEXT("Lantern.Bind"),16,Count*2,Model.Points.GetData(),uint64(Count)*32);
            GPU.Bind=Graph.ConvertToExternalBuffer(B);
        }
        auto* Rows=CreateStructuredBuffer(Graph,TEXT("Lantern.Palette"),16,Pose.Rows.Num(),
            Pose.Rows.GetData(),uint64(Pose.Rows.Num())*16);
        auto* World=Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(16,Count),TEXT("Lantern.World"));
        TShaderMapRef<FFlowLampSkinCS> CS(Map);
        auto* P=Graph.AllocParameters<FFlowLampSkinCS::FParameters>();
        P->LampSkin=Graph.CreateSRV(Graph.RegisterExternalBuffer(GPU.Bind,TEXT("Lantern.Bind")));
        P->LampPalette=Graph.CreateSRV(Rows);
        P->LampWorld=Graph.CreateUAV(World);
        P->LampCountVS=Count;
        FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("Lantern.Skin %d verts",Count),CS,P,FIntVector((Count+63)/64,1,1));
        return {Graph.CreateSRV(World),BeamIndex(Graph,GPU.Index,Model.Indices),FMatrix44f::Identity,
            Count,uint32(Model.Indices.Num()/3)};
    }

    static void WriteHeader(FRDGBuilder& Graph,const FGlobalShaderMap* Map,FRDGTextureRef Table,
        const FLighting& Rig,const FVector4f* Address)
    {
        FVector4f Data[LampWidth*MaxLamps];
        for(auto& V:Data) V=FVector4f(0,0,0,0);
        for(int32 I=0;I<Rig.Lamps.Num();++I)
        {
            const auto& L=Rig.Lamps[I];
            FVector4f* R=Data+I*LampWidth;
            R[0]=L.Position; R[1]=L.Forward; R[2]=L.Right; R[3]=L.Up; R[4]=L.Flux; R[5]=Address[I];
        }
        TShaderMapRef<FFlowBeamHeaderPS> PS(Map);
        auto* P=Graph.AllocParameters<FFlowBeamHeaderPS::FParameters>();
        P->HeaderValues=Graph.CreateSRV(CreateStructuredBuffer(Graph,TEXT("Lantern.Data"),16,LampWidth*MaxLamps,Data,sizeof(Data)));
        P->RenderTargets[0]=FRenderTargetBinding(Table,ERenderTargetLoadAction::ENoAction);
        FPixelShaderUtils::AddFullscreenPass(Graph,Map,RDG_EVENT_NAME("Lantern.Bind %d lights",Rig.Lamps.Num()),PS,P,
            FIntRect(0,0,LampWidth,MaxLamps));
    }

    static void BeamProof(FRDGBuilder& Graph,const FGlobalShaderMap* Map,FRDGTextureRef Atlas,const FString& Stem)
    {
        if(Stem.IsEmpty()) return;
        auto* Layers=Graph.CreateTexture(FRDGTextureDesc::Create2D(Atlas->Desc.Extent,PF_FloatRGBA,
            FClearValueBinding::Transparent,TexCreate_ShaderResource|TexCreate_RenderTargetable),TEXT("Lantern.Proof"));
        TShaderMapRef<FFlowBeamTestPS> PS(Map);
        auto* P=Graph.AllocParameters<FFlowBeamTestPS::FParameters>();
        P->BeamSource=Atlas;
        P->RenderTargets[0]=FRenderTargetBinding(Layers,ERenderTargetLoadAction::ENoAction);
        FPixelShaderUtils::AddFullscreenPass(Graph,Map,RDG_EVENT_NAME("Lantern.CaptureAtlas"),PS,P,
            FIntRect(FIntPoint::ZeroValue,Atlas->Desc.Extent));
        FlowForge::DumpRGBA(Graph,Layers,Stem+TEXT("-Map.f16"));
    }

    void FBeamWork::Reset()
    {
        Rigid.Reset();
        for(auto& Item:People) Item=FEmitterGPU();
        PrevMap=nullptr;
        PrevKeySide=PrevTile=PrevColumns=PrevCount=0;
        Planner=FShadowPlanner();
    }
    void FBeamWork::Project(FRDGBuilder& Graph,FSceneViewFamily& Family,const FPacket& Packet,FGauge& Gauge)
    {
        if(Family.Views.IsEmpty()) return;
        const FSceneView& View=*Family.Views[0];
        if(!View.State || View.bIsSceneCapture || View.bIsPlanarReflection || View.bIsReflectionCapture ||
            View.GetFeatureLevel()<ERHIFeatureLevel::SM5 || IsMobilePlatform(View.GetShaderPlatform())) return;
        const auto& Rig=Packet.Lights;
        auto* Texture=Rig.Atlas?Rig.Atlas->GetRenderTargetTexture().GetReference():nullptr;
        if(!Texture || !Rig.Enabled()) { Reset(); return; }
        auto* Board=Graph.Blackboard.GetMutable<FFlowLightGraph>();
        if(!Board) Board=&Graph.Blackboard.Create<FFlowLightGraph>();
        if(Board->Families.Contains(&Family)) return;
        auto& Signal=Board->Families.Add(&Family);
        RDG_EVENT_SCOPE(Graph,"FlowForge.Lantern");
        RDG_GPU_STAT_SCOPE(Graph,FlowLights);
        const auto* Map=GetGlobalShaderMap(View.GetFeatureLevel());
        auto* Atlas=RegisterExternalTexture(Graph,Texture,TEXT("Lantern.Depth"));
        Signal.Atlas=Atlas; Signal.Audit=Rig.Audit; Signal.Center=Rig.Center; Signal.Key=Packet.L; Signal.Plate=Rig.Plate;
        if(Rig.Header)
        {
            auto* HeaderTexture=Rig.Header->GetRenderTargetTexture().GetReference();
            if(HeaderTexture)
            {
                Signal.Table=RegisterExternalTexture(Graph,HeaderTexture,TEXT("Lantern.LampTable"));
                Signal.Mask=Rig.EnabledMask;
                Signal.bFog=Rig.bOnFog;
                Signal.bPrimeFog=Rig.bPrimeFog;
                Signal.Medium=Rig.Medium;
            }
        }
        const bool bReplaced=PrevMap!=Texture || PrevKeySide!=int32(Rig.Plate.X) ||
            PrevColumns!=Rig.Columns || PrevTile!=Rig.Tile || PrevCount!=Rig.Lamps.Num();
        PrevKeySide=int32(Rig.Plate.X); PrevTile=Rig.Tile; PrevColumns=Rig.Columns; PrevCount=Rig.Lamps.Num();
        bool bChange=bReplaced || Rigid.Num()!=Rig.Geometry.Num();
        Rigid.SetNum(Rig.Geometry.Num());
        for(int32 I=0;I<Rigid.Num();++I)
        {
            auto& GPU=Rigid[I]; const auto& Block=Rig.Geometry[I];
            if(GPU.Source!=Block.Source)
            {
                bChange=true;
                GPU=FFixedGPU(); GPU.Source=Block.Source;
            }
            if(GPU.LocalToWorld!=Block.LocalToWorld || GPU.bKey!=Block.bKey || GPU.bSpots!=Block.bSpots) bChange=true;
            GPU.LocalToWorld=Block.LocalToWorld; GPU.bKey=Block.bKey; GPU.bSpots=Block.bSpots;
        }
        const bool bUpdate=Rig.Plate.X>0.f && (bChange || PrevCenter!=Rig.Center ||
            PrevSize!=Rig.Plate.Y || PrevKey!=Packet.L || !Packet.bCache);
        const double Start=Packet.bProfile?FPlatformTime::Seconds():0.;
        const uint32 Prior=Planner.Last.Active;
        const FDecision Plan=Planner.Choose(Packet,Family,bChange);
        const uint32 Retired=Prior&~Plan.Active;
        const uint32 Update=Plan.Draw;
        if(Packet.bProfile || !Rig.Audit.IsEmpty())
        {
            const double Cost=Packet.bProfile?(FPlatformTime::Seconds()-Start)*1.e6:0.;
            UE_LOG(LogTemp,Display,TEXT("FF_CHOICE,%u,%d,%d,%d,%u,%u,%u,%u,%u,%u,%u,%u,%d,%.2f,%u,%u"),
                GFrameNumberRenderThread,Rig.Step,Rig.Policy,Rig.Limit,Plan.Active,Plan.Draw,Plan.Hero,
                Plan.Low,Plan.Repair,Plan.Reuse,Plan.Dirty,Plan.Caster,Plan.Primary,Cost,Plan.Keep,Retired);
        }
        const uint32 Serial=Gauge.Stamp.Load();
        Gauge.Stamp.Store(Serial+1);
        Gauge.Active.Store(Plan.Active); Gauge.Full.Store(Plan.Hero); Gauge.Reuse.Store(Plan.Reuse);
        Gauge.Low.Store(Plan.Low); Gauge.Draw.Store(Plan.Draw);
        Gauge.Stamp.Store(Serial+2);
        if(!Signal.Mask)
        {
            Gauge.DirectUS=0; Gauge.ListUS=0; Gauge.ListMode=0;
        }
        auto* Stamp=Timer.Poll(Packet.bProfile,[&Gauge](const FTimer::FRecord& Rec,const uint32* V)
        {
            Gauge.KeyUS.Store(V[0]); Gauge.ProjectUS.Store(V[1]+V[2]);
            UE_LOG(LogTemp,Display,TEXT("FF_BEAMS,%u,%d,%d,%d,%u,%u,%u,%u,%d,%d,%d"),
                Rec.Frame,Rec.Step,Rec.Extent.X,Rec.Tag,V[0],V[1],V[2],V[3],Rec.Grid.X,Rec.Grid.Y,Rec.Extent.Y);
        });
        if(Stamp) { Stamp->Step=Packet.Stage; Stamp->Extent=Atlas->Desc.Extent; Stamp->Tag=int32(bUpdate); }
        FTimer::Stamp(Graph,Stamp,0);
        if(bReplaced) AddClearRenderTargetPass(Graph,Atlas,FLinearColor::Transparent);
        if(bUpdate)
        {
            FVector3f Key=Packet.L;
            const FVector3f Z=FMath::Abs(Key.Z)>.99f?FVector3f(0,1,0):FVector3f(0,0,1);
            const FVector3f X=(Z^Key).GetSafeNormal();
            const int32 N=int32(Rig.Plate.X);
            const FProjection Lens{FVector4f(Rig.Center,1.f/Rig.Plate.Y),FVector4f(X,0),
                FVector4f(Key^X,0),FVector4f(Key,0),FIntRect(0,0,N,N)};
            if(!bReplaced) AddClearRenderTargetPass(Graph,Atlas,FLinearColor::Transparent,Lens.Tile);
            for(auto& Item:Rigid) if(Item.bKey) WriteBeam(Graph,Map,Atlas,Lens,BeamRigid(Graph,Item),-1);
        }
        PrevMap=Texture; PrevKey=Packet.L; PrevCenter=Rig.Center; PrevSize=Rig.Plate.Y;
        FTimer::Stamp(Graph,Stamp,1);
        const int32 Num=Rig.Lamps.Num();
        FBeamDraw Draw[Capacity]{};
        int32 Subjects=0;
        for(int32 I=0;I<Capacity;++I)
        {
            const auto& Pose=Packet.Pose[I];
            if(!Pose.Active()) { People[I]=FEmitterGPU(); continue; }
            if(Pose.bCastSpots && (Pose.CandidateMask&Plan.Hero)!=0)
            {
                Draw[I]=BeamWorld(Graph,Map,People[I],Pose);
                ++Subjects;
            }
        }
        FTimer::Stamp(Graph,Stamp,2);
        FVector4f Address[MaxLamps];
        const int32 Tile=Rig.Tile;
        for(int32 J=0;J<Num;++J)
        {
            Address[J]=FVector4f(0,0,0,0);
            const uint32 Bit=1u<<J;
            const int32 X=(J%Rig.Columns)*Tile,Y=(J/Rig.Columns)*Tile+int32(Rig.Plate.X);
            // Retire dynamic data even when the new slot is smaller, unlit or
            // unshadowed. A valid but unselected light never loses radiance.
            if(!bReplaced && ((Retired|Update)&Bit))
                AddClearRenderTargetPass(Graph,Atlas,FLinearColor::Transparent,FIntRect(X,Y,X+Tile,Y+Tile));
            if(!(Plan.Active&Bit)) continue;
            const bool bLow=(Plan.Low&Bit)!=0;
            const int32 Size=bLow?FMath::Min(Tile,128):Tile;
            const float State=(bLow?3.f:1.f)+((Plan.Reuse&Bit)?1.f:0.f);
            Address[J]=FVector4f(float(X),float(Y),float(Size),State);
            if(!(Update&Bit)) continue;
            const auto& L=Rig.Lamps[J];
            const FProjection Lens{FVector4f(FVector3f(L.Position),L.Right.W),L.Right,L.Up,
                FVector4f(FVector3f(L.Forward),1.f),FIntRect(X,Y,X+Size,Y+Size)};
            for(auto& Item:Rigid) if(Item.bSpots) WriteBeam(Graph,Map,Atlas,Lens,BeamRigid(Graph,Item),J);
            if(!(Plan.Hero&Bit)) continue;
            for(int32 I=0;I<Capacity;++I) if(Draw[I].Count && (Packet.Pose[I].CandidateMask&Bit))
                WriteBeam(Graph,Map,Atlas,Lens,Draw[I],J);
        }
        FTimer::Stamp(Graph,Stamp,3);
        if(Signal.Table)
        {
            WriteHeader(Graph,Map,Signal.Table,Rig,Address);
            Graph.UseExternalAccessMode(Signal.Table,ERHIAccess::SRVMask);
        }
        if(Stamp) Stamp->Grid=FIntPoint(int32(Update),Subjects);
        FTimer::Stamp(Graph,Stamp,4);
        BeamProof(Graph,Map,Atlas,Rig.Dump);
        // Transition before non-RDG material texture bindings consume this map.
        Graph.UseExternalAccessMode(Atlas,ERHIAccess::SRVMask);
    }
}
