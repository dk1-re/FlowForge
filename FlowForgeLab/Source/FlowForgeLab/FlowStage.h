#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "FlowForgeComponent.h"
#include "FlowPortrait.h"
#include "FlowStage.generated.h"

class ACameraActor;
class UFluid2DSubsystem;
class UStaticMeshComponent;
class USkeletalMeshComponent;
class UPoseableMeshComponent;
class FDuetMotion;
class IConsoleVariable;

class UProceduralMeshComponent;
class ADirectionalLight;
UCLASS()
class AFlowForgeLabMode final : public AGameModeBase
{
    GENERATED_BODY()
public:
    AFlowForgeLabMode();
    virtual void StartPlay() override;
};

UCLASS()
class AFlowStage final : public AActor
{
    GENERATED_BODY()
public:
    AFlowStage();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaTime) override;

    bool IsManual() const { return !bBatch; }
    bool ShowLegend() const { return bHelp; }
    bool ShowStats() const { return bStats; }
    int32 Page() const { return Mode; }
    bool IsActive() const;
    int32 Read(const TCHAR* Key) const;
    float TimeMS() const { return AverageMS; }
    bool IsStudy() const { return bReference; }
    bool SceneReady() const { return !bSceneMissing; }
    const UFlowForgeComponent* Mist() const { return Region; }
    int32 Path() const { return Route; }
    int32 CharacterVersion() const { return InkStage; }
    int32 InkDisplay() const { return InkDebug; }
    const UFlowPortraitComponent* GetPortrait() const { return Portrait; }
    bool InMistRun() const { return RunningMist(); }
    float FillTimeMS() const;
    bool OrbitLight() const { return bOrbitLight; }
    float PlaybackSpeed() const { return bRunning ? MotionSpeed : 0.f; }
    bool IsExploring() const { return bExplore; }
    int32 TapeMode() const { return TapeState; }
    FString ViewName() const;

