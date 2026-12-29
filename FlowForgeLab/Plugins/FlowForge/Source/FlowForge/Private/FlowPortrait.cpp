#include "FlowPortrait.h"
#include "PortraitInternal.h"
#include "FlowLantern.h"
#include "FlowPassTimer.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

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
#include "SceneViewExtension.h"
#include "ShaderParameterStruct.h"
#include "ShaderParameterUtils.h"

DECLARE_GPU_STAT_NAMED(FlowPortrait,TEXT("FlowForge.Portrait"));

class FFlowSkinToLightCS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowSkinToLightCS);
    SHADER_USE_PARAMETER_STRUCT(FFlowSkinToLightCS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(uint32,VertexCount)
        SHADER_PARAMETER(FVector4f,OriginScale)
        SHADER_PARAMETER(float,KeySpan)
        SHADER_PARAMETER(FVector3f,SideAxis)
        SHADER_PARAMETER(FVector3f,UpAxis)
        SHADER_PARAMETER(FVector3f,KeyAxis)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint4>,BindVertices)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>,JointRows)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>,ProjectedOut)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5) && !IsMobilePlatform(P.Platform);
    }
};

class FFlowCasterVS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowCasterVS);
    SHADER_USE_PARAMETER_STRUCT(FFlowCasterVS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>,CasterIndices)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>,ProjectedIn)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return FFlowSkinToLightCS::ShouldCompilePermutation(P);
    }
};

class FFlowCasterPS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowCasterPS);
    SHADER_USE_PARAMETER_STRUCT(FFlowCasterPS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return FFlowSkinToLightCS::ShouldCompilePermutation(P);
    }
};

IMPLEMENT_GLOBAL_SHADER(FFlowSkinToLightCS,"/Plugin/FlowForge/Private/Portrait.usf","SkinCS",SF_Compute);
IMPLEMENT_GLOBAL_SHADER(FFlowCasterVS,"/Plugin/FlowForge/Private/Portrait.usf","CasterVS",SF_Vertex);
IMPLEMENT_GLOBAL_SHADER(FFlowCasterPS,"/Plugin/FlowForge/Private/Portrait.usf","CasterPS",SF_Pixel);

class FFlowIndexedVS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowIndexedVS);
    SHADER_USE_PARAMETER_STRUCT(FFlowIndexedVS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>,ProjectedIn)
        RDG_BUFFER_ACCESS(IndexBuffer,ERHIAccess::VertexOrIndexBuffer)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return FFlowSkinToLightCS::ShouldCompilePermutation(P);
    }
};
IMPLEMENT_GLOBAL_SHADER(FFlowIndexedVS,"/Plugin/FlowForge/Private/Portrait.usf","IndexedVS",SF_Vertex);
class FFlowMotionCS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowMotionCS);
    SHADER_USE_PARAMETER_STRUCT(FFlowMotionCS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(uint32,VertexCount)
        SHADER_PARAMETER(FMatrix44f,WorldToClip)
        SHADER_PARAMETER(FMatrix44f,LastClip)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint4>,BindVertices)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>,JointRows)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>,PreviousRows)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>,ProjectedOut)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return FFlowSkinToLightCS::ShouldCompilePermutation(P);
    }
};
IMPLEMENT_GLOBAL_SHADER(FFlowMotionCS,"/Plugin/FlowForge/Private/Portrait.usf","MotionCS",SF_Compute);
class FFlowMotionVS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowMotionVS);
    SHADER_USE_PARAMETER_STRUCT(FFlowMotionVS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>,ProjectedIn)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return FFlowSkinToLightCS::ShouldCompilePermutation(P);
    }
};
IMPLEMENT_GLOBAL_SHADER(FFlowMotionVS,"/Plugin/FlowForge/Private/Portrait.usf","MotionVS",SF_Vertex);
class FFlowMotionPS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowMotionPS);
    SHADER_USE_PARAMETER_STRUCT(FFlowMotionPS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(uint32,SubjectID)
        SHADER_PARAMETER(FIntPoint,ScreenMin)
        SHADER_PARAMETER(FIntPoint,ScreenSize)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float>,SceneZ)
        SHADER_PARAMETER_RDG_TEXTURE_SRV(Texture2D<uint2>,ActorID)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return FFlowSkinToLightCS::ShouldCompilePermutation(P);
    }
};
IMPLEMENT_GLOBAL_SHADER(FFlowMotionPS,"/Plugin/FlowForge/Private/Portrait.usf","MotionPS",SF_Pixel);
BEGIN_SHADER_PARAMETER_STRUCT(FFlowMotionDraw,)
    SHADER_PARAMETER_STRUCT_INCLUDE(FFlowMotionVS::FParameters,VS)
    SHADER_PARAMETER_STRUCT_INCLUDE(FFlowMotionPS::FParameters,PS)
    RDG_BUFFER_ACCESS(IndexBuffer,ERHIAccess::VertexOrIndexBuffer)
    RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

