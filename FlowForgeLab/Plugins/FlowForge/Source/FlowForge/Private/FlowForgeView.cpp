#include "FlowForgeView.h"

#include "DataDrivenShaderPlatformInfo.h"
#include "GlobalShader.h"
#include "Misc/FileHelper.h"
#include "HAL/IConsoleManager.h"
#include "PostProcess/PostProcessInputs.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"
#include "RenderGraphUtils.h"
#include "SceneRendering.h"

DECLARE_GPU_STAT_NAMED(FlowForge, TEXT("FlowForge"));
static TAutoConsoleVariable<int32> CVarFFTrace(TEXT("r.FlowForge.TraceViews"),0,
    TEXT("Log view keys, history decisions and field updates. Diagnostic use only."),ECVF_RenderThreadSafe);

void FlowForge::DumpRGBA(FRDGBuilder& Graph,FRDGTextureRef Texture,const FString& File)
{
    // Intentional sync point used only for automated numerical validation. Never called by the profiler.
    check(Texture->Desc.Format==PF_FloatRGBA);
    AddReadbackTexturePass(Graph,RDG_EVENT_NAME("FlowForge.ValidationReadback"),Texture,
        [Texture,File](FRHICommandListImmediate& RHICmd)
        {
            TArray<FFloat16Color> Pixels;
            const FIntPoint Size=Texture->Desc.Extent;
            RHICmd.ReadSurfaceFloatData(Texture->GetRHI(),FIntRect(FIntPoint::ZeroValue,Size),Pixels,CubeFace_PosX,0,0);
            TArray<uint8> Bytes;
            const int32 Header[]={Size.X,Size.Y,4,16};
            Bytes.Append((const uint8*)Header,sizeof(Header));
            Bytes.Append((const uint8*)Pixels.GetData(),Pixels.Num()*sizeof(FFloat16Color));
            if (Pixels.Num()==Size.X*Size.Y && FFileHelper::SaveArrayToFile(Bytes,*File))
            { UE_LOG(LogTemp,Display,TEXT("FF_DUMP %dx%d %s"),Size.X,Size.Y,*File); }
            else
            { UE_LOG(LogTemp,Error,TEXT("FF_DUMP failed %s"),*File); }
        });
}

void FFlowForgeView::Submit(FlowForge::FPacket&& NewPacket)
{
    check(IsInRenderingThread());
    if (!NewPacket.bEnabled)
    {
        Release();
        return;
    }
    // Preserve queued one-shot inputs if there was no rendering hook last frame (e.g. minimized).
    // Limit backlog to avoid a recovery spiral when restoring the window.
    if (Packet.Revision==NewPacket.Revision && !Packet.Changes.IsEmpty())
    {
        const int32 Keep=FMath::Min(Packet.Changes.Num(),FlowForge::MaxSteps-NewPacket.Changes.Num());
        if (Keep>0) NewPacket.Changes.Insert(Packet.Changes.GetData()+Packet.Changes.Num()-Keep,Keep,0);
    }
    Packet=MoveTemp(NewPacket);
}

void FFlowForgeView::Release()
{
    check(IsInRenderingThread());
    Fields=FlowForge::FFields();
    Histories.Reset();
    Packet=FlowForge::FPacket();
    LastAdvance=MAX_uint64;
    LastLogged=0;
    Microseconds.Store(0);
    for(auto& Interval:Intervals) Interval.Store(0);
}

