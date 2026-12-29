#include "FlowStage.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Engine/Canvas.h"
#include "EngineUtils.h"
#include "Fluid2DSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "IRenderCaptureProvider.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "RHI.h"
#include "DynamicRHI.h"

AFlowForgeLabMode::AFlowForgeLabMode()
{
    DefaultPawnClass=nullptr;
    HUDClass=AFlowHUD::StaticClass();
}

void AFlowForgeLabMode::StartPlay()
{
    Super::StartPlay();
    GetWorld()->SpawnActor<AFlowStage>();
}

AFlowStage::AFlowStage()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PrePhysics;
    RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

IConsoleVariable* AFlowStage::FindControl(const TCHAR* Key) const
{
    const FName Name(Key);
    if(auto** Existing=Controls.Find(Name)) return *Existing;
    auto* CV=IConsoleManager::Get().FindConsoleVariable(*(FString(TEXT("r.Fluid2DSample."))+Key));
    if(CV) Controls.Add(Name,CV);
    return CV;
}

int32 AFlowStage::Read(const TCHAR* Key) const
{
    if(auto* CV=FindControl(Key)) return CV->GetInt();
    return -1;
}

bool AFlowStage::IsActive() const
{
    return Mode>=6 ? (Route==3 ? (Region && Region->bEnabled) : Route!=0 && Read(TEXT("Enable"))==1) : Read(TEXT("Enable"))==1;
}

void AFlowStage::Control(const TCHAR* Key,const FString& Value)
{
    if(auto* CV=FindControl(Key))
    {
        if(!Initial.Contains(Key)) Initial.Add(Key,CV->GetString());
        CV->SetWithCurrentPriority(*Value);
    }
    else
    {
        UE_LOG(LogTemp,Error,TEXT("FLOW_VARIABLE unknown control '%s'"),Key);
    }
}

void AFlowStage::Set(const TCHAR* Key,int32 Value)
{
    Control(Key,FString::FromInt(Value));
}

void AFlowStage::LoadOverrides()
{
    const TCHAR* Keys[]={
        TEXT("SimWidth"),TEXT("PressureIterations"),TEXT("ComputeSolver"),TEXT("DemoEmitter"),
        TEXT("NoiseForce"),TEXT("NoiseStrength"),TEXT("NoiseSpeed"),TEXT("NoiseScale"),
        TEXT("MotionForce"),TEXT("MotionForceBlend"),TEXT("MotionForceMasked"),TEXT("MotionInkStrength"),
        TEXT("DepthMask"),TEXT("MaskInkStrength"),TEXT("MaskDepthBias"),TEXT("MaskShowModel"),
        TEXT("Palette"),TEXT("BlurIterations"),TEXT("DyeDissipation"),TEXT("DyeIntensity"),
        TEXT("VelocityDissipation"),TEXT("Distortion"),TEXT("SceneAccum"),TEXT("SceneAccumThreshold"),
        TEXT("SceneAccumStrength"),TEXT("BrightnessForce"),TEXT("BrightnessStrength"),TEXT("Enable"),
        TEXT("Fixed60"),TEXT("StencilGroups"),TEXT("MaxInk"),TEXT("Profile")
    };
    for(const TCHAR* Key:Keys)
    {
        FString Value;
        const FString Token=FString(TEXT("Flow"))+Key+TEXT("=");
        if(FParse::Value(FCommandLine::Get(),*Token,Value) && Value.IsNumeric())
            Overrides.Add(Key,Value);
    }
}