BEGIN_SHADER_PARAMETER_STRUCT(FFlowSurface,)
    SHADER_PARAMETER(FMatrix44f,ClipToStage)
    SHADER_PARAMETER(FIntPoint,ScreenMin)
    SHADER_PARAMETER(FIntPoint,ScreenSize)
    SHADER_PARAMETER_ARRAY(FVector4f,Origins,[4])
    SHADER_PARAMETER_ARRAY(FVector4f,EyeIds,[4])
    SHADER_PARAMETER_ARRAY(FVector4f,Style,[4])
    SHADER_PARAMETER(FVector3f,SideAxis)
    SHADER_PARAMETER(FVector3f,UpAxis)
    SHADER_PARAMETER(FVector3f,KeyAxis)
    SHADER_PARAMETER(FVector3f,CameraPos)
    SHADER_PARAMETER(float,AtlasInvSize)
    SHADER_PARAMETER(uint32,Study)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float>,LightA)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float>,LightB)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float>,LightC)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float>,LightD)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float>,SceneZ)
    SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float>,CharacterZ)
    SHADER_PARAMETER_RDG_TEXTURE_SRV(Texture2D<uint2>,ActorID)
END_SHADER_PARAMETER_STRUCT()

class FFlowSamplePS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowSamplePS);
    SHADER_USE_PARAMETER_STRUCT(FFlowSamplePS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_STRUCT_INCLUDE(FFlowSurface,Surface)
        SHADER_PARAMETER(uint32,Phase)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>,RankTile)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return FFlowSkinToLightCS::ShouldCompilePermutation(P);
    }
};
IMPLEMENT_GLOBAL_SHADER(FFlowSamplePS,"/Plugin/FlowForge/Private/Portrait.usf","SamplePS",SF_Pixel);
class FFlowResolvePS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowResolvePS);
    SHADER_USE_PARAMETER_STRUCT(FFlowResolvePS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(FIntPoint,ScreenSize)
        SHADER_PARAMETER(uint32,Study)
        SHADER_PARAMETER(uint32,CanReuse)
        SHADER_PARAMETER(float,PreviousWeight)
        SHADER_PARAMETER(float,LightSimilarity)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>,PreviousMask)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>,RawMask)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>,Motion)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return FFlowSkinToLightCS::ShouldCompilePermutation(P);
    }
};
IMPLEMENT_GLOBAL_SHADER(FFlowResolvePS,"/Plugin/FlowForge/Private/Portrait.usf","ResolvePS",SF_Pixel);
class FFlowPortraitPS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowPortraitPS);
    SHADER_USE_PARAMETER_STRUCT(FFlowPortraitPS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_STRUCT_INCLUDE(FFlowSurface,Surface)
        SHADER_PARAMETER_ARRAY(FVector4f,LineTints,[4])
        SHADER_PARAMETER_ARRAY(FVector4f,Feet,[24])
        SHADER_PARAMETER_ARRAY(FVector4f,Caps,[24])
        SHADER_PARAMETER(float,ExposureScale)
        SHADER_PARAMETER(float,LightPower)
        SHADER_PARAMETER(float,ProjectionScale)
        SHADER_PARAMETER(float,FlatZ)
        SHADER_PARAMETER(float,Softness)
        SHADER_PARAMETER(uint32,Mode)
        SHADER_PARAMETER(uint32,Cheap)
        SHADER_PARAMETER(uint32,CastMask)
        SHADER_PARAMETER(uint32,VariableFilter)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>,Filtered)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>,RawMask)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>,Motion)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return FFlowSkinToLightCS::ShouldCompilePermutation(P);
    }
};
IMPLEMENT_GLOBAL_SHADER(FFlowPortraitPS,"/Plugin/FlowForge/Private/Portrait.usf","PortraitPS",SF_Pixel);

namespace Portrait
{
    using FTimer=FlowForgeTiming::TPassTimer<11>;
    struct FRegion
    {
        FIntRect Bounds[Capacity];
        int32 Count=0;
        int32 Area=0;

        static bool Enclose(const FPose& Pose,const FMatrix& VP,FIntRect View,FIntRect& Out)
        {
            if(!Pose.Mesh || Pose.Mesh->Influence.Num()*3!=Pose.Rows.Num()) return false;
            FVector2d Lo(1.e12,1.e12),Hi(-1.e12,-1.e12);
            bool bValid=false;
            for(int32 J=0;J<Pose.Mesh->Influence.Num();++J)
            {
                const auto& Box=Pose.Mesh->Influence[J];
                if(!Box.IsValid) continue;
                const FVector3f C=Box.GetCenter(),E=Box.GetExtent();
                FVector A,B;
                for(int32 K=0;K<3;++K)
                {
                    const FVector4f& R=Pose.Rows[3*J+K];
                    const double Mid=R.X*C.X+R.Y*C.Y+R.Z*C.Z+R.W;
                    const double Rad=FMath::Abs(R.X)*E.X+FMath::Abs(R.Y)*E.Y+FMath::Abs(R.Z)*E.Z+Pose.Pad;
                    A[K]=Mid-Rad; B[K]=Mid+Rad;
                }
                for(int32 K=0;K<8;++K)
                {
                    const FVector4 Clip=VP.TransformPosition(FVector(K&1?B.X:A.X,K&2?B.Y:A.Y,K&4?B.Z:A.Z));
                    if(Clip.ContainsNaN() || Clip.W<=FMath::Max(1.f,GNearClippingPlane)) return false;
                    const double X=Clip.X/Clip.W,Y=-Clip.Y/Clip.W;
                    Lo.X=FMath::Min(Lo.X,X); Lo.Y=FMath::Min(Lo.Y,Y);
                    Hi.X=FMath::Max(Hi.X,X); Hi.Y=FMath::Max(Hi.Y,Y);
                    bValid=true;
                }
            }
            if(!bValid) return false;
            // Expand for material displacement, derivatives, 4px line radius
            // and filtering. Keep even quad boundaries in the original view.
            auto Pixel=[](double V,int32 Base,int32 Length)
            {
                return Base+FMath::FloorToInt((.5+.5*FMath::Clamp(V,-2.,2.))*Length);
            };
            Out=FIntRect((Pixel(Lo.X,View.Min.X,View.Width())-8)&~1,(Pixel(Lo.Y,View.Min.Y,View.Height())-8)&~1,
                         (Pixel(Hi.X,View.Min.X,View.Width())+11)&~1,(Pixel(Hi.Y,View.Min.Y,View.Height())+11)&~1);
            Out.Clip(View);
            return true;
        }
        static FRegion Plan(const FPacket& In,const FMatrix& VP,FIntRect View)
        {
            FRegion A,Full;
            Full.Count=1; Full.Bounds[0]=View; Full.Area=View.Area();
            if(In.Crop==0 || In.Debug!=0) return Full;
            for(const auto& P:In.Pose)
            {
                if(!P.Active()) continue;
                FIntRect B;
                if(!Enclose(P,VP,View,B)) return Full;
                if(B.Width()<=0 || B.Height()<=0) continue;
                for(int32 I=0;I<A.Count;)
                {
                    if(In.Crop==1 || B.Intersect(A.Bounds[I]))
                    {
                        B.Union(A.Bounds[I]);
                        A.Bounds[I]=A.Bounds[--A.Count];
                        I=0;
                    }
                    else ++I;
                }
                A.Bounds[A.Count++]=B;
            }
            for(int32 I=0;I<A.Count;++I) A.Area+=A.Bounds[I].Area();
            return A.Area>View.Area()*.88 ? Full : A;
        }
        FRegion Local(FIntPoint Min) const
        {
            FRegion R=*this;
            for(int32 J=0;J<R.Count;++J) R.Bounds[J]-=Min;
            return R;
        }
    };

