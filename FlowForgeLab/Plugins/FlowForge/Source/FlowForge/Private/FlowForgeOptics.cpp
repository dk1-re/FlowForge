#include "FlowForgeView.h"
#include "FlowLantern.h"

#include "BlueNoise.h"
#include "SceneRendering.h"
#include "DataDrivenShaderPlatformInfo.h"
#include "GlobalShader.h"
#include "Math/RotationMatrix.h"
#include "Math/TranslationMatrix.h"
#include "PixelShaderUtils.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"
#include "RenderGraphUtils.h"
#include "RHIStaticStates.h"
#include "ShaderParameterStruct.h"

DECLARE_GPU_STAT_NAMED(FlowForgeOptics,TEXT("FlowForge Lighting and resolve"));

BEGIN_SHADER_PARAMETER_STRUCT(FFlowOpticalParameters,)
    SHADER_PARAMETER(FIntPoint,ViewMin)
    SHADER_PARAMETER(FIntPoint,ViewSize)
    SHADER_PARAMETER(FIntPoint,LowSize)
    SHADER_PARAMETER(FIntPoint,FieldSize)
    SHADER_PARAMETER(FIntPoint,CropStart)
    SHADER_PARAMETER(FIntPoint,CropEnd)
    SHADER_PARAMETER(FIntPoint,JobStart)
    SHADER_PARAMETER(FIntPoint,JobEnd)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D,Blocks)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D,MistAtlas)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D,MistTable)
    SHADER_PARAMETER_RDG_TEXTURE(Texture3D,MistIrradiance)
    SHADER_PARAMETER(uint32,MistMask)
    SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint2>,MistTiles)
    SHADER_PARAMETER(FIntPoint,MistGrid)
    SHADER_PARAMETER(int32,MistDebug)
    SHADER_PARAMETER(FMatrix44f,FieldToWorld)
    SHADER_PARAMETER(FVector3f,RailSun)
    SHADER_PARAMETER(FVector3f,RailAnchor)
    SHADER_PARAMETER(FVector3f,RailTile)
    SHADER_PARAMETER(FMatrix44f,ClipToLocal)
    SHADER_PARAMETER(FMatrix44f,LocalToHistory)
    SHADER_PARAMETER(FVector4f,Domain)
    SHADER_PARAMETER(FVector4f,Eye)
    SHADER_PARAMETER(FVector4f,OldEye)
    SHADER_PARAMETER(FVector4f,ToSun)
    SHADER_PARAMETER(FVector4f,SunEnergy)
    SHADER_PARAMETER(FVector4f,SkyEnergy)
    SHADER_PARAMETER(FVector4f,Options)
    SHADER_PARAMETER(FVector4f,Temporal)
    SHADER_PARAMETER(FVector4f,Flags)
    SHADER_PARAMETER(int32,DebugView)
    SHADER_PARAMETER(int32,MarchCount)
    SHADER_PARAMETER(int32,LightCount)
    SHADER_PARAMETER(int32,FrameIndex)
    SHADER_PARAMETER_SAMPLER(SamplerState,LinearClamp)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D,SceneZ)
    SHADER_PARAMETER_SAMPLER(SamplerState,NoiseWrap)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D,WispTile)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D,PressureValues)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D,Mist)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D,Obstacles)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D,Motion)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D,Visibility)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D,NowLight)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D,NowData)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D,OldLight)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D,OldData)
END_SHADER_PARAMETER_STRUCT()