void AFlowStage::BeginPlay()
{
    Super::BeginPlay();
    const TCHAR* Cmd=FCommandLine::Get();
    FParse::Value(Cmd,TEXT("FlowMode="),Mode);
    FParse::Value(Cmd,TEXT("FlowBench="),Bench);
    Bench=FMath::Clamp(Bench,0,36000);
    FParse::Value(Cmd,TEXT("FlowRecord="),Count);
    FParse::Value(Cmd,TEXT("FlowWarm="),Warm);
    FParse::Value(Cmd,TEXT("FlowRate="),Rate);
    FParse::Value(Cmd,TEXT("FlowStride="),Stride);
    FParse::Value(Cmd,TEXT("FlowStart="),Clip);
    const bool bStyleSet=FParse::Value(Cmd,TEXT("FlowStyle="),Variant);
    bCapture=FParse::Param(Cmd,TEXT("FlowCapture"));
    bFreezeCamera=FParse::Param(Cmd,TEXT("FlowStatic"));
    bStats=FParse::Param(Cmd,TEXT("FlowStats"));
    bReference=FParse::Param(Cmd,TEXT("FlowReference"));
    if(FParse::Param(Cmd,TEXT("FlowShot"))) Count=1;
    Count=FMath::Clamp(Count,0,12000);
    Warm=FMath::Clamp(Warm,4,3000);
    Clip=FMath::Clamp(Clip,0,7200);
    Rate=FMath::Clamp(Rate,15,120);
    Stride=FMath::Clamp(Stride,1,600);
    bBatch=Count>0 || bCapture || Bench>0;
    bTake=FParse::Param(Cmd,TEXT("FlowTake")) || (!bBatch && !FParse::Param(Cmd,TEXT("FlowRaw")));
    if(!bStyleSet) Variant=bTake && (Mode==1 || Mode==2)?1:0;
    Variant=FMath::Clamp(Variant,0,1);
    bHelp=(bBatch?FParse::Param(Cmd,TEXT("FlowHUD")):!FParse::Param(Cmd,TEXT("FlowClean")));
    if(!FParse::Value(Cmd,TEXT("FlowOut="),Folder))
        Folder=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("FlowForgeLab"));
    Folder=FPaths::ConvertRelativePathToFull(Folder);
    FPaths::NormalizeDirectoryName(Folder);
    if(!IFileManager::Get().MakeDirectory(*Folder,true) && !IFileManager::Get().DirectoryExists(*Folder))
    {
        UE_LOG(LogTemp,Error,TEXT("FLOW_OUTPUT cannot create %s"),*Folder);Finish(false);return;
    }
    PC=GetWorld()->GetFirstPlayerController();
    Solver=GEngine?GEngine->GetEngineSubsystem<UFluid2DSubsystem>():nullptr;
    if(!PC||!Solver||Read(TEXT("Enable"))<0)
    {
        UE_LOG(LogTemp,Error,TEXT("FLOW_START plugin or controller unavailable"));
        Finish(false);return;
    }
    if(bBatch)
    {
        bOldFixed=FApp::UseFixedTimeStep();
        OldDelta=FApp::GetFixedDeltaTime();
        FApp::SetFixedDeltaTime(1.0/double(Rate));
        FApp::SetUseFixedTimeStep(true);
        bSetClock=true;
    }
    Camera=GetWorld()->SpawnActor<ACameraActor>();
    Camera->SetActorLocationAndRotation(FVector(-760,0,110),FRotator::ZeroRotator);
    UCameraComponent* Lens=Camera->GetCameraComponent();
    Lens->bConstrainAspectRatio=false;
    Lens->SetFieldOfView(54.0f);
    auto& PP=Lens->PostProcessSettings;
    PP.bOverride_AutoExposureMethod=true;
    PP.AutoExposureMethod=AEM_Manual;
    PP.bOverride_AutoExposureBias=true;
    PP.AutoExposureBias=0;
    PP.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    PP.AutoExposureApplyPhysicalCameraExposure=false;
    PP.bOverride_VignetteIntensity=true;
    PP.VignetteIntensity=0;
    PC->bAutoManageActiveCameraTarget=false;
    PC->SetViewTarget(Camera);
    if(!bBatch)
    {
        PC->bShowMouseCursor=true;
        FInputModeGameAndUI Setup;
        Setup.SetHideCursorDuringCapture(false);
        Setup.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        PC->SetInputMode(Setup);
    }
    ReadControls();
    LoadOverrides();
    Select(Mode);
    if(bBatch) Set(TEXT("Enable"),0);
    UE_LOG(LogTemp,Display,TEXT("FLOW_START plugin=UEFluid2DSample ref=7da7ad0 mode=%d rate=%d warm=%d record=%d start=%d stride=%d"),Mode,Rate,Warm,Count,Clip,Stride);
}

