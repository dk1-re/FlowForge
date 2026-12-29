#include "FlowForgeView.h"

#include "DataDrivenShaderPlatformInfo.h"
#include "GlobalShader.h"
#include "Misc/Crc.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"
#include "RenderGraphUtils.h"
#include "RHIStaticStates.h"
#include "ShaderParameterStruct.h"

DECLARE_GPU_STAT_NAMED(FlowForgeFields,TEXT("FlowForge Field solve"));

class FFlowFieldCS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowFieldCS);
    SHADER_USE_PARAMETER_STRUCT(FFlowFieldCS,FGlobalShader);
    class FKernel : SHADER_PERMUTATION_INT("FLOW_FIELD",15);
    using FPermutationDomain=TShaderPermutationDomain<FKernel>;

    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(FIntPoint,Grid)
        SHADER_PARAMETER(FVector4f,Cell)
        SHADER_PARAMETER(FVector4f,Region)
        SHADER_PARAMETER(FVector4f,Clock)
        SHADER_PARAMETER(FVector4f,Current)
        SHADER_PARAMETER(FVector4f,FogColor)
        SHADER_PARAMETER(int32,Count)
        SHADER_PARAMETER_ARRAY(FVector4f,Brush,[16])
        SHADER_PARAMETER_ARRAY(FVector4f,Kick,[16])
        SHADER_PARAMETER_ARRAY(FVector4f,Pigment,[16])
        SHADER_PARAMETER_ARRAY(FVector4f,Shape,[48])
        SHADER_PARAMETER_ARRAY(FVector4f,Axis,[48])
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,Faces)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,Dye)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,Predictor)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,Pressure)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,Divergence)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,Solid)
        SHADER_PARAMETER_SAMPLER(SamplerState,LinearClamp)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float2>,OutVelocity)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>,OutDye)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float>,OutScalar)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>,OutDiagnostic)
    END_SHADER_PARAMETER_STRUCT()

    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5) && !IsMobilePlatform(P.Platform);
    }
};
IMPLEMENT_GLOBAL_SHADER(FFlowFieldCS,"/Plugin/FlowForge/Private/Fields.usf","FieldCS",SF_Compute);

// Local 3D tracers hitch a ride on the projected horizontal velocity. The
// wake keeps its own vertical state and energy; the slab never changes colour
// just because the view of a lamp and a shoe happen to overlap.
class FFlowWakeCS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowWakeCS);
    SHADER_USE_PARAMETER_STRUCT(FFlowWakeCS,FGlobalShader);
    class FPass : SHADER_PERMUTATION_INT("WAKE_PASS",3);
    using FPermutationDomain=TShaderPermutationDomain<FPass>;

    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(FIntVector,WakeSize)
        SHADER_PARAMETER(FVector3f,WakeBounds)
        SHADER_PARAMETER(FVector4f,Plane)
        SHADER_PARAMETER(FVector4f,Drift)
        SHADER_PARAMETER(float,Seconds)
        SHADER_PARAMETER(int32,SourceCount)
        SHADER_PARAMETER_ARRAY(FVector4f,Plume,[16])
        SHADER_PARAMETER_ARRAY(FVector4f,Flux,[16])
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,Flow)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,Blockers)
        SHADER_PARAMETER_RDG_TEXTURE(Texture3D,Prior)
        SHADER_PARAMETER_RDG_TEXTURE(Texture3D,Estimate)
        SHADER_PARAMETER_RDG_TEXTURE(Texture3D,Bricks)
        SHADER_PARAMETER_SAMPLER(SamplerState,TrilinearClamp)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float4>,NextWake)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<uint>,NextBricks)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5) && !IsMobilePlatform(P.Platform);
    }
};
IMPLEMENT_GLOBAL_SHADER(FFlowWakeCS,"/Plugin/FlowForge/Private/Wake.usf","WakeCS",SF_Compute);

namespace FlowForge
{
    enum class EField : int32
    {
        Height,Seed,Advection,Inject,Div,Jacobi,Tile8,Tile16,Projection,Predict,Correct,Diagnostics,Transport,PressureCheck,Detail
    };