class FFlowShadeCS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowShadeCS);
    SHADER_USE_PARAMETER_STRUCT(FFlowShadeCS,FGlobalShader);
    class FKernel : SHADER_PERMUTATION_INT("FLOW_LIGHT",11);
    class FBeams : SHADER_PERMUTATION_INT("FLOW_BEAMS",6);
    using FPermutationDomain=TShaderPermutationDomain<FKernel,FBeams>;
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_STRUCT_INCLUDE(FFlowOpticalParameters,Optics)
        SHADER_PARAMETER_STRUCT_REF(FBlueNoise,BlueNoise)
        SHADER_PARAMETER_RDG_TEXTURE(Texture3D,WakeVolume)
        SHADER_PARAMETER(FVector3f,WakeBounds)
        SHADER_PARAMETER(FVector4f,WakeProfile)
        SHADER_PARAMETER(FVector3f,ColdWake)
        SHADER_PARAMETER(FVector3f,WarmWake)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>,OutLight)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>,OutData)
    END_SHADER_PARAMETER_STRUCT()

    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        FPermutationDomain Perm(P.PermutationId);
        const int32 K=Perm.Get<FKernel>();
        const int32 B=Perm.Get<FBeams>();
        if(K==3 || K==9 || (B!=0 && (K==0 || K==2 || K==5 || (K==8 && B!=5)))) return false;
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5) && !IsMobilePlatform(P.Platform);
    }
};

class FFlowMergePS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowMergePS);
    SHADER_USE_PARAMETER_STRUCT(FFlowMergePS,FGlobalShader);
    class FPair : SHADER_PERMUTATION_BOOL("FLOW_PAIR");
    using FPermutationDomain=TShaderPermutationDomain<FPair>;
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_STRUCT_INCLUDE(FFlowOpticalParameters,Optics)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()

    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5) && !IsMobilePlatform(P.Platform);
    }

    static void ModifyCompilationEnvironment(const FGlobalShaderPermutationParameters& P,FShaderCompilerEnvironment& Env)
    {
        FGlobalShader::ModifyCompilationEnvironment(P,Env);
        Env.SetDefine(TEXT("FLOW_LIGHT"),3);
    }
};

IMPLEMENT_GLOBAL_SHADER(FFlowShadeCS,"/Plugin/FlowForge/Private/Optics.usf","OpticsCS",SF_Compute);
IMPLEMENT_GLOBAL_SHADER(FFlowMergePS,"/Plugin/FlowForge/Private/Optics.usf","MergePS",SF_Pixel);

class FFlowAirFieldCS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowAirFieldCS);
    SHADER_USE_PARAMETER_STRUCT(FFlowAirFieldCS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(FMatrix44f,FieldToWorld)
        SHADER_PARAMETER(FVector3f,WorldEye)
        SHADER_PARAMETER(float,PhaseG)
        SHADER_PARAMETER(FVector3f,Span)
        SHADER_PARAMETER(FIntVector,SizeXYZ)
        SHADER_PARAMETER(uint32,LightBits)
        SHADER_PARAMETER(int32,Diagnostic)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,LightTable)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,DepthTiles)
        SHADER_PARAMETER(FVector3f,RailAnchor)
        SHADER_PARAMETER(FVector3f,RailSun)
        SHADER_PARAMETER(FVector3f,RailTile)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float4>,OutMedium)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5) && !IsMobilePlatform(P.Platform);
    }
};
IMPLEMENT_GLOBAL_SHADER(FFlowAirFieldCS,"/Plugin/FlowForge/Private/LampMedium.usf","MediumCS",SF_Compute);

class FFlowBlocksCS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowBlocksCS);
    SHADER_USE_PARAMETER_STRUCT(FFlowBlocksCS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(FIntPoint,FieldSize)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,Mist)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float>,BlockOutput)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5) && !IsMobilePlatform(P.Platform);
    }
    static void ModifyCompilationEnvironment(const FGlobalShaderPermutationParameters& P,FShaderCompilerEnvironment& Env)
    {
        FGlobalShader::ModifyCompilationEnvironment(P,Env);
        Env.SetDefine(TEXT("FLOW_LIGHT"),9);
    }
};
IMPLEMENT_GLOBAL_SHADER(FFlowBlocksCS,"/Plugin/FlowForge/Private/Optics.usf","BlocksCS",SF_Compute);

