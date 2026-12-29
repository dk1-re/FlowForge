#include "FlowLantern.h"
#include "GlobalShader.h"
#include "DataDrivenShaderPlatformInfo.h"
#include "RenderGraphUtils.h"
#include "SceneRendering.h"
#include "ShaderParameterStruct.h"

class FFlowLightGridCS final : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FFlowLightGridCS);
    SHADER_USE_PARAMETER_STRUCT(FFlowLightGridCS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float>,ZSource)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,GridLamps)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint2>,GridOut)
        SHADER_PARAMETER(FIntPoint,GridStart)
        SHADER_PARAMETER(FIntPoint,GridPixels)
        SHADER_PARAMETER(FIntPoint,GridSize)
        SHADER_PARAMETER(FVector3f,GridOrigin)
        SHADER_PARAMETER(FVector3f,GridRight)
        SHADER_PARAMETER(FVector3f,GridUp)
        SHADER_PARAMETER(FVector3f,GridForward)
        SHADER_PARAMETER(FVector2f,GridDeviceZ)
        SHADER_PARAMETER(uint32,GridAll)
        SHADER_PARAMETER(uint32,GridLimit)
        SHADER_PARAMETER(uint32,GridSide)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    { return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5) && !IsMobilePlatform(P.Platform); }
};
IMPLEMENT_GLOBAL_SHADER(FFlowLightGridCS,"/Plugin/FlowForge/Private/LightGrid.usf","AssignLightsCS",SF_Compute);

namespace Portrait
{
    static FIntRect ProjectLamp(const FLamp& Lamp,const FMatrix& VP,FIntPoint Pixels)
    {
        // Enclose the finite cone with a circumscribed dodecagon. If the
        // apex or any corner intersects the near plane, keep the entire view.
        FVector2D Min(1.e9,1.e9),Max(-1.e9,-1.e9);
        const double Reach=Lamp.Position.W;
        const double Radius=Reach/(Lamp.Right.W*FMath::Cos(UE_DOUBLE_PI/12.));
        const FVector A(Lamp.Position.X,Lamp.Position.Y,Lamp.Position.Z);
        const FVector F(Lamp.Forward.X,Lamp.Forward.Y,Lamp.Forward.Z);
        const FVector X(Lamp.Right.X,Lamp.Right.Y,Lamp.Right.Z);
        const FVector Y(Lamp.Up.X,Lamp.Up.Y,Lamp.Up.Z);
        for(int32 I=-1;I<12;++I)
        {
            const double Theta=I*UE_DOUBLE_PI/6.;
            const FVector P=I<0?A:A+F*Reach+(X*FMath::Cos(Theta)+Y*FMath::Sin(Theta))*Radius;
            const auto H=VP.TransformPosition(P);
            if(H.W<=FMath::Max(1.f,GNearClippingPlane)) return FIntRect(FIntPoint::ZeroValue,Pixels);
            const FVector2D Screen(.5+.5*H.X/H.W,.5-.5*H.Y/H.W);
            Min.X=FMath::Min(Min.X,Screen.X); Min.Y=FMath::Min(Min.Y,Screen.Y);
            Max.X=FMath::Max(Max.X,Screen.X); Max.Y=FMath::Max(Max.Y,Screen.Y);
        }
        auto Pixel=[](double T,int32 N){ return FMath::FloorToInt(FMath::Clamp(T,-1.,2.)*N); };
        FIntRect R(Pixel(Min.X,Pixels.X)-2,Pixel(Min.Y,Pixels.Y)-2,Pixel(Max.X,Pixels.X)+3,Pixel(Max.Y,Pixels.Y)+3);
        R.Clip(FIntRect(FIntPoint::ZeroValue,Pixels));
        return R;
    }

    struct FTwinList { uint32 Bits,Info; };
    static_assert(sizeof(FTwinList)==8);
    static FRDGBufferRef BuildOnCPU(FRDGBuilder& Graph,const FPacket& Packet,const FMatrix& VP,FIntPoint Pixels,FIntPoint Cells,int32 Side)
    {
        TArray<FTwinList> Data;
        Data.AddZeroed(Cells.X*Cells.Y);
        const auto& Rig=Packet.Lights;
        for(int32 I=0;I<Rig.Lamps.Num();++I)
        {
            if(!(Rig.EnabledMask&(1u<<I))) continue;
            FIntRect Area=ProjectLamp(Rig.Lamps[I],VP,Pixels);
            if(Area.IsEmpty()) continue;
            const int32 EndX=FMath::DivideAndRoundUp(Area.Max.X,Side),EndY=FMath::DivideAndRoundUp(Area.Max.Y,Side);
            for(int32 Y=Area.Min.Y/Side;Y<EndY;++Y)
            for(int32 X=Area.Min.X/Side;X<EndX;++X)
                Data[Y*Cells.X+X].Bits|=1u<<I;
        }
        for(auto& Cell:Data)
        {
            const uint32 Count=FMath::CountBits(uint64(Cell.Bits));
            Cell.Info=Count|(Count<<5);
            if(Count>uint32(Rig.MaxList)) { Cell.Bits=Rig.EnabledMask; Cell.Info|=3072u; }
            Cell.Bits|=Cell.Bits<<16;
        }
        return CreateStructuredBuffer(Graph,TEXT("Lantern.HostLists"),sizeof(FTwinList),Data.Num(),Data.GetData(),Data.Num()*sizeof(FTwinList));
    }

