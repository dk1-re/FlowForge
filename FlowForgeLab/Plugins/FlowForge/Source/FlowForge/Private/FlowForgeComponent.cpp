#include "FlowForgeComponent.h"
#include "FlowForgeView.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "String/LexFromString.h"
#include "RenderingThread.h"

AFlowForgeVolume::AFlowForgeVolume()
{
    Region=CreateDefaultSubobject<UFlowForgeComponent>(TEXT("FlowForge"));
    SetRootComponent(Region);
}

UFlowForgeComponent::UFlowForgeComponent()
{
    InitBoxExtent(FVector(1600,900,115));
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCanEverAffectNavigation(false);
    SetHiddenInGame(true);
    ShapeColor=FColor(77,201,229);
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.TickGroup=TG_PostUpdateWork;
}

void UFlowForgeComponent::OnRegister()
{
    Super::OnRegister();
    UWorld* World=GetWorld();
    if (!Extension && World && World->IsGameWorld() && !IsRunningCommandlet() && FApp::CanEverRender())
    {
        Extension=FSceneViewExtensions::NewExtension<FFlowForgeView>(World);
        ResetFlow();
    }
}

void UFlowForgeComponent::OnUnregister()
{
    if (Extension)
    {
        ENQUEUE_RENDER_COMMAND(FlowForgeRelease)(
            [View=MoveTemp(Extension)](FRHICommandListImmediate&) mutable
            {
                View->Release();
                View.Reset();
            });
    }
    Super::OnUnregister();
}

void UFlowForgeComponent::TickComponent(float DeltaSeconds,ELevelTick TickType,FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaSeconds,TickType,TickFunction);
    if (bAutomaticStep) Advance(DeltaSeconds);
}

void UFlowForgeComponent::ApplyQuality(EFlowForgeQuality Quality)
{
    Performance=FFlowForgePerformance();
    switch(Quality)
    {
        case EFlowForgeQuality::Economy:
            Performance.Width=224;
            Performance.Downsample=3;
            Performance.Samples=10;
            Performance.LightSteps=24;
            Performance.PressureIterations=8;
            Performance.bMacCormack=false;
            break;
        case EFlowForgeQuality::High:
            Performance.Width=448;
            Performance.Samples=24;
            Performance.LightSteps=64;
            Performance.PressureIterations=16;
            break;
        case EFlowForgeQuality::Reference:
            Performance.Width=448;
            Performance.Downsample=1;
            Performance.Samples=64;
            Performance.LightSteps=96;
            Performance.PressureIterations=24;
            Performance.bBlueNoise=false;
            break;
        default: break;
    }
    CutHistory();
    ActiveDownsample=Performance.Downsample;
    BudgetFrames=0;
    FilteredCost=0;
}

void UFlowForgeComponent::Emit(const FFlowForgeSource& Source)
{
    if (Rates.Num()<FlowForge::MaxSources) Rates.Add(Source);
    else ++DroppedSources;
}

void UFlowForgeComponent::Burst(const FFlowForgeSource& Source)
{
    if (Pending.Num()<FlowForge::MaxSources) Pending.Add(Source);
    else ++DroppedSources;
}

void UFlowForgeComponent::CutHistory()
{
    ++HistoryId;
}

void UFlowForgeComponent::ResetFlow()
{
    ++Revision;
    CutHistory();
    Remainder=0.;
    SimulationStep=0;
    DroppedSources=0;
    DroppedSeconds=0;
    Pending.Reset();
    Rates.Reset();
    Integral.Reset();
    bRecording=bReplaying=false;
    Tape.Reset();
    Replay.Reset();
    Readback.Reset();
    FilteredCost=0;
    LastGpuMs=0; PassGpuMs.Reset();
    BudgetFrames=0;
    ActiveDownsample=Performance.Downsample;
}

void UFlowForgeComponent::StartRecording()
{
    ResetFlow();
    Tape=TEXT("FlowForge,1,60\n");
    bRecording=true;
}

FString UFlowForgeComponent::EndRecording()
{
    bRecording=false;
    return MoveTemp(Tape);
}

bool UFlowForgeComponent::PlayRecording(const FString& Stream)
{
    if (Stream.Len()>64*1024*1024) return false;
    TArray<FString> Lines;
    Stream.ParseIntoArrayLines(Lines,true);
    if (Lines.Num()<1 || Lines[0]!=TEXT("FlowForge,1,60")) return false;
    TMap<int32,TArray<FFlowForgeSource>> Parsed;
    for(int32 I=1; I<Lines.Num(); ++I)
    {
        TArray<FString> Row;
        Lines[I].ParseIntoArray(Row,TEXT(","),false);
        if (Row.Num()!=14) return false;
        int32 Index=0;
        FFlowForgeSource S;
        if (!LexTryParseString(Index,*Row[0]) || Index<0 || !LexTryParseString(S.Seed,*Row[13])) return false;
        double D[12];
        for(int J=0; J<12; ++J)
        {
            if (!LexTryParseString(D[J],*Row[J+1]) || !FMath::IsFinite(D[J]) || FMath::Abs(D[J])>1.e14) return false;
        }
        S.Position=FVector(D[0],D[1],D[2]);
        S.Velocity=FVector2D(D[3],D[4]);
        S.Radius=float(D[5]);
        S.Spin=float(D[6]);
        S.Expansion=float(D[7]);
        S.Density=float(D[8]);
        S.Color=FLinearColor(float(D[9]),float(D[10]),float(D[11]));
        auto& Slot=Parsed.FindOrAdd(Index);
        if (Slot.Num()>=FlowForge::MaxSources) return false;
        Slot.Add(S);
    }
    ResetFlow();
    Replay=MoveTemp(Parsed);
    bReplaying=true;
    return true;
}

