#pragma once

#include "PortraitInternal.h"
#include "FlowBudget.h"
#include "FlowPassTimer.h"
#include "RenderGraphBlackboard.h"

class FSceneViewFamily;
class FSceneView;
struct FPostProcessingInputs;

struct FFlowLampGrid
{
    FRDGBufferSRVRef Buffer=nullptr;
    FIntPoint Cells=FIntPoint::ZeroValue;
    int32 Side=0,Path=0;
    bool bVolume=true;
    bool Active() const { return Buffer!=nullptr; }
};

struct FFlowActiveLights
{
    FRDGTextureRef Atlas=nullptr,Table=nullptr;
    uint32 Mask=0;
    FString Audit;
    int32 Medium=0;
    bool bFog=false;
    bool bPrimeFog=false;
    FVector3f Key=FVector3f::ZeroVector, Center=FVector3f::ZeroVector, Plate=FVector3f::ZeroVector;
};

// Bound to the render graph, not a process-wide singleton. A split-screen
// family shares the projection but will get independent per-view tile lists.
struct FFlowLightGraph
{
    TMap<const FSceneViewFamily*,FFlowActiveLights> Families;
    TMap<const FSceneView*,FFlowLampGrid> Grids;
    static const FFlowActiveLights* Find(FRDGBuilder& Graph,const FSceneViewFamily* Family);
};
RDG_REGISTER_BLACKBOARD_STRUCT(FFlowLightGraph);

inline const FFlowActiveLights* FFlowLightGraph::Find(FRDGBuilder& Graph,const FSceneViewFamily* Family)
{
    const auto* Light=Graph.Blackboard.Get<FFlowLightGraph>();
    return Light ? Light->Families.Find(Family) : nullptr;
}

namespace Portrait
{
    struct FFixedGPU
    {
        TSharedPtr<const FFixedMesh,ESPMode::ThreadSafe> Source;
        TRefCountPtr<FRDGPooledBuffer> VB,IB;
        FMatrix44f LocalToWorld=FMatrix44f::Identity;
        bool bKey=false,bSpots=false;
    };

    FFlowLampGrid AssignLamps(FRDGBuilder& Graph,const FSceneView& View,FRDGTextureRef Depth,
        const FFlowActiveLights& Live,const FPacket& Packet);

    struct FEmitterGPU
    {
        TSharedPtr<const FCaster,ESPMode::ThreadSafe> Source;
        TRefCountPtr<FRDGPooledBuffer> Bind,Index;
    };
    struct FBeamWork
    {
        FShadowPlanner Planner;
        TArray<FFixedGPU> Rigid;
        FEmitterGPU People[Capacity];
        FVector3f PrevKey=FVector3f::ZeroVector,PrevCenter=FVector3f::ZeroVector;
        FRHITexture* PrevMap=nullptr; // identity for cache validation only
        float PrevSize=0;
        int32 PrevKeySide=0,PrevTile=0,PrevColumns=0,PrevCount=0;
        using FTimer=FlowForgeTiming::TPassTimer<5>;
        using FPost=FlowForgeTiming::TPassTimer<3>;
        FPost Meter;
        FTimer Timer;
        void Reset();
        void Project(FRDGBuilder& Graph,FSceneViewFamily& Family,const FPacket& Packet,FGauge& Gauge);
        void Surface(FRDGBuilder& Graph,const FSceneView& View,const FPostProcessingInputs& Inputs,const FPacket& Packet,FGauge& Gauge);
    };
}