    struct FBuffers
    {
        TSharedPtr<const FCaster,ESPMode::ThreadSafe> Source;
        TRefCountPtr<FRDGPooledBuffer> Points,Indices,IB;
        TRefCountPtr<IPooledRenderTarget> Depth;
        FVector4f Origin=FVector4f(0,0,0,0);
        FVector3f Key=FVector3f::ZeroVector;
        TArray<FVector4f> Rows;
        int32 Size=0;
        bool bIndexed=false;

        static FRDGBufferRef Upload(FRDGBuilder& Graph,const TCHAR* Name,const TArray<uint32>& Data,
            uint32 Words,TRefCountPtr<FRDGPooledBuffer>& Pool)
        {
            if(Pool.IsValid()) return Graph.RegisterExternalBuffer(Pool,Name);
            auto* Buffer=CreateStructuredBuffer(Graph,Name,4*Words,Data.Num()/Words,Data.GetData(),uint64(Data.Num())*4);
            Pool=Graph.ConvertToExternalBuffer(Buffer);
            return Buffer;
        }
        FRDGBufferRef Index(FRDGBuilder& Graph)
        {
            if(IB.IsValid()) return Graph.RegisterExternalBuffer(IB,TEXT("Portrait.Triangles"));
            auto Desc=FRDGBufferDesc::CreateBufferDesc(4,Source->Indices.Num());
            Desc.Usage=EBufferUsageFlags::Static|EBufferUsageFlags::IndexBuffer;
            auto* Buffer=Graph.CreateBuffer(Desc,TEXT("Portrait.Triangles"));
            Graph.QueueBufferUpload(Buffer,Source->Indices.GetData(),uint64(Source->Indices.Num())*4);
            IB=Graph.ConvertToExternalBuffer(Buffer);
            return Buffer;
        }
        bool Reusable(const FPose& Pose,const FVector3f& L,int32 Dim,bool bUseIndex) const
        {
            return Depth.IsValid() && Source==Pose.Mesh && Size==Dim && bUseIndex==bIndexed &&
                Key==L && Origin==Pose.Origin && Rows.Num()==Pose.Rows.Num() &&
                !FMemory::Memcmp(Rows.GetData(),Pose.Rows.GetData(),Rows.Num()*sizeof(FVector4f));
        }
    };

    template<typename TVS,typename TPS>
    static void Setup(FRHICommandList& Cmd,TShaderMapRef<TVS> VS,TShaderMapRef<TPS> PS,FIntPoint Dim,bool bMax)
    {
        Cmd.SetViewport(0,0,0,Dim.X,Dim.Y,1);
        FGraphicsPipelineStateInitializer Init;
        Cmd.ApplyCachedRenderTargets(Init);
        Init.BlendState=bMax?TStaticBlendState<CW_RED,BO_Max,BF_One,BF_One>::GetRHI():TStaticBlendState<>::GetRHI();
        Init.RasterizerState=TStaticRasterizerState<FM_Solid,CM_None>::GetRHI();
        Init.DepthStencilState=TStaticDepthStencilState<false,CF_Always>::GetRHI();
        Init.BoundShaderState.VertexDeclarationRHI=GEmptyVertexDeclaration.VertexDeclarationRHI;
        Init.BoundShaderState.VertexShaderRHI=VS.GetVertexShader();
        Init.BoundShaderState.PixelShaderRHI=PS.GetPixelShader();
        Init.PrimitiveType=PT_TriangleList;
        SetGraphicsPipelineState(Cmd,Init,0);
    }