namespace FlowForge
{
    // Project the eight corners conservatively. Crossing the near plane falls back to the full viewport.
    static FIntRect ScreenBounds(const FMatrix& LocalToClip,FVector3f E,FIntPoint Screen,int32 Border)
    {
        const FIntRect Full(FIntPoint::ZeroValue,Screen);
        double MinX=1,MinY=1,MaxX=0,MaxY=0;
        for(int32 I=0; I<8; ++I)
        {
            const FVector4 H=LocalToClip.TransformFVector4(FVector4((I&1) ? E.X : -E.X,(I&2) ? E.Y : -E.Y,
                (I&4) ? 2*E.Z : 0,1));
            if (H.W<=.01) return Full;
            const double X=.5+.5*H.X/H.W, Y=.5-.5*H.Y/H.W;
            MinX=FMath::Min(MinX,X); MinY=FMath::Min(MinY,Y);
            MaxX=FMath::Max(MaxX,X); MaxY=FMath::Max(MaxY,Y);
        }
        FIntRect Out(FMath::FloorToInt(FMath::Clamp(MinX,0.,1.)*Screen.X)-Border,
            FMath::FloorToInt(FMath::Clamp(MinY,0.,1.)*Screen.Y)-Border,
            FMath::CeilToInt(FMath::Clamp(MaxX,0.,1.)*Screen.X)+Border,
            FMath::CeilToInt(FMath::Clamp(MaxY,0.,1.)*Screen.Y)+Border);
        Out.Clip(Full);
        return Out.IsEmpty() ? Full : Out;
    }

    static FVector4f Pack(const FVector& V,float W)
    {
        return FVector4f(float(V.X),float(V.Y),float(V.Z),W);
    }