void UFlowForgeComponent::ReadBackNextStep(const FString& Stem)
{
    Readback=Stem;
}

namespace
{
    void WriteStep(FString& Tape,int32 Index,const FFlowForgeSource& S)
    {
        Tape.Appendf(TEXT("%d,%.17g,%.17g,%.17g,%.17g,%.17g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%d\n"),Index,
            S.Position.X,S.Position.Y,S.Position.Z,S.Velocity.X,S.Velocity.Y,
            S.Radius,S.Spin,S.Expansion,S.Density,S.Color.R,S.Color.G,S.Color.B,S.Seed);
    }

    // Integrate the rate only over the overlap with this fixed interval. Stable array order
    // identifies an emitter. Positions are duration-weighted within the interval.
    void Integrate(TArray<FFlowForgeSource>& Integral,const FFlowForgeSource& S,int32 I,float Dt,float Weight)
    {
        if (!Integral.IsValidIndex(I))
        {
            FFlowForgeSource Value=S;
            Value.Velocity*=Dt;
            Value.Spin*=Dt;
            Value.Expansion*=Dt;
            Value.Density*=Dt;
            Integral.Add(Value);
            return;
        }
        auto& Value=Integral[I];
        Value.Position=FMath::Lerp(Value.Position,S.Position,double(Weight));
        Value.Velocity+=S.Velocity*Dt;
        Value.Radius=FMath::Lerp(Value.Radius,S.Radius,Weight);
        Value.Spin+=S.Spin*Dt;
        Value.Expansion+=S.Expansion*Dt;
        Value.Color=FMath::Lerp(Value.Color,S.Color,Weight);
        Value.Density+=S.Density*Dt;
    }
}

void UFlowForgeComponent::Advance(float DeltaSeconds)
{
    using namespace FlowForge;
    if (!Extension) { Pending.Reset(); Rates.Reset(); return; }
    FPacket Frame;
    Frame.bEnabled=bEnabled && GetVisibleFlag(); // The editor bounds stay hidden during play.
    Frame.Revision=Revision;
    Frame.HistoryId=HistoryId;
    Frame.bProfile=bProfile;
    Frame.bAdaptive=AdaptiveBudgetMs>0;
    Frame.Quality=Performance;
    Frame.Extent=FVector3f(GetScaledBoxExtent().ComponentMax(FVector(1.)));
    Frame.Floor=GetComponentLocation()-FVector(0,0,Frame.Extent.Z);
    Frame.Yaw=float(GetComponentRotation().Yaw);
    Frame.Look=Look;
    Frame.Display=Display;
    Frame.Obstacles.Append(Obstacles.GetData(),FMath::Min(Obstacles.Num(),MaxObstacles));
    if (IsValid(KeyLight) && KeyLight->GetLightComponent())
    {
        const ULightComponent* Beam=KeyLight->GetLightComponent();
        Frame.Look.Sun=(-Beam->GetForwardVector()).Rotation();
        float Lux=Beam->IsVisible() && !KeyLight->IsHidden() ? Beam->Intensity : 0.f;
        Frame.Look.Irradiance*=Beam->GetLightColor()*(Lux/FMath::Max(KeyLightReferenceLux,.001f));
    }
    if (Frame.bAdaptive || bProfile)
    {
        LastGpuMs=Extension->Microseconds.Load()*.001f;
        PassGpuMs.SetNumUninitialized(8);
        for(int32 J=0;J<8;++J) PassGpuMs[J]=Extension->Intervals[J].Load()*.001f;
    }
    if (Frame.bAdaptive && LastGpuMs>0 && Frame.bEnabled)
    {
        FilteredCost=FilteredCost>0 ? FMath::Lerp(FilteredCost,LastGpuMs,.08f) : LastGpuMs;
        if (++BudgetFrames>=60)
        {
            if (FilteredCost>1.15f*AdaptiveBudgetMs) ++ActiveDownsample;
            else if (FilteredCost<.65f*AdaptiveBudgetMs) --ActiveDownsample;
            ActiveDownsample=FMath::Clamp(ActiveDownsample,1,4);
            BudgetFrames=0;
        }
        Frame.Quality.Downsample=ActiveDownsample;
    }
    else ActiveDownsample=Frame.Quality.Downsample;

    if (!Frame.bEnabled)
    {
        Pending.Reset();
        Integral.Reset();
        Remainder=0.;
    }
    else if (!bPaused && FMath::IsFinite(DeltaSeconds) && DeltaSeconds>0)
    {
        const double Span=FMath::Min(double(DeltaSeconds),MaxSteps*TickSeconds);
        DroppedSeconds+=float(FMath::Max(0.,double(DeltaSeconds)-Span-1.e-8));
        double Left=Span;
        while (Left>1.e-8 && Frame.Changes.Num()<MaxSteps)
        {
            double Slice=FMath::Min(Left,TickSeconds-Remainder);
            Left-=Slice;
            Remainder+=Slice;
            if (!bReplaying)
            {
                int32 Slot=0;
                const float Fraction=float(Slice/FMath::Max(Remainder,1.e-12));
                for (const auto* Set : {&Emitters,&Rates})
                {
                    for (const auto& Rate : *Set)
                    {
                        if (Slot>=MaxSources) { ++DroppedSources; break; }
                        Integrate(Integral,Rate,Slot++,float(Slice),Fraction);
                    }
                }
            }
            if (Remainder+1.e-8<TickSeconds) break;
            Remainder=0.;
            FStep& Step=Frame.Changes.AddDefaulted_GetRef();
            Step.Index=SimulationStep++;
            if (bReplaying)
            {
                if (const auto* Saved=Replay.Find(Step.Index)) Step.Inputs=*Saved;
            }
            else
            {
                Step.Inputs=MoveTemp(Pending);
                for (const auto& I : Integral)
                    if (Step.Inputs.Num()<MaxSources) Step.Inputs.Add(I);
                    else ++DroppedSources;
                if (bRecording)
                    for(const auto& S : Step.Inputs) WriteStep(Tape,Step.Index,S);
            }
            Pending.Reset();
            Integral.Reset();
        }
    }
    Rates.Reset();
    Frame.Step=SimulationStep;
    Frame.Readback=MoveTemp(Readback);
    ENQUEUE_RENDER_COMMAND(FlowForgeSubmit)(
        [View=Extension,Data=MoveTemp(Frame)](FRHICommandListImmediate&) mutable
        {
            View->Submit(MoveTemp(Data));
        });
}