    // Use transient outputs between substeps. Promote just the latest result for the next frame.
    FSimulation AdvanceFields(FRDGBuilder& Graph,const FSceneView& View,FPacket& Packet,FFields& Fields,FSample* Meter)
    {
        RDG_EVENT_SCOPE(Graph,"FlowForge.Simulation");
        RDG_GPU_STAT_SCOPE(Graph,FlowForgeFields);
        const auto* Map=GetGlobalShaderMap(View.GetFeatureLevel());
        const auto& Q=Packet.Quality;
        const auto& L=Packet.Look;
        const int32 Width=FMath::Clamp(Q.Width,64,1024);
        const FVector3f E=Packet.Extent;
        const FIntPoint Size(Width,FMath::RoundToInt(FMath::Clamp(Width*E.Y/E.X,32.f,1024.f)));
        const FVector2f Spacing(2*E.X/Size.X,2*E.Y/Size.Y);
        const FRotator Orient(0,Packet.Yaw,0);
        const bool Reset=!Fields.Dye || Size!=Fields.Grid || Fields.Revision!=Packet.Revision || E!=Fields.Bounds;
        const auto Make=[&](EPixelFormat Format,const TCHAR* Name)
        {
            return Graph.CreateTexture(FRDGTextureDesc::Create2D(Size,Format,FClearValueBinding::None,
                TexCreate_ShaderResource | TexCreate_UAV),Name);
        };

        FRDGTextureRef Velocity=nullptr, Dye=nullptr, Pressure=nullptr, Solid=nullptr, Divergence=nullptr;
        if(!Reset)
        {
            Dye=Graph.RegisterExternalTexture(Fields.Dye);
            Velocity=Graph.RegisterExternalTexture(Fields.Velocity);
            Solid=Graph.RegisterExternalTexture(Fields.Height);
            Pressure=Graph.RegisterExternalTexture(Fields.Pressure);
        }
        const FVector Wind=Orient.UnrotateVector(FVector(L.Wind,0));
        auto New=[&](float Time=0.f)
        {
            auto* P=Graph.AllocParameters<FFlowFieldCS::FParameters>();
            P->Grid=Size;
            P->Cell=FVector4f(Spacing.X,Spacing.Y,1.f/Size.X,1.f/Size.Y);
            P->Region=FVector4f(E.X,E.Y,2*E.Z,float(TickSeconds));
            P->Clock=FVector4f(Time,FMath::Max(0.f,L.VelocityDecay),FMath::Max(0.f,L.DensityDecay),L.Turbulence);
            P->Current=FVector4f(float(Wind.X),float(Wind.Y),FMath::Max(0.f,L.Recovery),FMath::Clamp(L.InitialMist,0.f,5.f));
            P->FogColor=FVector4f(L.MistTint);
            P->FogColor.W=FMath::Clamp(L.Vorticity,0.f,12.f);
            P->Count=0;
            P->LinearClamp=TStaticSamplerState<SF_Bilinear,AM_Clamp,AM_Clamp,AM_Clamp>::GetRHI();
            P->Faces=Velocity;
            P->Dye=Dye;
            P->Pressure=Pressure;
            P->Divergence=Divergence;
            P->Solid=Solid;
            return P;
        };
        const auto Dispatch=[&](EField K,FFlowFieldCS::FParameters* P,const TCHAR* Label)
        {
            FFlowFieldCS::FPermutationDomain Perm;
            Perm.Set<FFlowFieldCS::FKernel>(int32(K));
            const TShaderMapRef<FFlowFieldCS> CS(Map,Perm);
            const int32 Core=K==EField::Tile16 ? 16 : 8;
            FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("FlowForge.%s",Label),CS,P,
                FComputeShaderUtils::GetGroupCount(Size,FIntPoint(Core,Core)));
        };
        // Hash individual packed vectors, not struct padding or UObject addresses.
        auto* Barrier=New();
        uint32 Key=0;
        for (const auto& O : Packet.Obstacles)
        {
            float A=FMath::DegreesToRadians(O.Yaw);
            FVector4f Shape(float(O.Center.X),float(O.Center.Y),float(O.HalfSize.X),float(O.HalfSize.Y));
            FVector4f Axis(FMath::Cos(A),FMath::Sin(A),FMath::Clamp(O.Height,0.f,64000.f),
                O.Shape==EFlowForgeShape::Cylinder ? 1.f : 0.f);
            Key=FCrc::MemCrc32(&Shape,sizeof(Shape),Key);
            Key=FCrc::MemCrc32(&Axis,sizeof(Axis),Key);
            Barrier->Shape[Barrier->Count]=Shape;
            Barrier->Axis[Barrier->Count]=Axis;
            if (++Barrier->Count==MaxObstacles) break;
        }
        if (Reset || Key!=Fields.ObstacleKey)
        {
            Solid=Make(PF_R16F,TEXT("FlowForge.Height"));
            Barrier->OutScalar=Graph.CreateUAV(Solid);
            Dispatch(EField::Height,Barrier,TEXT("VoxelizeHeightCS"));
        }
        if (Reset)
        {
            auto* Seed=New();
            Velocity=Make(PF_G16R16F,TEXT("FlowForge.Faces"));
            Dye=Make(PF_FloatRGBA,TEXT("FlowForge.Density"));
            Pressure=Make(PF_R32_FLOAT,TEXT("FlowForge.Pressure"));
            Seed->OutVelocity=Graph.CreateUAV(Velocity);
            Seed->OutDye=Graph.CreateUAV(Dye);
            Seed->OutScalar=Graph.CreateUAV(Pressure);
            Dispatch(EField::Seed,Seed,TEXT("SeedCS"));
        }