void FFlowForgeView::PrePostProcessPass_RenderThread(FRDGBuilder& Graph,const FSceneView& View,
    const FPostProcessingInputs& Inputs)
{
    using namespace FlowForge;
    if (!Packet.bEnabled || !Inputs.SceneTextures || !View.State || !View.IsPerspectiveProjection() ||
        View.bIsSceneCapture || View.bIsPlanarReflection || View.bIsReflectionCapture ||
        View.StereoPass!=EStereoscopicPass::eSSP_FULL || IsMobilePlatform(View.GetShaderPlatform()) ||
        View.GetFeatureLevel()<ERHIFeatureLevel::SM5) return;
    const FIntRect Rect=static_cast<const FViewInfo&>(View).ViewRect;
    FRDGTextureRef Color=(*Inputs.SceneTextures)->SceneColorTexture;
    FRDGTextureRef Depth=(*Inputs.SceneTextures)->SceneDepthTexture;
    if (Rect.IsEmpty() || !Color || !Depth || Color->Desc.NumSamples!=1 || Depth->Desc.NumSamples!=1 ||
        Color->Desc.IsTextureArray() || Depth->Desc.Extent.X<Rect.Max.X || Depth->Desc.Extent.Y<Rect.Max.Y) return;

    const double Start=Packet.bProfile ? FPlatformTime::Seconds() : 0.;
    const bool First=LastAdvance!=GFrameCounterRenderThread;
    const uint32 ViewKey=View.GetViewKey();
    if (First)
    {
        LastAdvance=GFrameCounterRenderThread;
        for(auto It=Histories.CreateIterator(); It; ++It)
            if (GFrameNumberRenderThread-It.Value().Frame>120) It.RemoveCurrent();
    }
    RDG_EVENT_SCOPE(Graph,"FlowForge %dx%d",Rect.Width(),Rect.Height());
    RDG_GPU_STAT_SCOPE(Graph,FlowForge);
    FSample* Meter=Timer.Poll(First && (Packet.bProfile || Packet.bAdaptive),
        [this](const FSample& Record,const uint32* US)
        {
            uint32 Total=0;
            for (int I=0; I<8; ++I) { Total+=US[I]; Intervals[I].Store(US[I]); }
            Microseconds.Store(Total);
            if (Packet.bProfile)
                UE_LOG(LogTemp,Display,TEXT("FF_GPU,%u,%d,%d,%d,%d,%d,%d,%u,%u,%u,%u,%u,%u,%u,%u,%u"),
                    Record.Frame,Record.Step,Record.Extent.X,Record.Extent.Y,Record.Grid.X,Record.Grid.Y,Record.Tag,
                    US[0],US[1],US[2],US[3],US[4],US[5],US[6],US[7],Total);
        });
    FTimer::Stamp(Graph,Meter,0);
    // Changes are removed exactly once, irrespective of how many viewports consume the result.
    FSimulation Sim=AdvanceFields(Graph,View,Packet,Fields,Meter);
    if (Meter)
    {
        Meter->Extent=Rect.Size();
        Meter->Grid=Sim.Grid;
        Meter->Tag=Sim.Count;
        Meter->Step=Packet.Step;
    }
    if (LastLogged!=Packet.Revision)
    {
        LastLogged=Packet.Revision;
        UE_LOG(LogTemp,Display,TEXT("FF_VIEW id=%u revision=%u rect=%dx%d grid=%dx%d obstacles=%d quality=%d div=%d"),
            ViewKey,LastLogged,Rect.Width(),Rect.Height(),Sim.Grid.X,Sim.Grid.Y,Packet.Obstacles.Num(),
            Packet.Quality.Samples,Packet.Quality.Downsample);
    }
    FHistory& History=Histories.FindOrAdd(ViewKey);
    if (CVarFFTrace.GetValueOnRenderThread()!=0)
    {
        UE_LOG(LogTemp,Display,TEXT("FF_STATE,%u,%u,%d,%d,%d,%d,%d,%d,%d,%d"),
            GFrameNumberRenderThread,ViewKey,Packet.Step,Sim.Count,Rect.Width(),Rect.Height(),int32(First),
            History.Extent.X,History.Extent.Y,int32(View.bCameraCut));
    }
    DrawMist(Graph,View,Rect,Color,Depth,Packet,Sim,History,Meter);
    FTimer::Stamp(Graph,Meter,8);
    if (Packet.bProfile && First)
    {
        UE_LOG(LogTemp,Display,TEXT("FF_GRAPH,%u,%d,%.1f"),
            GFrameNumberRenderThread,Packet.Step,(FPlatformTime::Seconds()-Start)*1.e6);
    }
    Packet.Readback.Reset();
}