UFlowForgeInteractor::UFlowForgeInteractor()
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.TickGroup=TG_PostPhysics;
}

void UFlowForgeInteractor::TickComponent(float DeltaSeconds,ELevelTick TickType,FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaSeconds,TickType,TickFunction);
    if (bAutomaticTrack && GetOwner())
        Track(GetOwner()->FindComponentByClass<USkeletalMeshComponent>(),DeltaSeconds);
}

void UFlowForgeInteractor::Track(USkeletalMeshComponent* Mesh,float DeltaSeconds)
{
    TrackSkinned(Mesh,DeltaSeconds);
}

void UFlowForgeInteractor::TrackSkinned(USkinnedMeshComponent* Mesh,float DeltaSeconds)
{
    if (!IsValid(Volume) || !Volume->Region || DeltaSeconds<=0 || (!Mesh && !GetOwner()))
    {
        bValid=false;
        return;
    }
    UFlowForgeComponent* Zone=Volume->Region;
    const FVector Base=Mesh ? Mesh->GetComponentLocation() : GetOwner()->GetActorLocation();
    FVector Position[]={Base,Base,Base};
    bool Feet=Mesh && Mesh->DoesSocketExist(LeftFoot) && Mesh->DoesSocketExist(RightFoot);
    if (Feet)
    {
        Position[1]=Mesh->GetSocketLocation(LeftFoot);
        Position[2]=Mesh->GetSocketLocation(RightFoot);
    }
    const float Floor=float(Zone->GetComponentLocation().Z-Zone->GetScaledBoxExtent().Z);
    for(int I=0; I<(Feet ? 3 : 1); ++I)
    {
        FVector Delta=Position[I]-Previous[I];
        Previous[I]=Position[I];
        if (!bValid || Delta.SizeSquared()>FMath::Square(200.) || Zone->bPaused) continue;
        const float Height=float(Position[I].Z)-Floor;
        if (Height>2*Zone->GetScaledBoxExtent().Z || Height<-50) continue;
        const float Contact=I==0 ? 1.f : 1.f-FMath::SmoothStep(5.f,51.f,Height);
        const FVector2D V=FVector2D(Delta)/FMath::Max(double(DeltaSeconds),.001);
        const float Speed=FMath::Min(float(V.Size()),850.f);
        if (Speed<1 || Contact<=0) continue;
        FFlowForgeSource S;
        S.Position=Position[I]-Delta*.5;
        S.Position.Z=Floor+1.;
        S.Radius=I==0 ? CapsuleRadius*1.20f : CapsuleRadius*.78f;
        S.Density=bDye ? (I==0 ? .0068f : .022f)*Speed*Contact : 0;
        S.Color=Tint;
        if (bStir)
        {
            S.Velocity=V.GetSafeNormal()*double(Speed*Contact*(I==0 ? 5.2f : 3.2f));
            S.Spin=I==0 ? 0.f : (I==1 ? -9.2f : 9.2f)*Speed*Contact;
            S.Expansion=(I==0 ? 2.1f : .75f)*Speed*Contact;
        }
        S.Seed=I+101;
        if (bDye || bStir) Zone->Emit(S);
    }
    bValid=true;
}