        // One periodic RGBA8 noise tile, immutable until a resize/reset. No imported textures.
        if (Reset || !Fields.Wisps)
        {
            auto* P=New();
            auto Atlas=Make(PF_R8G8B8A8,TEXT("FlowForge.Wisps"));
            P->OutDye=Graph.CreateUAV(Atlas);
            Dispatch(EField::Detail,P,TEXT("DetailTileCS"));
            Fields.Wisps=Graph.ConvertToExternalTexture(Atlas);
        }
        FRDGTextureRef Wisps=Graph.RegisterExternalTexture(Fields.Wisps);

        // A compact local lattice covers the aisle, not the entire distant set.
        // An occupancy bit per 8x4x4 brick bounds the expensive trace/limiter work.
        const FVector3f WakeBounds=FVector3f(L.WakeBounds).ComponentMax(FVector3f(1.f))
            .ComponentMin(FVector3f(E.X,E.Y,2*E.Z));
        const FIntVector WakeSize=Width<280?FIntVector(160,64,20):
            Width<400?FIntVector(240,96,28):Width<560?FIntVector(336,136,40):FIntVector(448,176,52);
        const FIntVector Groups(WakeSize.X/8,WakeSize.Y/4,WakeSize.Z/4);
        const auto WakeTexture=[&](bool bMask)
        {
            return Graph.CreateTexture(FRDGTextureDesc::Create3D(bMask?Groups:WakeSize,
                bMask?PF_R32_UINT:PF_FloatRGBA,FClearValueBinding::None,
                TexCreate_ShaderResource | TexCreate_UAV),bMask?TEXT("FlowForge.OccupiedBricks"):TEXT("FlowForge.Wake"));
        };
        FRDGTextureRef Wake=nullptr,Bricks=nullptr;
        if(L.bVolumeWake)
        {
            if(Reset || !Fields.Wake || !Fields.Bricks || Fields.WakeBounds!=WakeBounds)
            {
                Wake=WakeTexture(false);
                Bricks=WakeTexture(true);
                AddClearUAVPass(Graph,Graph.CreateUAV(Wake),FVector4f(0,0,0,0));
                AddClearUAVPass(Graph,Graph.CreateUAV(Bricks),0u);
                UE_LOG(LogTemp,Display,TEXT("FF_WAKE lattice=%dx%dx%d correction=%d"),
                    WakeSize.X,WakeSize.Y,WakeSize.Z,int32(Q.bMacCormack));
            }
            else
            {
                Wake=Graph.RegisterExternalTexture(Fields.Wake);
                Bricks=Graph.RegisterExternalTexture(Fields.Bricks);
            }
        }
        else
        {
            Fields.Wake.SafeRelease();
            Fields.Bricks.SafeRelease();
        }
        const int32 Steps=Packet.Changes.Num();
        if (!Steps)
        {
            FTimer::Stamp(Graph,Meter,1);
            FTimer::Stamp(Graph,Meter,2);
            FTimer::Stamp(Graph,Meter,3);
        }
        int32 StepNumber=0;
        for(const FStep& Step : Packet.Changes)
        {
            const bool First=StepNumber++==0;
            const float Time=float(Step.Index*TickSeconds);
            auto* Adv=New(Time);
            Velocity=Make(PF_G16R16F,TEXT("FlowForge.AdvectedVelocity"));
            Adv->OutVelocity=Graph.CreateUAV(Velocity);
            Dispatch(EField::Advection,Adv,TEXT("AdvectFacesCS"));
            if (First) FTimer::Stamp(Graph,Meter,1);
            if(!Step.Inputs.IsEmpty())
            {
                auto* Inject=New(Time);
                for (const auto& Source : Step.Inputs)
                {
                    const FVector Pos=Orient.UnrotateVector(Source.Position-Packet.Floor);
                    const FVector V=Orient.UnrotateVector(FVector(Source.Velocity,0));
                    const float R=FMath::Clamp(Source.Radius,1.f,100000.f);
                    if (Pos.Z<-R || Pos.Z>2*E.Z+R || FMath::Abs(Pos.X)>E.X+2*R || FMath::Abs(Pos.Y)>E.Y+2*R) continue;
                    int32 I=Inject->Count++;
                    Inject->Brush[I]=FVector4f(float(Pos.X),float(Pos.Y),R,float(Source.Seed%8192));
                    Inject->Kick[I]=FVector4f(float(V.X),float(V.Y),Source.Spin,Source.Expansion);
                    const FLinearColor Tint=Source.Color.GetClamped(0.f,2.f);
                    Inject->Pigment[I]=FVector4f(Tint.R,Tint.G,Tint.B,FMath::Clamp(Source.Density,-1.f,L.bVolumeWake?0.f:6.f));
                    if (Inject->Count==MaxSources) break;
                }
                if (Inject->Count)
                {
                    Velocity=Make(PF_G16R16F,TEXT("FlowForge.Stirred"));
                    Dye=Make(PF_FloatRGBA,TEXT("FlowForge.InjectedDye"));
                    Inject->OutVelocity=Graph.CreateUAV(Velocity);
                    Inject->OutDye=Graph.CreateUAV(Dye);
                    Dispatch(EField::Inject,Inject,TEXT("SplatCS"));
                }
            }
            if (First) FTimer::Stamp(Graph,Meter,2);
            {
                auto* D=New(Time);
                Divergence=Make(PF_R32_FLOAT,TEXT("FlowForge.Div"));
                D->OutScalar=Graph.CreateUAV(Divergence);
                Dispatch(EField::Div,D,TEXT("DivergenceCS"));
            }
            int32 Left=FMath::Clamp(Q.PressureIterations,1,64);
            while (Left>0)
            {
                auto* P=New(Time);
                Pressure=Make(PF_R32_FLOAT,TEXT("FlowForge.Pressure"));
                P->OutScalar=Graph.CreateUAV(Pressure);
                if (Q.bTiledPressure && Left>=4)
                {
                    Dispatch(Q.bWideTile ? EField::Tile16 : EField::Tile8,P,
                        Q.bWideTile ? TEXT("Jacobi16x16_4CS") : TEXT("Jacobi8x8_4CS"));
                    Left-=4;
                }
                else
                {
                    Dispatch(EField::Jacobi,P,TEXT("JacobiCS"));
                    --Left;
                }
            }
            {
                auto* P=New(Time);
                Velocity=Make(PF_G16R16F,TEXT("FlowForge.Projected"));
                P->OutVelocity=Graph.CreateUAV(Velocity);
                Dispatch(EField::Projection,P,TEXT("ProjectCS"));
            }
            if (First) FTimer::Stamp(Graph,Meter,3);
            {
                auto* P=New(Time);
                auto Next=Make(PF_FloatRGBA,TEXT("FlowForge.AdvectedDye"));
                P->OutDye=Graph.CreateUAV(Next);
                Dispatch(Q.bMacCormack ? EField::Predict : EField::Transport,P,
                    Q.bMacCormack ? TEXT("PredictCS") : TEXT("TransportCS"));
                if (Q.bMacCormack)
                {
                    auto* Correction=New(Time);
                    Correction->Predictor=Next;
                    Next=Make(PF_FloatRGBA,TEXT("FlowForge.Corrected"));
                    Correction->OutDye=Graph.CreateUAV(Next);
                    Dispatch(EField::Correct,Correction,TEXT("LimitMacCormackCS"));
                }
                Dye=Next;
            }

            if(Wake)
            {
                FFlowWakeCS::FParameters Inputs{};
                Inputs.WakeSize=WakeSize;
                Inputs.WakeBounds=WakeBounds;
                Inputs.Plane=FVector4f(.5f/E.X,.5f/E.Y,.5f/Size.X,.5f/Size.Y);
                Inputs.Drift=FVector4f(float(TickSeconds),FMath::Clamp(L.WakeDecay,.1f,6.f),
                    FMath::Clamp(L.WakeLift,0.f,3.f),FMath::Clamp(L.WakeCurl,0.f,3.f));
                Inputs.Seconds=Time;
                Inputs.Flow=Velocity;
                Inputs.Blockers=Solid;
                Inputs.Prior=Wake;
                Inputs.Bricks=Bricks;
                Inputs.TrilinearClamp=TStaticSamplerState<SF_Trilinear,AM_Clamp,AM_Clamp,AM_Clamp>::GetRHI();
                Inputs.SourceCount=0;
                for(const auto& Source:Step.Inputs)
                {
                    if(Source.Density<=0) continue;
                    const FVector Pos=Orient.UnrotateVector(Source.Position-Packet.Floor);
                    const float Radius=FMath::Clamp(Source.Radius,2.f,160.f);
                    const int32 I=Inputs.SourceCount++;
                    Inputs.Plume[I]=FVector4f(float(Pos.X),float(Pos.Y),float(Pos.Z),Radius);
                    const float Red=FMath::Max(0.f,Source.Color.R);
                    const float Blue=FMath::Max(0.f,Source.Color.B);
                    const float Cold=Blue/FMath::Max(.001f,Red+Blue);
                    const float Mass=FMath::Min(Source.Density,6.f);
                    Inputs.Flux[I]=FVector4f(Mass*Cold,Mass*(1.f-Cold),FMath::Min(1.f,FMath::Abs(Source.Spin)*.025f),
                        float(Source.Seed%8192));
                    if(Inputs.SourceCount>=MaxSources) break;
                }
                auto Transport=[&](int32 Pass,FRDGTextureRef Estimate)
                {
                    FFlowWakeCS::FPermutationDomain Perm;
                    Perm.Set<FFlowWakeCS::FPass>(Pass);
                    TShaderMapRef<FFlowWakeCS> CS(Map,Perm);
                    auto* P=Graph.AllocParameters<FFlowWakeCS::FParameters>();
                    *P=Inputs;
                    P->Estimate=Estimate;
                    FRDGTextureRef Result=WakeTexture(false);
                    P->NextWake=Graph.CreateUAV(Result);
                    if(Pass!=1)
                    {
                        Bricks=WakeTexture(true);
                        P->NextBricks=Graph.CreateUAV(Bricks);
                    }
                    FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("FlowForge.Wake%s %dx%dx%d",
                        Pass==0?TEXT("Transport"):Pass==1?TEXT("Predict"):TEXT("LimitAndEmit"),
                        WakeSize.X,WakeSize.Y,WakeSize.Z),CS,P,Groups);
                    return Result;
                };
                Wake=Q.bMacCormack ? Transport(2,Transport(1,nullptr)) : Transport(0,nullptr);
            }
        }
        Packet.Changes.Reset();
        if (Reset || Steps || Key!=Fields.ObstacleKey)
        {
            Fields.Velocity=Graph.ConvertToExternalTexture(Velocity);
            Fields.Dye=Graph.ConvertToExternalTexture(Dye);
            Fields.Pressure=Graph.ConvertToExternalTexture(Pressure);
            Fields.Height=Graph.ConvertToExternalTexture(Solid);
            Fields.Grid=Size;
            Fields.Revision=Packet.Revision;
            Fields.Bounds=E;
            Fields.ObstacleKey=Key;
        }
        FTimer::Stamp(Graph,Meter,4);
        if (!Packet.Readback.IsEmpty())
        {
            DumpRGBA(Graph,Dye,Packet.Readback+TEXT("-Dye.f16"));
            if (!Divergence)
            {
                auto* D=New();
                Divergence=Make(PF_R32_FLOAT,TEXT("FlowForge.ValidationDiv"));
                D->OutScalar=Graph.CreateUAV(Divergence);
                Dispatch(EField::Div,D,TEXT("DiagnosticDivCS"));
            }
            for (const auto K : {EField::Diagnostics,EField::PressureCheck})
            {
                auto* P=New();
                auto Check=Make(PF_FloatRGBA,TEXT("FlowForge.Check"));
                P->OutDiagnostic=Graph.CreateUAV(Check);
                Dispatch(K,P,TEXT("DiagnosticCS"));
                DumpRGBA(Graph,Check,Packet.Readback+(K==EField::Diagnostics ? TEXT("-Faces.f16") : TEXT("-Solids.f16")));
            }
        }
        if(Wake)
        {
            Fields.Wake=Graph.ConvertToExternalTexture(Wake);
            Fields.Bricks=Graph.ConvertToExternalTexture(Bricks);
            Fields.WakeBounds=WakeBounds;
        }
        return {Velocity,Dye,Solid,Pressure,Divergence,Wisps,Size,Spacing,Steps,Wake,WakeBounds};
    }
}