    void DrawMist(FRDGBuilder& Graph,const FSceneView& View,const FIntRect& Rect,FRDGTextureRef SceneColor,
        FRDGTextureRef Depth,const FPacket& Packet,const FSimulation& Sim,FHistory& Previous,FSample* Meter)
    {
        RDG_EVENT_SCOPE(Graph,"FlowForge.Optics");
        RDG_GPU_STAT_SCOPE(Graph,FlowForgeOptics);
        const auto* Map=GetGlobalShaderMap(View.GetFeatureLevel());
        const auto& L=Packet.Look;
        const auto& Q=Packet.Quality;
        const int32 Scale=FMath::Clamp(Q.Downsample,1,4);
        const FIntPoint Low=FIntPoint::DivideAndRoundUp(Rect.Size(),Scale);
        const FRotator Yaw(0,Packet.Yaw,0);
        const FMatrix LocalToWorld=FRotationMatrix(Yaw)*FTranslationMatrix(Packet.Floor);
        const FMatrix WorldToClip=View.ViewMatrices.GetViewProjectionMatrix();
        const FMatrix LocalToClip=LocalToWorld*WorldToClip;
        const FVector WorldEye=View.ViewMatrices.GetViewOrigin();
        const FVector Eye=Yaw.UnrotateVector(WorldEye-Packet.Floor);
        const FVector Sun=Yaw.UnrotateVector(L.Sun.Vector());
        const FVector3f Energy(L.Irradiance.R,L.Irradiance.G,L.Irradiance.B);
        const bool bUseLighting=L.bLighting && (L.bShadows || L.bSelfShadow);
        const bool bCache=(Q.bCacheLighting && bUseLighting) || Packet.Display==EFlowForgeDisplay::ShadowAtlas;
        const int32 Debug=int32(Packet.Display);
        const int32 HistoryStyle=int32(Q.Reconstruction);
        const int32 Style=(Sim.Wake?1024:0)+Debug+16*HistoryStyle+(L.bShadows ? 128 : 0)+(L.bLighting ? 256 : 0)+(L.bSelfShadow ? 512 : 0);
        const bool bTemporal=HistoryStyle!=0;
        const bool bHistory=bTemporal && Previous.Radiance && Previous.Geometry && Previous.Revision==Packet.Revision &&
            Previous.HistoryId==Packet.HistoryId && Previous.Style==Style && Previous.Rect==Rect && Previous.Extent==Low &&
            !View.bCameraCut && GFrameNumberRenderThread-Previous.Frame<=2 && Previous.Step<=Packet.Step &&
            Packet.Step-Previous.Step<=MaxSteps;
        const FIntRect FullArea(FIntPoint::ZeroValue,Rect.Size());
        const FIntRect Area=Q.bCrop && Debug<10 ? ScreenBounds(LocalToClip,Packet.Extent,Rect.Size(),Scale*2) : FullArea;
        // 2.6. Cull compute dispatch independently of the final pixel scissor.
        // Two low-res texels on each side cover both the guided filter and a
        // reconstruction neighbourhood. Never expose an unwritten history texel.
        const int32 Path=FMath::Clamp(Q.ScatterMode,0,9);
        FIntRect Jobs(FIntPoint::ZeroValue,Low);
        if(Path>0 && Area!=FullArea && Q.bCrop && Debug<10)
        {
            const auto ToLow=[](int32 P,int32 Target,int32 Source,bool bRoundUp)
            { return int32((int64(P)*Target+(bRoundUp?Source-1:0))/Source); };
            FIntRect Scaled(
                FMath::Max(0,ToLow(Area.Min.X,Low.X,Rect.Width(),false)-2),
                FMath::Max(0,ToLow(Area.Min.Y,Low.Y,Rect.Height(),false)-2),
                FMath::Min(Low.X,ToLow(Area.Max.X,Low.X,Rect.Width(),true)+2),
                FMath::Min(Low.Y,ToLow(Area.Max.Y,Low.Y,Rect.Height(),true)+2));
            if(!Scaled.IsEmpty() && (Path==1 || int64(Scaled.Width())*Scaled.Height()*4<int64(Low.X)*Low.Y*3))
                Jobs=Scaled;
        }
        const bool bTrim=Jobs.Min!=FIntPoint::ZeroValue || Jobs.Max!=Low;
        const bool bPlain=!Debug && !bTemporal && L.bLighting && bCache && Sun.Z>0.001;
        const auto* Live=FFlowLightGraph::Find(Graph,View.Family);
        const bool bIsolate=Live && (Live->Plate.Z==4.f || Live->Plate.Z==5.f);
        if(Live && (Live->Plate.Z==2.f || (Live->Plate.Z>=6.f && Live->Plate.Z<=8.f) ||
            (bIsolate && (!Live->Mask || !Live->bFog || !L.bLighting))))
        {
            for(int32 I=5;I<=7;++I) FTimer::Stamp(Graph,Meter,I);
            Previous=FHistory();
            return;
        }
        const bool bSpots=Live && Live->Table && Live->Mask && Live->bFog && L.bLighting;
        const auto* Board=Graph.Blackboard.Get<FFlowLightGraph>();
        const FFlowLampGrid* Grid=Board?Board->Grids.Find(&View):nullptr;
        const bool bListed=Grid && Grid->Active() && Grid->bVolume;
        const bool bField=bSpots && Live->Medium>0;
        // Only the opt-in zero-flux setup may reach this path. Real fog
        // stays on the daytime shader, including visibility of the sun.
        const bool bPrimeFog=Live && Live->bPrimeFog && !Live->bFog && Live->Table &&
            Live->Mask==15u && Live->Medium==3 && L.bLighting;
        const bool bFieldKey=bField && (Live->Medium>=3 || Live->Plate.X<=0.f || !L.bShadows);
        const int32 Beams=bField?(bFieldKey?5:4):bSpots?(bListed?3:2):(Live && Live->Plate.X>0.f && L.bLighting && L.bShadows)?1:0;
        const bool bProbe=bPlain && !Packet.Readback.IsEmpty() && Q.bMeasureSpatial;
        const bool bWake=Sim.Wake && (Debug==0 || Debug==6);
        const bool bMask=!bWake && bPlain && (Path==3 || bProbe);
        const bool bMerge=(Path>=3 && Path!=7 && !Debug && Scale==2 && Rect.Size()==Low*2 &&
            FMath::Abs(Eye.X)<Packet.Extent.X-.25 && FMath::Abs(Eye.Y)<Packet.Extent.Y-.25 &&
            Eye.Z>.25 && Eye.Z<2.*Packet.Extent.Z-.25);
        const auto SelectScatter=[&](int32 Variant)
        {
            if(bProbe) return 7;
            if(!bPlain || Path<2 || Path==6) return 1;
            if(Path==3) return 6;
            if(Q.Samples==16)
            {
                if(!Variant && (Path==4 || Path==7)) return 5;
                if((!Variant || Variant==5) && (Path==8 || Path==9)) return 8;
            }
            return 4;
        };
        const int32 ScatterMode=bWake?10:SelectScatter(Beams);
        if(!Packet.Readback.IsEmpty() || (Packet.bProfile && (Packet.Step==1 || Packet.Step==145)))
        {
            UE_LOG(LogTemp,Display,TEXT("FF_DISPATCH step=%d mode=%d kernel=%d merge=%d mask=%d low=%dx%d jobs=%dx%d origin=%d,%d"),
                Packet.Step,Path,ScatterMode,int32(bMerge),int32(bMask),Low.X,Low.Y,Jobs.Width(),Jobs.Height(),Jobs.Min.X,Jobs.Min.Y);
        }
        FFlowOpticalParameters Common{};
        Common.ViewMin=Rect.Min;
        Common.ViewSize=Rect.Size();
        Common.LowSize=Low;
        Common.JobStart=Jobs.Min;
        Common.JobEnd=Jobs.Max;
        Common.Blocks=Sim.Height;
        Common.FieldToWorld=FMatrix44f(LocalToWorld);
        Common.MistAtlas=Common.MistTable=Sim.Height;
        Common.MistMask=0;
        Common.MistTiles=bListed?Grid->Buffer:nullptr;
        Common.MistGrid=bListed?FIntPoint(Grid->Side,Grid->Cells.X):FIntPoint::ZeroValue;
        Common.MistDebug=0;
        Common.RailTile=Common.RailAnchor=Common.RailSun=FVector3f::ZeroVector;
        if(Live)
        {
            Common.MistAtlas=Live->Atlas;
            Common.MistDebug=int32(Live->Plate.Z);
            if(bSpots) { Common.MistTable=Live->Table; Common.MistMask=Live->Mask; }
            Common.RailSun=Live->Key;
            Common.RailAnchor=Live->Center;
            if(L.bLighting && L.bShadows) Common.RailTile=Live->Plate;
        }
        Common.FieldSize=Sim.Grid;
        Common.CropStart=Area.Min;
        Common.CropEnd=Area.Max;
        Common.ClipToLocal=FMatrix44f(LocalToClip.Inverse());
        Common.LocalToHistory=FMatrix44f(bHistory ? LocalToWorld*Previous.Projection : LocalToClip);
        Common.Domain=FVector4f(Packet.Extent.X,Packet.Extent.Y,2*Packet.Extent.Z,FMath::Clamp(L.Extinction,0.f,.1f));
        Common.Eye=Pack(Eye,FMath::Clamp(L.HeightFalloff,.05f,8.f));
        Common.OldEye=Pack(bHistory ? Yaw.UnrotateVector(Previous.Eye-Packet.Floor) : Eye,
            bHistory ? float(Packet.Step-Previous.Step)*float(TickSeconds) : 0.f);
        Common.ToSun=Pack(Sun,FMath::Clamp(L.Anisotropy,-.8f,.8f));
        Common.SunEnergy=FVector4f(Energy.X,Energy.Y,Energy.Z,FMath::Max(static_cast<const FViewInfo&>(View).PreExposure,.0001f));
        Common.SkyEnergy=FVector4f(L.Ambient);
        Common.Options=FVector4f(L.bLighting?1:0,L.bShadows?1:0,L.bSelfShadow?FMath::Clamp(L.SelfShadowStrength,0.f,4.f):0,
            bCache?1:0);
        const float LightDelta=bHistory ? FMath::Min(1.f,float((Sun-Previous.Sun).Size())*5.f+
            float((Energy-Previous.Energy).Size())/FMath::Max(.1f,Previous.Energy.Size())) : 1.f;
        Common.Temporal=FVector4f(float(HistoryStyle),bHistory?FMath::Clamp(Q.HistoryWeight,0.f,.98f):0.f,
            LightDelta,Q.bBlueNoise ? 1.f : 0.f);
        Common.Flags=FVector4f(float(Scale),float(Packet.Step)*float(TickSeconds),
            FMath::Clamp(L.Detail,0.f,1.f),FMath::Min(1.f,L.Turbulence/65.f));
        Common.DebugView=Debug;
        Common.MarchCount=FMath::Clamp(Q.Samples,2,96);
        Common.LightCount=FMath::Clamp(Q.LightSteps,4,128);
        Common.FrameIndex=Packet.Step;
        Common.LinearClamp=TStaticSamplerState<SF_Bilinear,AM_Clamp,AM_Clamp,AM_Clamp>::GetRHI();
        Common.NoiseWrap=TStaticSamplerState<SF_Bilinear,AM_Wrap,AM_Wrap,AM_Wrap>::GetRHI();
        Common.WispTile=Sim.Wisps;
        Common.PressureValues=Sim.Pressure;
        Common.SceneZ=Depth;
        Common.Mist=Sim.Dye;
        Common.Motion=Sim.Velocity;
        Common.Obstacles=Sim.Height;
        Common.Visibility=Sim.Dye;
        Common.OldLight=Sim.Dye;
        Common.OldData=Sim.Dye;
        auto Make=[&](FIntPoint Size,const TCHAR* Name)
        {
            return Graph.CreateTexture(FRDGTextureDesc::Create2D(Size,PF_FloatRGBA,FClearValueBinding::None,
                TexCreate_ShaderResource|TexCreate_UAV),Name);
        };
        const auto Noise=TUniformBufferRef<FBlueNoise>::CreateUniformBufferImmediate(GetBlueNoiseGlobalParameters(),UniformBuffer_SingleFrame);
        auto Run=[&](int32 Kernel,const TCHAR* Label,FIntPoint Size,FRDGTextureRef Light,FRDGTextureRef Data)
        {
            FFlowShadeCS::FPermutationDomain Perm;
            Perm.Set<FFlowShadeCS::FKernel>(Kernel);
            Perm.Set<FFlowShadeCS::FBeams>((Kernel==0 || Kernel==2)?0:Beams);
            TShaderMapRef<FFlowShadeCS> CS(Map,Perm);
            auto* P=Graph.AllocParameters<FFlowShadeCS::FParameters>();
            P->Optics=Common;
            P->BlueNoise=Noise;
            if(Kernel==10)
            {
                P->WakeVolume=Sim.Wake;
                P->WakeBounds=Sim.WakeBounds;
                P->WakeProfile=FVector4f(FMath::Clamp(L.WakeGain,0.f,8.f),
                    FMath::Clamp(L.WakeOpacity,0.f,4.f),FMath::Clamp(L.WakeDetail,0.f,4.f),
                    FMath::Clamp(L.ShaftGain,0.f,8.f));
                P->ColdWake=FVector3f(L.ColdWake.R,L.ColdWake.G,L.ColdWake.B);
                P->WarmWake=FVector3f(L.WarmWake.R,L.WarmWake.G,L.WarmWake.B);
            }
            P->OutLight=Graph.CreateUAV(Light);
            if (Data) P->OutData=Graph.CreateUAV(Data);
            FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("FlowForge.%s %dx%d",Label,Size.X,Size.Y),
                CS,P,FComputeShaderUtils::GetGroupCount(Size,FIntPoint(8,8)));
        };