    // Predict overlap at roughly mid-range without a GPU feedback stall.
    // Compare RMS separation of the cross-section centers with the RMS
    // radii. This can only select a slower method. No light is rejected here.
    static bool IsClustered(const FLighting& Rig)
    {
        FVector3f Sum=FVector3f::ZeroVector;
        float Squares=0,RadiusSquares=0;
        int32 N=0;
        for(int32 I=0;I<Rig.Lamps.Num();++I)
        {
            if(!(Rig.EnabledMask&(1u<<I))) continue;
            const auto& L=Rig.Lamps[I];
            const float Travel=.48f*L.Position.W;
            const auto Point=FVector3f(L.Position)-Rig.Center+FVector3f(L.Forward)*Travel;
            Sum+=Point;
            Squares+=Point.SizeSquared();
            RadiusSquares+=FMath::Square(Travel/L.Right.W);
            ++N;
        }
        return N>1 && Squares-Sum.SizeSquared()/N < RadiusSquares*.64f;
    }

    FFlowLampGrid AssignLamps(FRDGBuilder& Graph,const FSceneView& View,FRDGTextureRef Depth,
        const FFlowActiveLights& Live,const FPacket& Packet)
    {
        FFlowLampGrid Out;
        const auto& Rig=Packet.Lights;
        const int32 Count=int32(FMath::CountBits(uint64(Live.Mask)));
        const bool bAuto=Rig.Lists==4;
        const bool bOverlap=bAuto && Count>=4 && IsClustered(Rig);
        // One to three lights cannot amortize the dispatch. At four lights
        // the surface can benefit even when the longer air list does not.
        Out.Path=bAuto?((Count<4 || (bOverlap && Count<8))?0:3):Rig.Lists;
        Out.bVolume=bAuto?(Count>=8 && !bOverlap):Rig.Lists!=5;
        if(bAuto && Rig.Plate.Z>=6.f && Rig.Plate.Z<=8.f)
        {
            Out.Path=3; Out.bVolume=true;
        }
        if(!Out.Path || !Live.Mask) return Out;
        const FIntRect Rect=static_cast<const FViewInfo&>(View).ViewRect;
        const FMatrix VP=View.ViewMatrices.GetViewProjectionMatrix();
        const FMatrix& Projection=View.ViewMatrices.GetProjectionMatrix();
        Out.Side=Out.Path==2?8:16;
        Out.Cells=FIntPoint::DivideAndRoundUp(Rect.Size(),Out.Side);
        if(Out.Path==1)
        {
            Out.Buffer=Graph.CreateSRV(BuildOnCPU(Graph,Packet,VP,Rect.Size(),Out.Cells,Out.Side));
            return Out;
        }
        auto* Buffer=Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FTwinList),Out.Cells.X*Out.Cells.Y),
            TEXT("Lantern.FrustumLists"));
        auto Column=[&](int32 K){ return FVector3f(float(VP.M[0][K]),float(VP.M[1][K]),float(VP.M[2][K])); };
        TShaderMapRef<FFlowLightGridCS> CS(GetGlobalShaderMap(View.GetFeatureLevel()));
        auto* P=Graph.AllocParameters<FFlowLightGridCS::FParameters>();
        P->GridOut=Graph.CreateUAV(Buffer);
        P->ZSource=Depth;
        P->GridLamps=Live.Table;
        P->GridStart=Rect.Min; P->GridPixels=Rect.Size();
        P->GridSize=Out.Cells;
        P->GridOrigin=FVector3f(View.ViewMatrices.GetViewOrigin());
        P->GridRight=Column(0); P->GridUp=Column(1); P->GridForward=Column(3);
        P->GridDeviceZ=FVector2f(float(Projection.M[2][2]),float(Projection.M[3][2]));
        P->GridAll=Live.Mask; P->GridLimit=Rig.MaxList; P->GridSide=Out.Side;
        FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("Lantern.Assign %dx%d cells side%d",Out.Cells.X,Out.Cells.Y,Out.Side),
            CS,P,FIntVector(Out.Cells.X,Out.Cells.Y,1));
        Out.Buffer=Graph.CreateSRV(Buffer);
        return Out;
    }
}