void AFlowStage::EndPlay(const EEndPlayReason::Type Reason)
{
    PairedFill.Reset();
    if(Portrait) { Portrait->Disable(); Portrait->ClearSubjects(); Portrait=nullptr; }
    if(bSetClock)
    {
        FApp::SetFixedDeltaTime(OldDelta);
        FApp::SetUseFixedTimeStep(bOldFixed);
    }
    if(PreviousAA>=0)
        if(auto* AA=IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod")))
            AA->SetWithCurrentPriority(PreviousAA);
    for(auto& Pair:Initial)
        if(auto* CV=FindControl(*Pair.Key)) CV->SetWithCurrentPriority(*Pair.Value);
    Super::EndPlay(Reason);
}

void AFlowStage::ApplyTake()
{
    // Presets modify only upstream runtime controls. -FlowRaw and ordinary
    // batch capture bypass them. Command-line overrides always take priority.
    const TCHAR* Keys[]={TEXT("NoiseStrength"),TEXT("DyeDissipation"),TEXT("DyeIntensity"),
        TEXT("MaskInkStrength"),TEXT("MotionInkStrength"),TEXT("MaskShowModel"),TEXT("Distortion")};
    for(const TCHAR* Key:Keys)
    {
        if(const FString* Original=Initial.Find(Key)) Control(Key,*Original);
    }
    if(Mode==0 && Variant==1)
    {
        Control(TEXT("DyeDissipation"),TEXT("0.995"));
        Control(TEXT("NoiseStrength"),TEXT("24"));
        Control(TEXT("DyeIntensity"),TEXT("1.3"));
    }
    if(Mode==1 && Variant==1)
    {
        Control(TEXT("DyeDissipation"),TEXT("0.986"));
        Control(TEXT("DyeIntensity"),TEXT("1.2"));
    }
    if(Mode==2)
    {
        Control(TEXT("DyeDissipation"),TEXT("0.992"));
        Control(TEXT("NoiseStrength"),TEXT("28"));
        Control(TEXT("DyeIntensity"),TEXT("1.75"));
    }
    if(Mode==3)
    {
        Control(TEXT("MaskShowModel"),TEXT("1"));
        Control(TEXT("MaskInkStrength"),TEXT("0.018"));
        Control(TEXT("MotionInkStrength"),TEXT("0.14"));
        Control(TEXT("Distortion"),TEXT("0.012"));
        Control(TEXT("NoiseStrength"),TEXT("18"));
    }
    if(Mode==4)
    {
        Control(TEXT("MaskShowModel"),TEXT("1"));
        Control(TEXT("MaskInkStrength"),TEXT("0.014"));
        Control(TEXT("MotionInkStrength"),TEXT("0.10"));
        Control(TEXT("Distortion"),TEXT("0.014"));
        Control(TEXT("NoiseStrength"),TEXT("22"));
        Control(TEXT("DyeIntensity"),TEXT("1.6"));
    }
    if(Mode==5)
    {
        Control(TEXT("MaskShowModel"),TEXT("1"));
        Control(TEXT("MaskInkStrength"),TEXT("0.027"));
        Control(TEXT("MotionInkStrength"),TEXT("0.26"));
        Control(TEXT("Distortion"),TEXT("0.012"));
        Control(TEXT("NoiseStrength"),TEXT("16"));
        Control(TEXT("DyeDissipation"),TEXT("0.981"));
        Control(TEXT("DyeIntensity"),TEXT("0.74"));
    }
}

void AFlowStage::Select(int32 Index)
{
    TapeState=0;
    Mode=FMath::Clamp(Index,0,11);
    T=LastTime=0;
    Step=0;
    bMoving=false;
    Set(TEXT("Enable"),1);
    Set(TEXT("ResetId"),Read(TEXT("ResetId"))+1);
    Set(TEXT("Profile"),Bench>0?1:0);
    Set(TEXT("DemoEmitter"),Mode==0?1:0);
    Set(TEXT("Fixed60"),0);
    Set(TEXT("StencilGroups"),0);
    Set(TEXT("MaxInk"),0);
    Set(TEXT("Palette"),Mode==4?1:0);
    if(Mode==3 || Mode==4 || Mode==5)
    {
        BuildScene();
        MoveScene(0,0);
    }
    else Camera->SetActorLocationAndRotation(FVector(-760,0,110),FRotator::ZeroRotator);
    for(auto& Object:Shapes) Object->SetVisibility(Mode==3 || Mode==4);
    for(int32 I=0;I<Bodies.Num();++I)
    {
        const bool bVisible=(Mode==3 || Mode==4 || (Mode==5 && I==2));
        Bodies[I]->SetVisibility(bVisible);
        Bodies[I]->bPauseAnims=!bVisible;
        if(bVisible) Bodies[I]->SetPosition(0.f,false);
    }
    for(auto& Object:Rig) Object->SetActorHiddenInGame(Mode<3 || Mode>=6);
    if(Mode>=6)
    {
        BuildGallery();
        SetGallery(true);
        InitGallery();
    }
    else
    {
        auto& PP=Camera->GetCameraComponent()->PostProcessSettings;
        PP.bOverride_ColorContrast=PP.bOverride_ColorSaturation=PP.bOverride_BloomIntensity=false;
        PP.AutoExposureBias=0; PP.VignetteIntensity=0;
        SetGallery(false);
        if(bTake) ApplyTake();
    }
    for(auto& Pair:Overrides) Control(*Pair.Key,Pair.Value);
    if(PC && PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
    UE_LOG(LogTemp,Display,TEXT("FLOW_MODE index=%d solver=%d grid=%d passes=%d palette=%d emitter=%d"),Mode,Read(TEXT("ComputeSolver")),Read(TEXT("SimWidth")),Read(TEXT("PressureIterations")),Read(TEXT("Palette")),Read(TEXT("DemoEmitter")));
}

void AFlowStage::Tick(float DeltaTime)
{
    StartTick=FPlatformTime::Seconds();
    Super::Tick(DeltaTime);
    if(bDone || !PC || !Solver) return;
    AverageMS=FMath::Lerp(AverageMS,DeltaTime*1000.f,.06f);
    ++Frame;
    if(!bBatch)
    {
        Input();
        const float Dt=FMath::Clamp(DeltaTime,.0001f,.1f);
        if(Mode>=6) GalleryInput(Dt);
        if(Mode<6 || bRunning)
        {
            if(Mode>=6)
            {
                const float SimStep=Dt*MotionSpeed;
                T+=SimStep;
                Play(T,SimStep);
            }
            else
            {
                Play(T,Dt);
                T+=Dt;
            }
            ++Step;
        }
        else if (Region) Region->Advance(0.f);
        return;
    }
    if(Frame<Warm) return;
    if(!bStarted)
    {
        bStarted=true;
        Set(TEXT("Enable"),Mode>=6 ? int32(Route==1 || Route==2) :
            (Overrides.Contains(TEXT("Enable"))?FCString::Atoi(*Overrides[TEXT("Enable")]):1));
    }
    const float Speed=Mode>=6?MotionSpeed:1.f;
    T=double(Step)*Speed/double(Rate);
    Play(T,Speed/float(Rate));
    if(Bench>0) Metrics();
    Batch();
    ++Step;
}

void AFlowStage::Input()
{
    auto Press=[&](const FKey& K){return PC->WasInputKeyJustPressed(K);};
    if(Press(EKeys::Escape)) { FPlatformMisc::RequestExit(false);return; }
    if(Press(EKeys::H)) bHelp=!bHelp;
    if(Press(EKeys::G)) bStats=!bStats;
    if(Press(EKeys::Tab))
    {
        Select(Mode>=6 ? 3 : 6);
        return;
    }
    if(Press(EKeys::F9)) Save(FString::Printf(TEXT("FlowForge-%s-%d"),*FDateTime::Now().ToString(),Frame));
    const FKey Keys[]={ EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six };
    for(int32 I=0;I<UE_ARRAY_COUNT(Keys);++I)
    {
        if(Press(Keys[I]))
        {
            Variant=bTake && (I==1 || I==2)?1:0;
            Select(I+(Mode>=6?6:0));
            return;
        }
    }
    if(Press(EKeys::R)) { Select(Mode); return; }
    if(Mode>=6) return;
    if(Press(EKeys::V))
    {
        Variant=1-Variant;
        Select(Mode);
    }
    if(Press(EKeys::P)) Set(TEXT("Palette"),1-Read(TEXT("Palette")));
    if(Press(EKeys::SpaceBar)) Set(TEXT("Enable"),IsActive()?0:1);
    if(Press(EKeys::C)) Set(TEXT("ComputeSolver"),1-Read(TEXT("ComputeSolver")));
    if(Press(EKeys::N)) Set(TEXT("NoiseForce"),1-Read(TEXT("NoiseForce")));
    if(Press(EKeys::M)) Set(TEXT("MotionForce"),1-Read(TEXT("MotionForce")));
    if(!IsActive()) { bMoving=false;return; }
    if(Press(EKeys::E)) PC->ConsoleCommand(TEXT("Fluid2DSample.TestExplosion"),true);
    FVector2D UV;
    if(UFluid2DSubsystem::GetMouseViewportUV(this,UV) && UV.X>=0 && UV.X<=1 && UV.Y>=0 && UV.Y<=1)
    {
        const FLinearColor Dye=FLinearColor::MakeFromHSV8(uint8(FMath::Fmod(T*31.0+129.0,255.0)),218,255);
        if(Press(EKeys::LeftMouseButton)) Solver->AddExplosion(UV,.137f,315.f,.66f,Dye,.92f);
        if(PC->IsInputKeyDown(EKeys::LeftMouseButton)||PC->IsInputKeyDown(EKeys::RightMouseButton))
        {
            if(bMoving) Solver->AddImpulse(LastUV,UV,.018f,Dye,.35f);
            LastUV=UV;
            bMoving=true;
        }
        else bMoving=false;
    }
    else bMoving=false;
}

void AFlowStage::Play(double Time,float DeltaTime)
{
    if(Mode>=6) { GalleryTick(Time,DeltaTime); return; }
    if(Mode>=3) MoveScene(Time,DeltaTime);
    if(!IsActive()) return;
    if(Mode==1) Pulse(Time,DeltaTime);
    if(Mode==2) Stroke(Time,DeltaTime);
    LastTime=Time;
}

void AFlowStage::Pulse(double Time,float DeltaTime)
{
    // Fire exactly once on each crossing, including on a variable-rate frame.
    auto Crossed=[this,Time](double At,double Period)
    {
        if(Step==0) return At==0.;
        return FMath::FloorToInt((Time-At+1.e-7)/Period) > FMath::FloorToInt((LastTime-At+1.e-7)/Period);
    };
    // Variant 0 triggers the upstream console example without changing any of its arguments.
    if(Variant==0)
    {
        if(Crossed(0.,2.25))
        {
            PC->ConsoleCommand(TEXT("Fluid2DSample.TestExplosion"),true);
            UE_LOG(LogTemp,Display,TEXT("FLOW_COMMAND Fluid2DSample.TestExplosion step=%d"),Step);
        }
        return;
    }
    struct FClick { double At, U, V; float Radius, Strength; FLinearColor Tint; };
    const FClick Pattern[]={
        {0.,.32,.51,.164f,370.f,FLinearColor(.005f,.76f,1.f)},
        {.44,.68,.49,.164f,382.f,FLinearColor(1.f,.12f,.019f)},
        {1.32,.51,.36,.119f,322.f,FLinearColor(1.f,.61f,.06f)},
        {1.75,.48,.64,.123f,314.f,FLinearColor(.29f,.02f,1.f)},
        {2.64,.51,.50,.234f,520.f,FLinearColor(.1f,.83f,.7f)},
        {4.09,.26,.57,.178f,410.f,FLinearColor(.76f,.026f,.21f)},
        {4.48,.75,.44,.212f,380.f,FLinearColor(.012f,.32f,1.f)},
        {5.58,.5,.49,.255f,539.f,FLinearColor(.91f,.53f,.04f)}
    };
    for(const FClick& Hit:Pattern)
    {
        if(Crossed(Hit.At,7.5))
            Solver->AddExplosion(FVector2D(Hit.U,Hit.V),Hit.Radius,Hit.Strength,.73f,Hit.Tint,1.55f);
    }
}

void AFlowStage::Stroke(double Time,float DeltaTime)
{
    // These positions are virtual mouse drags passed to the original public API.
    const int32 Paths=Variant==1?3:2;
    for(int32 I=0;I<Paths;++I)
    {
        auto Pointer=[&](double TimeS)
        {
            const double P=TimeS*1.64+I*UE_TWO_PI/Paths;
            if(Variant==1)
            {
                const double A=TimeS*1.8+I*UE_TWO_PI/Paths;
                const double R=.226+.105*FMath::Cos(3.0*TimeS);
                return FVector2D(.5+R*.65*FMath::Cos(A)+.12*FMath::Cos(.75*TimeS),
                                 .5+R*FMath::Sin(A)+.062*FMath::Sin(1.7*TimeS));
            }
            return FVector2D(.50+.293*FMath::Sin(P),.5+.218*FMath::Sin(2.*P+.35)+.088*FMath::Cos(P*.5));
        };
        const FLinearColor Colors[]={FLinearColor(.011f,.48f,1.f),FLinearColor(1.f,.148f,.029f),FLinearColor(.45f,.02f,.82f)};
        Solver->AddImpulse(Pointer(Time-DeltaTime),Pointer(Time),.019f,Colors[I],.44f);
    }
}

void AFlowStage::Save(const FString& File)
{
    LastPath=FPaths::Combine(Folder,File+TEXT(".png"));
    FScreenshotRequest::RequestScreenshot(LastPath,false,false,false);
    LastShot=Frame;
    ++Images;
    bShotPending=bBatch;
}

void AFlowStage::Metrics()
{
    const double Now=FPlatformTime::Seconds();
    const double Wall=WallMark>0 ? (Now-WallMark)*1.e6 : 0.;
    WallMark=Now;
    // The RHI total and draw count come back asynchronously. Use per-run distributions,
    // never subtract a specific frame's plugin timestamp from these values.
    const uint32 Cycles=RHIGetGPUFrameCycles();
    UE_LOG(LogTemp,Display,TEXT("FF_FRAME,%d,%u,%d,%.1f,%.1f,%.1f"),
        Step,uint32(GFrameCounter),GNumDrawCallsRHI[0],FPlatformTime::ToSeconds(Cycles)*1.e6,Wall,(Now-StartTick)*1.e6);
}

void AFlowStage::Batch()
{
    if(Bench>0)
    {
        if(Step>=Clip+Bench+24) Finish(true);
        return;
    }
    if(bShotPending)
    {
        if(FScreenshotRequest::IsScreenshotRequested() || IFileManager::Get().FileSize(*LastPath)<64)
        {
            if(Frame-LastShot>=FMath::Max(Stride,3)) Finish(false);
            return;
        }
        bShotPending=false;
        if(Images>=Count){ Finish(true);return; }
    }
    if(Step<Clip) return;
    if(bCapture)
    {
        if(Step==Clip)
        {
            if(!IRenderCaptureProvider::IsAvailable()||!GEngine->GameViewport||!GEngine->GameViewport->Viewport)
            {Finish(false);return;}
            IRenderCaptureProvider::Get().CaptureFrame(GEngine->GameViewport->Viewport,0,FPaths::Combine(Folder,TEXT("FlowForgeLab.rdc")));
        }
        if(Step>Clip+12 && IFileManager::Get().FileSize(*FPaths::Combine(Folder,TEXT("FlowForgeLab.rdc")))>1024)
            Finish(true);
        if(Step>Clip+400) Finish(false);
        return;
    }
    if(Step>Clip+Stride*Images) { Finish(false);return; }
    if(Step==Clip+Stride*Images)
        Save(FString::Printf(TEXT("Frame-%05d"),Images));
}

void AFlowStage::Finish(bool Good)
{
    if(bDone) return;
    bDone=true;
    if(Good && Region && bSaveTape)
    {
        Good=FFileHelper::SaveStringToFile(Region->EndRecording(),*RecordPath,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }
    if(Region && Mode>=6)
    {
        UE_LOG(LogTemp,Display,TEXT("FF_END steps=%d dropped_s=%.7f dropped_inputs=%d scale=%d"),Region->SimulationStep,Region->DroppedSeconds,Region->DroppedSources,Region->ActiveDownsample);
    }
    if(bBatch && Good) UFlowPortraitComponent::ReportDevice();
    if(Good) Good=FFileHelper::SaveStringToFile(TEXT("complete\n"),*FPaths::Combine(Folder,TEXT("complete.txt")));
    if(Good)
    {
        UE_LOG(LogTemp,Display,TEXT("FLOW_DONE success frames=%d images=%d"),Frame,Images);
    }
    else
    {
        UE_LOG(LogTemp,Error,TEXT("FLOW_DONE failure frame=%d images=%d path=%s"),Frame,Images,*LastPath);
    }
    if(bBatch) FPlatformMisc::RequestExitWithStatus(false,Good?0:4);
}