        if (bCache)
        {
            auto Light=Make(Sim.Grid,TEXT("FlowForge.LightGrid"));
            Run(0,TEXT("ShadowCacheCS"),Sim.Grid,Light,nullptr);
            Common.Visibility=Light;
            if (!Packet.Readback.IsEmpty()) DumpRGBA(Graph,Light,Packet.Readback+TEXT("-Shadow.f16"));
        }
        if(bField || bPrimeFog)
        {
            // One group is enough for the preparation pass, including the
            // cached primary visibility in the alpha channel.
            const FIntVector N=bPrimeFog?FIntVector(8,4,2):
                bWake?((Live->Medium&1)?FIntVector(160,90,16):FIntVector(240,135,28)):
                ((Live->Medium&1)?FIntVector(160,90,8):FIntVector(240,135,12));
            auto* Field=Graph.CreateTexture(FRDGTextureDesc::Create3D(N,PF_FloatRGBA,FClearValueBinding::None,
                TexCreate_ShaderResource|TexCreate_UAV),TEXT("Lantern.AirLight"));
            TShaderMapRef<FFlowAirFieldCS> CS(Map);
            auto* P=Graph.AllocParameters<FFlowAirFieldCS::FParameters>();
            P->FieldToWorld=Common.FieldToWorld;
            P->WorldEye=FVector3f(WorldEye);
            P->PhaseG=Common.ToSun.W;
            P->Span=FVector3f(Common.Domain);
            P->SizeXYZ=N;
            P->LightBits=Live->Mask;
            P->Diagnostic=Common.MistDebug;
            P->LightTable=Live->Table; P->DepthTiles=Live->Atlas;
            P->RailAnchor=Live->Center; P->RailSun=Live->Key;
            P->RailTile=(bFieldKey || bPrimeFog)?Common.RailTile:FVector3f::ZeroVector;
            P->OutMedium=Graph.CreateUAV(Field);
            FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("Lantern.Medium %dx%dx%d",N.X,N.Y,N.Z),
                CS,P,FComputeShaderUtils::GetGroupCount(N,FIntVector(8,4,2)));
            if(bPrimeFog)
            {
                // Use the actual lit variant but isolate both UAVs. Do not feed
                // this result to composition, history, debug or audit reads.
                const FIntPoint Size(8,8);
                const int32 Kernel=SelectScatter(5);
                FFlowShadeCS::FPermutationDomain Variant;
                Variant.Set<FFlowShadeCS::FKernel>(Kernel);
                Variant.Set<FFlowShadeCS::FBeams>(5);
                TShaderMapRef<FFlowShadeCS> PrimeCS(Map,Variant);
                auto* Prime=Graph.AllocParameters<FFlowShadeCS::FParameters>();
                Prime->Optics=Common;
                Prime->Optics.MistIrradiance=Field;
                Prime->Optics.MistTable=Live->Table;
                Prime->Optics.MistMask=Live->Mask;
                Prime->Optics.JobStart=FIntPoint::ZeroValue;
                Prime->Optics.JobEnd=Prime->Optics.LowSize=Size;
                Prime->BlueNoise=Noise;
                Prime->OutLight=Graph.CreateUAV(Make(Size,TEXT("Lantern.PrimeLight")));
                Prime->OutData=Graph.CreateUAV(Make(Size,TEXT("Lantern.PrimeGeometry")));
                // The temporary outputs intentionally have no later readers.
                FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("Lantern.PrimeFog 8x8"),
                    ERDGPassFlags::Compute | ERDGPassFlags::NeverCull,PrimeCS,Prime,FIntVector(1,1,1));
                UE_LOG(LogTemp,Display,TEXT("FF_PREAIR frame=%u visible=%d warm=%d"),
                    GFrameNumberRenderThread,ScatterMode,Kernel);
            }
            else Common.MistIrradiance=Field;
        }
        FTimer::Stamp(Graph,Meter,5);
        auto Scatter=Make(Low,TEXT("FlowForge.Scattering"));
        auto Geometry=Make(Low,TEXT("FlowForge.DepthAndMotion"));
        if(bMask)
        {
            const FIntPoint Size=FIntPoint::DivideAndRoundUp(Sim.Grid,8);
            auto Blocks=Graph.CreateTexture(FRDGTextureDesc::Create2D(Size,PF_R32_FLOAT,FClearValueBinding::None,
                TexCreate_ShaderResource|TexCreate_UAV),TEXT("FlowForge.Occupancy"));
            auto* B=Graph.AllocParameters<FFlowBlocksCS::FParameters>();
            B->FieldSize=Sim.Grid;
            B->Mist=Sim.Dye;
            B->BlockOutput=Graph.CreateUAV(Blocks);
            TShaderMapRef<FFlowBlocksCS> Build(Map);
            FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("FlowForge.Blocks8 %dx%d",Size.X,Size.Y),
                Build,B,FIntVector(Size.X,Size.Y,1));
            Common.Blocks=Blocks;
        }
        if(bTrim)
        {
            AddClearUAVPass(Graph,Graph.CreateUAV(Scatter),FVector4f(0,0,0,1));
            AddClearUAVPass(Graph,Graph.CreateUAV(Geometry),FVector4f(0,0,0,0));
        }
        Run(ScatterMode,bWake?TEXT("LitWakeCS"):TEXT("ScatterCS"),Jobs.Size(),Scatter,Geometry);
        Common.NowLight=Scatter;
        Common.NowData=Geometry;
        FTimer::Stamp(Graph,Meter,6);

        if (bTemporal && bHistory)
        {
            Common.OldLight=Graph.RegisterExternalTexture(Previous.Radiance);
            Common.OldData=Graph.RegisterExternalTexture(Previous.Geometry);
            auto Filtered=Make(Low,TEXT("FlowForge.Reconstruction"));
            Run(2,TEXT("ReprojectCS"),Low,Filtered,nullptr);
            Common.NowLight=Filtered;
        }
        if (bTemporal)
        {
            Previous.Radiance=Graph.ConvertToExternalTexture(Common.NowLight);
            Previous.Geometry=Graph.ConvertToExternalTexture(Geometry);
            Previous.Revision=Packet.Revision;
            Previous.HistoryId=Packet.HistoryId;
            Previous.Rect=Rect;
            Previous.Extent=Low;
            Previous.Projection=WorldToClip;
            Previous.Eye=WorldEye;
            Previous.Sun=Sun;
            Previous.Energy=Energy;
            Previous.Step=Packet.Step;
            Previous.Style=Style;
        }
        else Previous=FHistory();
        Previous.Frame=GFrameNumberRenderThread;
        FTimer::Stamp(Graph,Meter,7);
        if(Live && !Live->Audit.IsEmpty())
            DumpRGBA(Graph,Common.NowLight,Live->Audit+FString::Printf(TEXT("-Air%d.f16"),View.Family->Views.IndexOfByKey(&View)));
        if (!Packet.Readback.IsEmpty())
        {
            DumpRGBA(Graph,Common.NowLight,Packet.Readback+TEXT("-Light.f16"));
            DumpRGBA(Graph,Geometry,Packet.Readback+TEXT("-Geometry.f16"));
        }

        FFlowMergePS::FPermutationDomain MergePerm;
        MergePerm.Set<FFlowMergePS::FPair>(bMerge);
        TShaderMapRef<FFlowMergePS> PS(Map,MergePerm);
        auto* P=Graph.AllocParameters<FFlowMergePS::FParameters>();
        P->Optics=Common;
        P->RenderTargets[0]=FRenderTargetBinding(SceneColor,ERenderTargetLoadAction::ELoad);
        // RGB = single-scattered radiance + scene RGB * transmittance. Preserve scene alpha.
        auto* Blend=TStaticBlendState<CW_RGB,BO_Add,BF_One,BF_SourceAlpha>::GetRHI();
        FPixelShaderUtils::AddFullscreenPass(Graph,Map,RDG_EVENT_NAME("FlowForge.JointBilateralPS x%d",Scale),
            PS,P,FIntRect(Rect.Min+Area.Min,Rect.Min+Area.Max),Blend);
    }
}