    static FRDGBufferRef PaletteBuffer(FRDGBuilder& Graph,const TArray<FVector4f>& R)
    {
        return CreateStructuredBuffer(Graph,TEXT("Portrait.Palette"),16,R.Num(),R.GetData(),uint64(R.Num())*16);
    }

    static FRDGTextureRef DrawDepth(FRDGBuilder& Graph,const FGlobalShaderMap* Map,FBuffers& GPU,
        const FPacket& Packet,int32 I,const FVector3f& X,const FVector3f& Y,int32 Size,const FTimer::FRecord* Stamp)
    {
        const auto& Pose=Packet.Pose[I];
        if(GPU.Source!=Pose.Mesh)
        {
            GPU=FBuffers();
            GPU.Source=Pose.Mesh;
        }
        const auto& C=*Pose.Mesh;
        const FVector3f L=Packet.L;
        if(Packet.bCache && GPU.Reusable(Pose,L,Size,Packet.bIndexed))
        {
            FTimer::Stamp(Graph,Stamp,2*I+1);
            return Graph.RegisterExternalTexture(GPU.Depth,TEXT("Portrait.CachedLight"));
        }
        GPU.Depth.SafeRelease();
        const int32 Count=C.Points.Num()/8;
        auto* Bind=FBuffers::Upload(Graph,TEXT("Portrait.BindPoints"),C.Points,4,GPU.Points);
        auto* Clip=Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(16,Count),TEXT("Portrait.Projection"));
        TShaderMapRef<FFlowSkinToLightCS> CS(Map);
        auto* Skin=Graph.AllocParameters<FFlowSkinToLightCS::FParameters>();
        Skin->VertexCount=Count;
        Skin->OriginScale=Pose.Origin;
        Skin->KeySpan=Pose.Params.W;
        Skin->SideAxis=X; Skin->UpAxis=Y; Skin->KeyAxis=L;
        Skin->BindVertices=Graph.CreateSRV(Bind);
        Skin->JointRows=Graph.CreateSRV(PaletteBuffer(Graph,Pose.Rows));
        Skin->ProjectedOut=Graph.CreateUAV(Clip);
        FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("Portrait.SkinToLight %d verts",Count),CS,Skin,
            FIntVector(FMath::DivideAndRoundUp(Count,64),1,1));
        FTimer::Stamp(Graph,Stamp,2*I+1);
        const FIntPoint Dim(Size,Size);
        auto* Height=Graph.CreateTexture(FRDGTextureDesc::Create2D(Dim,PF_R32_FLOAT,
            FClearValueBinding::Black,TexCreate_ShaderResource|TexCreate_RenderTargetable),TEXT("Portrait.LightDepth"));
        TShaderMapRef<FFlowCasterPS> PS(Map);
        const int32 Triangles=C.Indices.Num()/3;
        if(Packet.bIndexed)
        {
            TShaderMapRef<FFlowIndexedVS> VS(Map);
            auto* Draw=Graph.AllocParameters<FFlowIndexedVS::FParameters>();
            Draw->IndexBuffer=GPU.Index(Graph);
            Draw->ProjectedIn=Graph.CreateSRV(Clip);
            Draw->RenderTargets[0]=FRenderTargetBinding(Height,ERenderTargetLoadAction::EClear);
            Graph.AddPass(RDG_EVENT_NAME("Portrait.Indexed %d tris %dx%d",Triangles,Size,Size),Draw,ERDGPassFlags::Raster,
                [Draw,VS,PS,Dim,Count,Triangles](FRHICommandList& Cmd)
                {
                    Setup(Cmd,VS,PS,Dim,true);
                    SetShaderParameters(Cmd,VS,VS.GetVertexShader(),*Draw);
                    Cmd.DrawIndexedPrimitive(Draw->IndexBuffer->GetRHI(),0,0,Count,0,Triangles,1);
                });
        }
        else
        {
            TShaderMapRef<FFlowCasterVS> VS(Map);
            auto* Draw=Graph.AllocParameters<FFlowCasterVS::FParameters>();
            Draw->CasterIndices=Graph.CreateSRV(FBuffers::Upload(Graph,TEXT("Portrait.Indices"),C.Indices,1,GPU.Indices));
            Draw->ProjectedIn=Graph.CreateSRV(Clip);
            Draw->RenderTargets[0]=FRenderTargetBinding(Height,ERenderTargetLoadAction::EClear);
            Graph.AddPass(RDG_EVENT_NAME("Portrait.Raster %d tris %dx%d",Triangles,Size,Size),Draw,ERDGPassFlags::Raster,
                [Draw,VS,PS,Dim,Triangles](FRHICommandList& Cmd)
                {
                    Setup(Cmd,VS,PS,Dim,true);
                    SetShaderParameters(Cmd,VS,VS.GetVertexShader(),*Draw);
                    Cmd.DrawPrimitive(0,Triangles,1);
                });
        }
        if(Packet.bCache)
        {
            GPU.Depth=Graph.ConvertToExternalTexture(Height);
            GPU.Rows=Pose.Rows; GPU.Key=L; GPU.Origin=Pose.Origin; GPU.Size=Size; GPU.bIndexed=Packet.bIndexed;
        }
        return Height;
    }

    template<typename T>
    static void ShadedRects(FRDGBuilder& Graph,const FGlobalShaderMap* Map,FRDGEventName&& Name,
        TShaderMapRef<T> PS,typename T::FParameters* P,FRegion Region,FRHIBlendState* Blend=nullptr)
    {
        ClearUnusedGraphResources(PS,P);
        Graph.AddPass(MoveTemp(Name),P,ERDGPassFlags::Raster,[Map,PS,P,Region,Blend](FRHICommandList& Cmd)
        {
            for(int32 I=0;I<Region.Count;++I)
                FPixelShaderUtils::DrawFullscreenPixelShader(Cmd,Map,PS,*P,Region.Bounds[I],Blend);
        });
    }

    struct FHistory
    {
        uint32 Frame=0,Revision=0;
        int32 Quality=0,Study=0;
        FIntRect Rect=FIntRect(0,0,0,0);
        FVector3f Light=FVector3f::ZeroVector;
        TRefCountPtr<IPooledRenderTarget> Target;
        FMatrix44f WorldToClip=FMatrix44f::Identity;
        TArray<FVector4f> Rows[Capacity];
        bool Matches(const FPacket& Packet,FIntRect Actual) const
        {
            if(!Target.IsValid() || Frame+1u!=GFrameNumberRenderThread || Revision!=Packet.Revision ||
               Study!=Packet.Study || Quality!=Packet.Quality || Rect!=Actual) return false;
            for(int32 I=0;I<Capacity;++I)
                if(Rows[I].Num()!=Packet.Pose[I].Rows.Num()) return false;
            return true;
        }
    };

    static FRDGTextureRef MakeLayer(FRDGBuilder& Graph,FIntPoint Dim,const TCHAR* Name)
    {
        return Graph.CreateTexture(FRDGTextureDesc::Create2D(Dim,PF_FloatRGBA,
            FClearValueBinding::Transparent,TexCreate_ShaderResource|TexCreate_RenderTargetable),Name);
    }

    static FRDGTextureRef DrawMotion(FRDGBuilder& Graph,const FGlobalShaderMap* Map,FBuffers* GPU,
        const FPacket& Packet,const FHistory& Past,const FMatrix44f& WorldToClip,const FFlowSurface& S)
    {
        const FIntPoint Dim=S.ScreenSize;
        auto* Velocity=MakeLayer(Graph,Dim,TEXT("Portrait.Motion"));
        bool bFirst=true;
        for(int32 I=0;I<Capacity;++I)
        {
            const auto& Pose=Packet.Pose[I];
            if(!Pose.Active()) continue;
            const auto& C=*Pose.Mesh;
            const int32 Count=C.Points.Num()/8,Triangles=C.Indices.Num()/3;
            auto* Clip=Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(16,2*Count),TEXT("Portrait.ClipPair"));
            TShaderMapRef<FFlowMotionCS> CS(Map);
            auto* Skin=Graph.AllocParameters<FFlowMotionCS::FParameters>();
            Skin->VertexCount=Count;
            Skin->WorldToClip=WorldToClip;
            Skin->LastClip=Past.WorldToClip;
            Skin->BindVertices=Graph.CreateSRV(Graph.RegisterExternalBuffer(GPU[I].Points,TEXT("Portrait.BindMotion")));
            Skin->JointRows=Graph.CreateSRV(PaletteBuffer(Graph,Pose.Rows));
            Skin->PreviousRows=Graph.CreateSRV(PaletteBuffer(Graph,Past.Rows[I]));
            Skin->ProjectedOut=Graph.CreateUAV(Clip);
            FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("Portrait.Reproject %d verts",Count),CS,Skin,
                FIntVector(FMath::DivideAndRoundUp(Count,64),1,1));
            TShaderMapRef<FFlowMotionVS> VS(Map);
            TShaderMapRef<FFlowMotionPS> PS(Map);
            auto* Draw=Graph.AllocParameters<FFlowMotionDraw>();
            Draw->IndexBuffer=GPU[I].Index(Graph);
            Draw->VS.ProjectedIn=Graph.CreateSRV(Clip);
            Draw->PS.SubjectID=uint32(Pose.EyeId.W);
            Draw->PS.ScreenSize=Dim;
            Draw->PS.ScreenMin=S.ScreenMin;
            Draw->PS.SceneZ=S.SceneZ;
            Draw->PS.ActorID=S.ActorID;
            Draw->RenderTargets[0]=FRenderTargetBinding(Velocity,bFirst?ERenderTargetLoadAction::EClear:ERenderTargetLoadAction::ELoad);
            bFirst=false;
            Graph.AddPass(RDG_EVENT_NAME("Portrait.Motion %d tris",Triangles),Draw,ERDGPassFlags::Raster,
                [Draw,VS,PS,Dim,Count,Triangles](FRHICommandList& Cmd)
                {
                    Setup(Cmd,VS,PS,Dim,false);
                    SetShaderParameters(Cmd,VS,VS.GetVertexShader(),Draw->VS);
                    SetShaderParameters(Cmd,PS,PS.GetPixelShader(),Draw->PS);
                    Cmd.DrawIndexedPrimitive(Draw->IndexBuffer->GetRHI(),0,0,Count,0,Triangles,1);
                });
        }
        return Velocity;
    }

    BEGIN_SHADER_PARAMETER_STRUCT(FProbeParams,)
        RDG_TEXTURE_ACCESS(Raw,ERHIAccess::CopySrc)
        RDG_TEXTURE_ACCESS(Out,ERHIAccess::CopySrc)
        RDG_TEXTURE_ACCESS(Vel,ERHIAccess::CopySrc)
    END_SHADER_PARAMETER_STRUCT()

    // Opt-in scientific readback, deliberately synchronous. Never run while
    // profiling. Preserve pre-tonemap floating point values and pixel indices.
    static void SaveProbe(FRDGBuilder& Graph,const FString& File,FRDGTextureRef Raw,
        FRDGTextureRef Out,FRDGTextureRef Vel)
    {
        auto* P=Graph.AllocParameters<FProbeParams>();
        P->Raw=Raw; P->Out=Out; P->Vel=Vel;
        const FIntPoint Dim=Raw->Desc.Extent;
        Graph.AddPass(RDG_EVENT_NAME("Portrait.TestReadback"),P,ERDGPassFlags::Readback,
            [P,File,Dim](FRHICommandListImmediate& Cmd)
            {
                FIntRect Rect(0,0,Dim.X,Dim.Y);
                TArray<FFloat16Color> A,B,C;
                Cmd.ReadSurfaceFloatData(P->Raw->GetRHI(),Rect,A,CubeFace_PosX,0,0);
                Cmd.ReadSurfaceFloatData(P->Out->GetRHI(),Rect,B,CubeFace_PosX,0,0);
                Cmd.ReadSurfaceFloatData(P->Vel->GetRHI(),Rect,C,CubeFace_PosX,0,0);
                TArray<uint8> Bytes;
                Bytes.Append(reinterpret_cast<const uint8*>(&Dim),8);
                if(A.Num()==Rect.Area() && A.Num()==B.Num() && A.Num()==C.Num())
                {
                    struct FRow { int32 Index; FFloat16Color Input,Output,Velocity; };
                    static_assert(sizeof(FRow)==28,"Probe layout is 28 bytes");
                    for(int32 K=0;K<A.Num();++K) if(A[K].B.GetFloat()>0.)
                    {
                        const FRow Pixel={K,A[K],B[K],C[K]};
                        Bytes.Append(reinterpret_cast<const uint8*>(&Pixel),sizeof(FRow));
                    }
                }
                else UE_LOG(LogTemp,Error,TEXT("PORTRAIT readback size mismatch"));
                if(!FFileHelper::SaveArrayToFile(Bytes,*File))
                    UE_LOG(LogTemp,Error,TEXT("PORTRAIT test write failed %s"),*File);
            });
    }

    struct FStudy
    {
        TMap<uint32,FHistory> Histories;
        TRefCountPtr<FRDGPooledBuffer> Ranks;

        void Run(FRDGBuilder& Graph,const FGlobalShaderMap* Map,const FSceneView& View,FBuffers* GPU,
            const FPacket& Packet,FFlowPortraitPS::FParameters* P,FRegion Regions)
        {
            const auto& S=P->Surface;
            const FIntPoint Dim=S.ScreenSize;
            const auto Local=Regions.Local(S.ScreenMin);
            const FIntRect Rect(S.ScreenMin,S.ScreenMin+Dim);
            const uint32 Key=View.GetViewKey();
            const uint32 Frame=GFrameNumberRenderThread;
            for(auto It=Histories.CreateIterator();It;++It)
                if(Frame-It.Value().Frame>12u) It.RemoveCurrent();
            auto& Past=Histories.FindOrAdd(Key);
            const FMatrix44f VP(View.ViewMatrices.GetViewProjectionMatrix());
            const bool bValid=!View.bCameraCut && Past.Matches(Packet,Rect);
            const bool bTemporal=Packet.Study>=3 && Packet.Study<=6;
            const bool bNeedVelocity=bTemporal || Packet.Debug==9 || !Packet.ProbeFile.IsEmpty();
            auto* Raw=MakeLayer(Graph,Dim,TEXT("Portrait.RawSample"));
            if(!Ranks.IsValid())
            {
                static constexpr uint32 Data[]={
#include "PortraitNoise.inl"
                };
                static_assert(UE_ARRAY_COUNT(Data)==4096);
                auto* B=CreateStructuredBuffer(Graph,TEXT("Portrait.Ranks"),4,4096,Data,sizeof(Data));
                Ranks=Graph.ConvertToExternalBuffer(B);
            }
            TShaderMapRef<FFlowSamplePS> Sample(Map);
            auto* A=Graph.AllocParameters<FFlowSamplePS::FParameters>();
            A->Surface=S;
            A->RankTile=Graph.CreateSRV(Graph.RegisterExternalBuffer(Ranks,TEXT("Portrait.Noise")));
            A->Phase=Frame&15u;
            A->RenderTargets[0]=FRenderTargetBinding(Raw,ERenderTargetLoadAction::EClear);
            ShadedRects(Graph,Map,RDG_EVENT_NAME("Portrait.Raw mode %d",Packet.Study),Sample,A,Local);
            FRDGTextureRef Motion=nullptr;
            if(bNeedVelocity && bValid) Motion=DrawMotion(Graph,Map,GPU,Packet,Past,VP,S);
            else
            {
                Motion=MakeLayer(Graph,Dim,TEXT("Portrait.NoMotion"));
                AddClearRenderTargetPass(Graph,Motion,FLinearColor::Transparent);
            }
            P->Motion=Motion; P->RawMask=Raw; P->Filtered=Raw;
            if(bTemporal)
            {
                auto* Out=MakeLayer(Graph,Dim,TEXT("Portrait.Resolved"));
                TShaderMapRef<FFlowResolvePS> Resolve(Map);
                auto* R=Graph.AllocParameters<FFlowResolvePS::FParameters>();
                R->ScreenSize=Dim; R->Study=S.Study; R->CanReuse=uint32(bValid);
                R->PreviousWeight=Packet.Weight;
                R->LightSimilarity=1.f-FMath::SmoothStep(.006f,.064f,(Past.Light-Packet.L).Size());
                R->PreviousMask=bValid?Graph.RegisterExternalTexture(Past.Target,TEXT("Portrait.History")):Raw;
                R->RawMask=Raw; R->Motion=Motion;
                R->RenderTargets[0]=FRenderTargetBinding(Out,ERenderTargetLoadAction::EClear);
                ShadedRects(Graph,Map,RDG_EVENT_NAME("Portrait.Resolve mode %d",Packet.Study),Resolve,R,Local);
                P->Filtered=Out;
            }
            if(!Packet.ProbeFile.IsEmpty()) SaveProbe(Graph,Packet.ProbeFile,Raw,P->Filtered,Motion);
            if(bNeedVelocity)
            {
                Past.WorldToClip=VP; Past.Rect=Rect; Past.Light=Packet.L; Past.Revision=Packet.Revision;
                Past.Quality=Packet.Quality; Past.Study=Packet.Study; Past.Frame=Frame;
                for(int32 I=0;I<Capacity;++I) Past.Rows[I]=Packet.Pose[I].Rows;
                Past.Target=Graph.ConvertToExternalTexture(P->Filtered);
            }
            else Histories.Remove(Key);
        }
    };

    class FView final : public FWorldSceneViewExtension
    {
    public:
        FView(const FAutoRegister& AutoRegister,UWorld* World,TSharedPtr<FGauge,ESPMode::ThreadSafe> Stats)
            : FWorldSceneViewExtension(AutoRegister,World),Gauge(MoveTemp(Stats)) {}

        virtual int32 GetPriority() const override { return 25; }
        void Set(FPacket&& Data)
        {
            check(IsInRenderingThread());
            if(!Data.IsActive() || !Data.Study) Study=FStudy();
            for(int32 I=0;I<Capacity;++I) if(!Data.Pose[I].Active()) GPU[I]=FBuffers();
            if(!Data.Lights.Enabled())
            {
                Lighting.Reset();
                Gauge->Active=0; Gauge->Draw=0; Gauge->Full=0; Gauge->Low=0; Gauge->Reuse=0;
                Gauge->ListMode=0; Gauge->KeyUS=0; Gauge->ProjectUS=0; Gauge->ListUS=0; Gauge->DirectUS=0;
            }
            Packet=MoveTemp(Data);
        }
        virtual void PreRenderViewFamily_RenderThread(FRDGBuilder& Graph,FSceneViewFamily& Family) override
        {
            if(Packet.Lights.Enabled()) Lighting.Project(Graph,Family,Packet,*Gauge);
        }
        virtual void PrePostProcessPass_RenderThread(FRDGBuilder& Graph,const FSceneView& View,
            const FPostProcessingInputs& Inputs) override
        {
            if(Packet.Lights.Enabled()) Lighting.Surface(Graph,View,Inputs,Packet,*Gauge);
            if(Packet.Lights.Enabled() && (Packet.Lights.Plate.Z==2.f ||
                (Packet.Lights.Plate.Z>=4.f && Packet.Lights.Plate.Z<=8.f))) return;
            if(!Packet.IsActive() || !Inputs.SceneTextures || !View.State || !View.IsPerspectiveProjection() ||
                View.bIsSceneCapture || View.bIsPlanarReflection || View.bIsReflectionCapture ||
                View.StereoPass!=EStereoscopicPass::eSSP_FULL || IsMobilePlatform(View.GetShaderPlatform()) ||
                View.GetFeatureLevel()<ERHIFeatureLevel::SM5) return;
            const auto& Scene=*Inputs.SceneTextures;
            const FIntRect Rect=static_cast<const FViewInfo&>(View).ViewRect;
            auto* Color=Scene->SceneColorTexture;
            if(Rect.IsEmpty() || !Color || Color->Desc.NumSamples>1 || !Scene->SceneDepthTexture ||
                !Scene->CustomDepthTexture || !Scene->CustomStencilTexture ||
                Scene->CustomDepthTexture->Desc.Extent!=Scene->SceneDepthTexture->Desc.Extent) return;
            const FRegion Regions=FRegion::Plan(Packet,View.ViewMatrices.GetViewProjectionMatrix(),Rect);
            if(!Regions.Count) return;
            RDG_EVENT_SCOPE(Graph,"FlowForge.Portrait");
            RDG_GPU_STAT_SCOPE(Graph,FlowPortrait);
            const auto* Map=GetGlobalShaderMap(View.GetFeatureLevel());
            const FVector3f L=Packet.L;
            const FVector3f YSeed=FMath::Abs(L.Z)>.99f?FVector3f(0,1,0):FVector3f(0,0,1);
            const FVector3f X=(YSeed^L).GetSafeNormal();
            const FVector3f Y=L^X;
            const int32 Sizes[]={512,768,1024,1280};
            const int32 Size=Sizes[FMath::Clamp(Packet.Quality,0,3)];

            auto* Stamp=Timer.Poll(Packet.bProfile,[this](const FTimer::FRecord& Rec,const uint32* Values)
            {
                const uint32 Seq=Gauge->Sequence.Load();
                Gauge->Sequence.Store(Seq+1);
                for(int32 J=0;J<10;++J) Gauge->Micros[J].Store(Values[J]);
                Gauge->Pixels.Store(Rec.Grid.X); Gauge->Rects.Store(Rec.Grid.Y);
                Gauge->Area.Store(Rec.Extent.X*Rec.Extent.Y);
                Gauge->Sequence.Store(Seq+2);
                UE_LOG(LogTemp,Display,TEXT("FF_INK,%u,%d,%d,%d,%d,%d,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d"),
                    Rec.Frame,Rec.Step,Rec.Extent.X,Rec.Extent.Y,Rec.Grid.X,Rec.Grid.Y,
                    Values[0],Values[1],Values[2],Values[3],Values[4],Values[5],Values[6],Values[7],Values[8],Values[9],Rec.Tag);
            });
            if(Stamp)
            {
                Stamp->Extent=Rect.Size();
                Stamp->Grid=FIntPoint(Regions.Area,Regions.Count);
                Stamp->Step=Packet.Stage;
                Stamp->Tag=Packet.Study;
            }

            FRDGTextureRef Shadow[Capacity]={},Any=nullptr;
            uint32 CastMask=0;
            FTimer::Stamp(Graph,Stamp,0);
            for(int32 I=0;I<Capacity;++I)
            {
                const auto& Body=Packet.Pose[I];
                if(!Body.Active()) FTimer::Stamp(Graph,Stamp,2*I+1);
                else
                {
                    Shadow[I]=DrawDepth(Graph,Map,GPU[I],Packet,I,X,Y,Size,Stamp);
                    Any=Shadow[I];
                    if(Packet.bMutual) CastMask|=1u<<I;
                }
                FTimer::Stamp(Graph,Stamp,2*I+2);
            }
            TShaderMapRef<FFlowPortraitPS> PS(Map);
            auto* P=Graph.AllocParameters<FFlowPortraitPS::FParameters>();
            auto& S=P->Surface;
            S.ClipToStage=FMatrix44f(View.ViewMatrices.GetInvViewProjectionMatrix());
            S.ScreenMin=Rect.Min; S.ScreenSize=Rect.Size();
            for(int32 I=0;I<Capacity;++I)
            {
                const auto& Body=Packet.Pose[I];
                S.Origins[I]=Body.Origin;
                S.EyeIds[I]=Body.EyeId;
                P->LineTints[I]=Body.Line;
                S.Style[I]=Body.Params;
                for(int32 J=0;J<MaxSolids;++J)
                {
                    P->Feet[I*MaxSolids+J]=Body.Foot[J];
                    P->Caps[I*MaxSolids+J]=Body.Cap[J];
                }
                if(!Shadow[I]) Shadow[I]=Any;
            }
            S.SideAxis=X; S.UpAxis=Y; S.KeyAxis=L;
            S.CameraPos=FVector3f(View.ViewMatrices.GetViewOrigin());
            S.AtlasInvSize=1.f/Size;
            S.Study=Packet.Study;
            S.LightA=Shadow[0]; S.LightB=Shadow[1]; S.LightC=Shadow[2]; S.LightD=Shadow[3];
            S.SceneZ=Scene->SceneDepthTexture; S.CharacterZ=Scene->CustomDepthTexture;
            S.ActorID=Scene->CustomStencilTexture;
            P->LightPower=Packet.Strength;
            P->ExposureScale=FMath::Max(static_cast<const FViewInfo&>(View).PreExposure,.0001f);
            P->ProjectionScale=float(.5*Rect.Width()*View.ViewMatrices.GetProjectionMatrix().M[0][0]);
            P->Mode=Packet.Debug;
            P->Cheap=Packet.Quality==0?1u:0u;
            P->FlatZ=Packet.FloorZ;
            P->Softness=Packet.Softness;
            P->VariableFilter=uint32(Packet.bVariable);
            P->CastMask=CastMask;
            P->Filtered=P->RawMask=P->Motion=Any;
            if(Packet.Study!=0) Study.Run(Graph,Map,View,GPU,Packet,P,Regions);
            FTimer::Stamp(Graph,Stamp,9);
            P->RenderTargets[0]=FRenderTargetBinding(Color,ERenderTargetLoadAction::ELoad);
            auto* Blend=TStaticBlendState<CW_RGB,BO_Add,BF_One,BF_SourceAlpha>::GetRHI();
            ShadedRects(Graph,Map,RDG_EVENT_NAME("Portrait.InkAndShadowPS %d rect %d px",Regions.Count,Regions.Area),
                PS,P,Regions,Blend);
            FTimer::Stamp(Graph,Stamp,10);
        }
    private:
        TSharedPtr<FGauge,ESPMode::ThreadSafe> Gauge;
        FPacket Packet;
        FBuffers GPU[Capacity];
        FTimer Timer;
        FStudy Study;
        FBeamWork Lighting;
    };

    class FSink final : public ISink
    {
    public:
        TSharedPtr<FView,ESPMode::ThreadSafe> Hook;
        virtual void Send(FPacket&& Frame) override
        {
            check(IsInGameThread());
            ENQUEUE_RENDER_COMMAND(SetPortraitPose)(
                [View=Hook,Data=MoveTemp(Frame)](FRHICommandListImmediate&) mutable { View->Set(MoveTemp(Data)); });
        }
    };

    TSharedPtr<ISink> CreateSink(UWorld* World,TSharedPtr<FGauge,ESPMode::ThreadSafe> Gauge)
    {
        auto Result=MakeShared<FSink>();
        Result->Hook=FSceneViewExtensions::NewExtension<FView>(World,Gauge);
        return Result;
    }
}