private:
    UPROPERTY() TObjectPtr<APlayerController> PC;
    UPROPERTY() TObjectPtr<AFlowForgeVolume> Volume;
    UPROPERTY() TObjectPtr<UFlowForgeComponent> Region;
    UPROPERTY() TObjectPtr<ADirectionalLight> Sun;
    UPROPERTY() TObjectPtr<ADirectionalLight> CoolFill;
    UPROPERTY() TObjectPtr<ADirectionalLight> FarFill;
    TSharedPtr<class IFlowPairedFill> PairedFill;
    bool bRequestedFill=false;
    int32 FillMode=0;
    UPROPERTY() TObjectPtr<ACameraActor> ExtraEye;
    UPROPERTY() TArray<TObjectPtr<AActor>> GalleryRig;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> GalleryMeshes;
    UPROPERTY() TArray<TObjectPtr<UPoseableMeshComponent>> Players;
    UPROPERTY() TArray<TObjectPtr<UFlowForgeInteractor>> Interactors;
    TSharedPtr<FDuetMotion> DuetMotion;
    UPROPERTY() TObjectPtr<UFlowPortraitComponent> Portrait;
    double MotionOffset=0.;
    float MotionSpeed=1.f;
    int32 MotionAudit=0;
    int32 InkStage=30, InkDebug=0, InkStudy=-1, InkJump=-1, InkSwap=-1, InkCut=-1;
    bool bFixedPose=false, bProbe=false, bSlideWall=false, bQuietStats=false;
    float LightOffset=0;
    bool bOrbitLight=false;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Fixtures;
    int32 LampCount=0,LampLayout=0,LampSwitch=-1,LampOff=-1,LampTurn=-1;
    bool bLightAudit=false,bDemo=false,bUseFixtures=true;
    bool bNight=false,bSunset=false,bStillLamp=false,bLampShadows=true,bShowLamp=true;
    float LampPower=1.f,Night=0.f;
    int32 Grille=0,BeamDebug=0;
    // Optional paired run on the gallery track.
    bool bMistRun=false,bShowWake=true,bShowMist=true;
    float Backlight=1.f,WakeSource=.88f,WakeLight=1.f,WakeAlpha=1.f,MistExtinction=.005f;
    float RunFraming=1.f,RunLateral=1.f,RunHeight=0.f;
    FVector ShoeHistory[4]={};
    bool bHaveFeet[2]={};
    bool RunningMist() const { return bMistRun && (Mode==6 || Mode==7) && Test==0 && !bUseVolume; }
    void ConfigureRun();
    void UpdateRunOptics();
    void TrailStep(int32 Index,double Now,float Dt);
    int32 LastRunLens=INDEX_NONE;
    int32 RunLens(double Clock) const;
    void RunCamera(int32 Lens,double Clock,FVector A,FVector B,FVector& Eye,FVector& Target,float& Fov) const;
    void BuildFixtures();
    void UpdateFixtures(double Time);
    float PanelShift=0.f;
    bool bOpenKey=false,bGateStill=false;
    void SlideScreen(double Time);
    void LightPortraits();
    TArray<FFlowForgeObstacle> Registered;
    TArray<int32> Dumps;
    FString RecordPath, ReplayPath;
    int32 Route=3, Test=0, Quality=1, Take=0, Effect=0;
    bool bGallery=false,bExplore=false,bSolo=false,bWall=false,bRunning=true;
    bool bSaveTape=false,bLoadTape=false,bSplit=false,bCycle=false,bSunLocked=false;
    int32 PreviousAA=-1, TapeState=0;
    bool bUseVolume=false;
    double Orbit=0;
    float Scroll=1;
    FVector PrevCursor=FVector::ZeroVector;
    void BuildGallery();
    void MakeRegion();
    void SetGallery(bool On);
    void InitGallery();
    void Configure();
    void GalleryTick(double Time,float Dt);
    void Cinematic(double Time,float Dt);
    void Act(double Time,float Dt);
    void CheckScenario(double Time,float Dt);
    void GalleryInput(float Dt);
    void SwitchRoute(int32 Index);
    void ResetCamera();
    void SetSun(double Time);
    void ReadControls();
    void Lifecycle();
    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TObjectPtr<UFluid2DSubsystem> Solver;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Shapes;
    UPROPERTY() TArray<TObjectPtr<USkeletalMeshComponent>> Bodies;
    UPROPERTY() TArray<TObjectPtr<AActor>> Rig;
    mutable TMap<FName,IConsoleVariable*> Controls;
    IConsoleVariable* FindControl(const TCHAR* Key) const;
    TMap<FString,FString> Initial;
    TMap<FString,FString> Overrides;
    FVector2D LastUV = FVector2D(0.5,0.5);
    FString Folder, LastPath;
    bool bStats=false, bBatch=false, bDone=false, bHelp=true, bMoving=false, bReference=false;
    bool bCapture=false, bShotPending=false, bFreezeCamera=false, bSetClock=false, bOldFixed=false;
    bool bStarted=false, bSceneMissing=false, bHaveRig=false, bTake=false;
    int32 Frame=0, Warm=45, Step=0, Images=0, Count=0, Rate=60, Stride=1, Mode=6, LastShot=0;
    int32 Clip=0, Variant=0;
    int32 Bench=0;
    double WallMark=0, StartTick=0;
    void Metrics();
    double T=0, LastTime=0, OldDelta=0;
    float AverageMS=0;
    void Select(int32 Index);
    void Input();
    void ApplyTake();
    void Control(const TCHAR* Key, const FString& Value);
    void Set(const TCHAR* Key,int32 Value);
    void LoadOverrides();
    void Play(double Time,float DeltaTime);
    void Pulse(double Time,float DeltaTime);
    void Stroke(double Time,float DeltaTime);
    void BuildScene();
    void MoveScene(double Time,float DeltaTime);
    void Save(const FString& File);
    void Batch();
    void Finish(bool Good);
};

UCLASS()
class AFlowHUD final : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
private:
    UPROPERTY() TObjectPtr<AFlowStage> Preview;
};
