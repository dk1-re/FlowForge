#pragma once

#include "FlowForgeComponent.h"
#include "FlowPassTimer.h"
#include "SceneViewExtension.h"
#include "RenderTargetPool.h"

namespace FlowForge
{
    constexpr int32 MaxSources = 16;
    constexpr int32 MaxObstacles = 48;
    constexpr int32 MaxSteps = 4;
    constexpr double TickSeconds = 1./60.;

    struct FStep
    {
        int32 Index = 0;
        TArray<FFlowForgeSource> Inputs;
    };

    // Immutable game-thread snapshot. No actors, components or dynamic materials cross the queue.
    struct FPacket
    {
        uint32 Revision = 0, HistoryId = 0;
        int32 Step = 0;
        FVector Floor = FVector::ZeroVector;
        FVector3f Extent = FVector3f(1);
        float Yaw = 0.f;
        FFlowForgeLook Look;
        FFlowForgePerformance Quality;
        EFlowForgeDisplay Display = EFlowForgeDisplay::Composite;
        TArray<FFlowForgeObstacle> Obstacles;
        TArray<FStep> Changes;
        bool bEnabled = false, bProfile = false, bAdaptive = false;
        FString Readback;
    };

    struct FFields
    {
        TRefCountPtr<IPooledRenderTarget> Velocity, Dye, Pressure, Height, Wisps, Wake, Bricks;
        FVector3f WakeBounds = FVector3f::ZeroVector;
        FIntPoint Grid = FIntPoint::ZeroValue;
        uint32 Revision = 0;
        uint32 ObstacleKey = 0;
        FVector3f Bounds = FVector3f::ZeroVector;
    };

    struct FHistory
    {
        TRefCountPtr<IPooledRenderTarget> Radiance, Geometry;
        uint32 Frame = 0, HistoryId = 0, Revision = 0;
        FIntRect Rect = FIntRect(0,0,0,0);
        FIntPoint Extent = FIntPoint::ZeroValue;
        FMatrix Projection = FMatrix::Identity;
        FVector Translation = FVector::ZeroVector;
        FVector Eye = FVector::ZeroVector;
        FVector Sun = FVector::ZeroVector;
        FVector3f Energy = FVector3f::ZeroVector;
        int32 Step = 0;
        int32 Style = -1;
    };

    struct FSimulation
    {
        FRDGTextureRef Velocity = nullptr, Dye = nullptr, Height = nullptr;
        FRDGTextureRef Pressure = nullptr, Divergence = nullptr, Wisps = nullptr;
        FIntPoint Grid = FIntPoint::ZeroValue;
        FVector2f Cell = FVector2f::ZeroVector;
        int32 Count = 0;
        FRDGTextureRef Wake = nullptr;
        FVector3f WakeBounds = FVector3f::ZeroVector;
    };

    // ClearFields/Advection, Injection, Pressure, Density, Light cache, Scatter, Temporal, Resolve
    using FTimer = FlowForgeTiming::TPassTimer<9>;
    using FSample = FTimer::FRecord;
    void DumpRGBA(FRDGBuilder& Graph,FRDGTextureRef Texture,const FString& File);
    FSimulation AdvanceFields(FRDGBuilder& Graph,const FSceneView& View,FPacket& Packet,FFields& Fields,FSample* Meter);
    void DrawMist(FRDGBuilder& Graph,const FSceneView& View,const FIntRect& Rect,FRDGTextureRef SceneColor,
        FRDGTextureRef Depth,const FPacket& Packet,const FSimulation& Sim,FHistory& Previous,FSample* Meter);
}

class FFlowForgeView final : public FWorldSceneViewExtension
{
public:
    FFlowForgeView(const FAutoRegister& AutoRegister,UWorld* World)
        : FWorldSceneViewExtension(AutoRegister,World) {}

    // Render thread only.
    void Submit(FlowForge::FPacket&& NewPacket);
    void Release();
    virtual void PrePostProcessPass_RenderThread(FRDGBuilder& Graph,const FSceneView& View,
        const FPostProcessingInputs& Inputs) override;

    // Render to game thread, no query waits.
    TAtomic<uint32> Microseconds {0};
    TAtomic<uint32> Intervals[8]{};
private:
    FlowForge::FPacket Packet;
    FlowForge::FFields Fields;
    TMap<uint32,FlowForge::FHistory> Histories;
    FlowForge::FTimer Timer;
    uint64 LastAdvance = MAX_uint64;
    uint32 LastLogged = 0;
};
