#include "FlowStage.h"
#include "FlowPairedFill.h"
#include "GalleryGeometry.h"
#include "DuetMotion.h"
#include "FlowPortrait.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "TextureCompiler.h"
#include "ShaderCompiler.h"
#endif

#include "Animation/AnimSequence.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture.h"
#include "EngineUtils.h"
#include "Fluid2DSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

void AFlowStage::ReadControls()
{
    const TCHAR* Cmd=FCommandLine::Get();
    // Double-clicking the game or pressing Play in the gallery starts the
    // fusion. An explicit legacy scene and unattended captures remain opt-in.
    bMistRun=FParse::Param(Cmd,TEXT("MistRun")) || (!bBatch &&
        !FCString::Stristr(Cmd,TEXT("FlowMode=")) && !FParse::Param(Cmd,TEXT("DuskDemo")) &&
        !FParse::Param(Cmd,TEXT("FlowRaw")) && !FParse::Param(Cmd,TEXT("ClassicGallery")));
    if(bMistRun)
    {
        if(!FParse::Value(Cmd,TEXT("FlowMode="),Mode)) Mode=7;
        MotionOffset=Mode==7?-1.36:1.38;
        if(!bBatch && Mode==7) Take=28;
        bHelp=FParse::Param(Cmd,TEXT("FlowHUD"));
        bShowWake=!FParse::Param(Cmd,TEXT("NoWake"));
        bShowMist=!FParse::Param(Cmd,TEXT("NoMist"));
        FParse::Value(Cmd,TEXT("WakeSource="),WakeSource);
        WakeSource=FMath::Clamp(WakeSource,0.f,6.f);
        FParse::Value(Cmd,TEXT("RunFraming="),RunFraming);
        FParse::Value(Cmd,TEXT("RunLateral="),RunLateral);
        FParse::Value(Cmd,TEXT("RunHeight="),RunHeight);
        FParse::Value(Cmd,TEXT("RunRim="),Backlight);
        Backlight=FMath::Clamp(Backlight,0.f,5.f);
    }
    FParse::Value(Cmd,TEXT("DuetStart="),MotionOffset);
    FParse::Value(Cmd,TEXT("DuetRate="),MotionSpeed);
    MotionSpeed=FMath::Clamp(MotionSpeed,.125f,1.f);
    FParse::Value(Cmd,TEXT("DuetAudit="),MotionAudit);
    FParse::Value(Cmd,TEXT("ForgePath="),Route);
    FParse::Value(Cmd,TEXT("ForgeQuality="),Quality);
    FParse::Value(Cmd,TEXT("ForgeTake="),Take);
    FParse::Value(Cmd,TEXT("InkStage="),InkStage);
    FParse::Value(Cmd,TEXT("InkDebug="),InkDebug);
    InkStage=FMath::Clamp(InkStage,16,30);
    bDemo=!bMistRun && InkStage>=30 && (FParse::Param(Cmd,TEXT("DuskDemo")) ||
        (!bBatch && !FParse::Param(Cmd,TEXT("Night")) && !FParse::Param(Cmd,TEXT("Day")) &&
            !FParse::Param(Cmd,TEXT("Sunset")) && !FParse::Param(Cmd,TEXT("FlowRaw"))));
    if(bDemo && !FParse::Param(Cmd,TEXT("Day"))) Grille=1;
    FParse::Value(Cmd,TEXT("Grille="),Grille);
    Grille=FMath::Clamp(Grille,0,6);
    bOpenKey=FParse::Param(Cmd,TEXT("NoKeyMap"));
    bGateStill=FParse::Value(Cmd,TEXT("PanelShift="),PanelShift);
    FParse::Value(Cmd,TEXT("BeamDebug="),BeamDebug);
    BeamDebug=FMath::Clamp(BeamDebug,0,9);
    bNight=FParse::Param(Cmd,TEXT("Night")) || (bMistRun && !FParse::Param(Cmd,TEXT("Day")));
    bSunset=bDemo || FParse::Param(Cmd,TEXT("Sunset"));
    LampCount=bNight || bSunset?(InkStage>=30?(bMistRun?6:4):1):0;
    if(!bBatch && LampCount==0)
    {
        LampCount=bMistRun?6:4;
        bUseFixtures=false;
    }
    if(FParse::Value(Cmd,TEXT("Lamps="),LampCount)) bUseFixtures=true;
    if(LampCount>16) UE_LOG(LogTemp,Warning,TEXT("FF_LIMIT maximum light count 16, requested %d"),LampCount);
    LampCount=FMath::Clamp(LampCount,0,16);
    if(bMistRun) LampLayout=8;
    FParse::Value(Cmd,TEXT("LampLayout="),LampLayout);
    FParse::Value(Cmd,TEXT("LampMask="),LampSwitch);
    FParse::Value(Cmd,TEXT("LampOff="),LampOff);
    FParse::Value(Cmd,TEXT("LampTurn="),LampTurn);
    FParse::Value(Cmd,TEXT("LampPower="),LampPower);
    bStillLamp=FParse::Param(Cmd,TEXT("LampFixed"));
    bLampShadows=!FParse::Param(Cmd,TEXT("LampNoShadow"));
    bShowLamp=!FParse::Param(Cmd,TEXT("LampHide"));
    InkDebug=FMath::Clamp(InkDebug,0,10);
    FParse::Value(Cmd,TEXT("InkHistory="),InkStudy);
    FParse::Value(Cmd,TEXT("InkJump="),InkJump);
    FParse::Value(Cmd,TEXT("InkSwap="),InkSwap);
    FParse::Value(Cmd,TEXT("InkCut="),InkCut);
    bFixedPose=FParse::Param(Cmd,TEXT("InkFreeze"));
    bSlideWall=FParse::Param(Cmd,TEXT("InkSlide"));
    bQuietStats=FParse::Param(Cmd,TEXT("InkNoProfile"));
    FillMode=FParse::Param(Cmd,TEXT("ForgeNativeFill"))?-1:(FParse::Param(Cmd,TEXT("ForgePair"))?1:0);
    bProbe=FParse::Param(Cmd,TEXT("InkProbe")) && !Bench;
    bLightAudit=FParse::Param(Cmd,TEXT("LampAudit")) && !Bench;
    if(InkDebug>0) InkStage=FMath::Max(20,InkStage);
    if(InkDebug>=7 && InkStudy<=0) InkStudy=6;
    bOrbitLight=FParse::Param(Cmd,TEXT("InkOrbit"));
    UE_LOG(LogTemp,Display,TEXT("PORTRAIT stage=%d debug=%d orbit=%d"),InkStage,InkDebug,int(bOrbitLight));
    FParse::Value(Cmd,TEXT("ForgeCase="),Test);
    FParse::Value(Cmd,TEXT("ForgeDisplay="),Effect);
    Route=FMath::Clamp(Route,0,3);
    Quality=FMath::Clamp(Quality,0,3);
    Effect=FMath::Clamp(Effect,0,13);
    int32 AAMethod=0;
    if(FParse::Value(Cmd,TEXT("ForgeAA="),AAMethod))
    {
        if(auto* AA=IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod")))
        {
            PreviousAA=AA->GetInt();
            AA->SetWithCurrentPriority(AAMethod==4?4:FMath::Clamp(AAMethod,0,2));
            UE_LOG(LogTemp,Display,TEXT("FF_AA method=%d"),AA->GetInt());
        }
    }
    bUseVolume=FParse::Param(Cmd,TEXT("ForgeUseVolume"));
    bSplit=FParse::Param(Cmd,TEXT("ForgeSplit"));
    bCycle=FParse::Param(Cmd,TEXT("ForgeLife"));
    if(bCycle || bSplit || FParse::Param(Cmd,TEXT("ForgeTrace")))
    {
        if(auto* Trace=IConsoleManager::Get().FindConsoleVariable(TEXT("r.FlowForge.TraceViews")))
            Trace->SetWithCurrentPriority(1);
    }
    bSolo=FParse::Param(Cmd,TEXT("ForgeSolo"));
    bSunLocked=FParse::Param(Cmd,TEXT("ForgeSunLocked"));
    bSaveTape=FParse::Param(Cmd,TEXT("ForgeRecord"));
    RecordPath=FPaths::Combine(Folder,TEXT("Input.csv"));
    bLoadTape=FParse::Value(Cmd,TEXT("ForgeReplay="),ReplayPath);
    FString List;
    if (FParse::Value(Cmd,TEXT("ForgeDump="),List))
    {
        TArray<FString> Tokens;
        List.ParseIntoArray(Tokens,TEXT("+"));
        for(const auto& Token : Tokens) if (Token.IsNumeric()) Dumps.Add(FCString::Atoi(*Token));
    }
}

void AFlowStage::MakeRegion()
{
    Volume=nullptr;
    for(TActorIterator<AFlowForgeVolume> It(GetWorld()); It; ++It)
        if(IsValid(*It)) { Volume=*It; break; }
    if (!Volume) Volume=GetWorld()->SpawnActor<AFlowForgeVolume>();
    if (!Volume) { bSceneMissing=true; Finish(false); return; }
    Region=Volume->Region;
    Region->bAutomaticStep=false;
    Region->bEnabled=false;
    if(!bUseVolume)
    {
        Volume->SetActorLocation(FVector(0,0,115));
        Region->SetBoxExtent(FParse::Param(FCommandLine::Get(),TEXT("ForgeInset"))?FVector(426,251,115):FVector(1600,900,115));
    }
    if(bMistRun && !bUseVolume && !FParse::Param(FCommandLine::Get(),TEXT("ForgeInset")))
    {
        // Enough headroom for the light cones to reach the hanging pendants.
        Volume->SetActorLocation(FVector(0,0,177));
        Region->SetBoxExtent(FVector(1600,900,177));
    }
    Region->SetVisibility(true);
    Region->KeyLight=Sun;
    for(auto& Driver : Interactors) Driver->Volume=Volume;
}

void AFlowStage::BuildGallery()
{
    if(bGallery) return;
    bGallery=true;
    ForgeSet::FGallery Geometry;
    Geometry.Build();
    Registered=Geometry.Blocks;
    auto Layer=[&](const TCHAR* Style,const TCHAR* Name,const ForgeSet::FMesh& Mesh,bool Shadow)
    {
        FString Path=FString::Printf(TEXT("/Game/Forge/M_Flow%s.M_Flow%s"),Style,Style);
        UMaterialInterface* Mat=LoadObject<UMaterialInterface>(nullptr,*Path);
        if(!Mat)
        {
            UE_LOG(LogTemp,Error,TEXT("FLOW_STAGE missing %s. Run the FlowMaterials commandlet."),*Path);
            bSceneMissing=true;
            return;
        }
#if WITH_EDITOR
        Mat->EnsureIsComplete();
#endif
        auto* Component=NewObject<UProceduralMeshComponent>(this,FName(Name));
        Component->SetupAttachment(RootComponent);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetCastShadow(Shadow);
        Component->SetMaterial(0,Mat);
        Mesh.Upload(*Component);
        Component->RegisterComponent();
        GalleryMeshes.Add(Component);
        UE_LOG(LogTemp,Display,TEXT("FF_GEOMETRY %s triangles=%d"),Name,Mesh.Indices.Num()/3);
    };
    Layer(TEXT("Stone"),TEXT("Atrium"),Geometry.Stone,true);
    Layer(TEXT("Brass"),TEXT("Meridian"),Geometry.Brass,false);
    Layer(TEXT("Glow"),TEXT("Lanterns"),Geometry.Glow,false);
    Layer(TEXT("Sky"),TEXT("Evening"),Geometry.Sky,false);
    Layer(TEXT("Stone"),TEXT("Partition"),Geometry.Wall,true);
    Layer(TEXT("Brass"),TEXT("PartitionTrim"),Geometry.WallTrim,false);
    if(bSceneMissing) { Finish(false); return; }
    GalleryMeshes[0]->CreateDynamicMaterialInstance(0);
    GalleryMeshes[1]->CreateDynamicMaterialInstance(0);
    for(int K=0;K<2;K++)
    {
        const TCHAR* Name=K?TEXT("Astra"):TEXT("Ellen");
        FString Path=FString::Printf(TEXT("/Game/Duet/SK_%s.SK_%s"),Name,Name);
        auto* Body=LoadObject<USkeletalMesh>(nullptr,*Path);
        if(!Body)
        {
            UE_LOG(LogTemp,Error,TEXT("FLOW_STAGE missing %s. Run the local cast import."),*Path);
            bSceneMissing=true; Finish(false); return;
        }
#if WITH_EDITOR
        // A newly imported skinned asset may still have a temporary vertex
        // factory or fallback resources. Do not create and cache those MIDs.
        FAssetCompilingManager::Get().FinishAllCompilation();
        if(GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
        FlushRenderingCommands();
#endif
        // One-time barrier, before creating the dynamic instances. In the
        // editor the mesh can be ready while some of its maps still use the
        // asynchronous compilation placeholder. Never wait on the play loop.
        TArray<UTexture*> Art;
        for(const FSkeletalMaterial& Slot:Body->GetMaterials())
        {
            if(!Slot.MaterialInterface) continue;
#if WITH_EDITOR
            Slot.MaterialInterface->EnsureIsComplete();
#endif
            TArray<UTexture*> Referenced;
            Slot.MaterialInterface->GetUsedTextures(Referenced,EMaterialQualityLevel::High,true,ERHIFeatureLevel::SM5,true);
            for(auto* Texture:Referenced)
                if(Texture && Texture->GetOutermost()->GetName().StartsWith(TEXT("/Game/Duet/"))) Art.AddUnique(Texture);
        }
#if WITH_EDITOR
        FTextureCompilingManager::Get().FinishCompilation(Art);
#endif
        for(auto* Texture:Art)
        {
            Texture->WaitForPendingInitOrStreaming();
#if WITH_EDITOR
            if(Texture->IsDefaultTexture())
            {
                UE_LOG(LogTemp,Error,TEXT("PORTRAIT placeholder texture %s"),*Texture->GetName());
                bSceneMissing=true; Finish(false); return;
            }
#endif
        }
        UE_LOG(LogTemp,Display,TEXT("PORTRAIT maps ready actor=%s count=%d"),Name,Art.Num());
        auto* Runner=NewObject<UPoseableMeshComponent>(this,FName(Name));
        Runner->SetupAttachment(RootComponent);
        Runner->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Runner->SetMobility(EComponentMobility::Movable);
        Runner->SetSkinnedAssetAndUpdate(Body);
        Runner->SetBoundsScale(1.42f);
        Runner->RegisterComponent();
        for(int J=0;J<Runner->GetNumMaterials();++J) Runner->CreateDynamicMaterialInstance(J);
        Players.Add(Runner);
        auto* Driver=NewObject<UFlowForgeInteractor>(this);
        Driver->bAutomaticTrack=false;
        Driver->Tint=K ? FLinearColor(.078f,.53f,1.08f) : FLinearColor(1.5f,.24f,.042f);
        Driver->RegisterComponent();
        Interactors.Add(Driver);
    }
#if WITH_EDITOR
    FAssetCompilingManager::Get().FinishAllCompilation();
    if(GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
#endif
#if WITH_EDITOR
    // FinishAllCompilation only covers submitted work. UE 5.6 can defer
    // submits until a material's first draw, so request the missing maps.
    UMaterialInterface::SubmitRemainingJobsForWorld(GetWorld());
    if(GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
    FlushRenderingCommands();
#endif
    Portrait=NewObject<UFlowPortraitComponent>(this,TEXT("AtriumPortraits"));
    Portrait->bAutomaticSubmit=false;
    Portrait->RegisterComponent();
    const TCHAR* Cmd=FCommandLine::Get();
    FParse::Value(Cmd,TEXT("InkCrop="),Portrait->CropMode);
    FParse::Value(Cmd,TEXT("InkSoftness="),Portrait->Softness);
    FParse::Value(Cmd,TEXT("InkWeight="),Portrait->HistoryWeight);
    Portrait->bIndexed=!FParse::Param(Cmd,TEXT("InkLinear"));
    Portrait->bCacheDepth=!FParse::Param(Cmd,TEXT("InkNoCache"));
    Portrait->bCastAcross=!FParse::Param(Cmd,TEXT("InkNoCast"));
    Portrait->bEnvironment=!FParse::Param(Cmd,TEXT("InkNoEnv"));
    Portrait->bVariableFilter=!FParse::Param(Cmd,TEXT("InkFixedFilter"));
    Portrait->bHighResolutionKey=FParse::Param(Cmd,TEXT("Key1024"));
    Portrait->KeyHalfWidth=1060.f;
    FParse::Value(Cmd,TEXT("LampSize="),Portrait->SpotSize);
    // Only the interactive dusk preset starts with filtered volume lighting.
    // Tests and clips use per-sample integration unless explicitly requested.
    if(bDemo && !bBatch) Portrait->LampMedium=Quality>1?4:3;
    if(bMistRun) { Portrait->LampMedium=Quality>1?4:3; Portrait->LampLists=4; }
    FParse::Value(Cmd,TEXT("LampFog="),Portrait->LampMedium);
    FParse::Value(Cmd,TEXT("LampList="),Portrait->LampLists);
    FParse::Value(Cmd,TEXT("LampCap="),Portrait->ListCapacity);
    FParse::Value(Cmd,TEXT("ShadowPolicy="),Portrait->ShadowPolicy);
    FParse::Value(Cmd,TEXT("ShadowBudget="),Portrait->ShadowLimit);
    FParse::Value(Cmd,TEXT("ShadowHold="),Portrait->ShadowHysteresis);
    Portrait->ShadowPolicy=FMath::Clamp(Portrait->ShadowPolicy,0,3);
    Portrait->ShadowLimit=FMath::Clamp(Portrait->ShadowLimit,1,16);
    Portrait->LampMedium=FMath::Clamp(Portrait->LampMedium,0,4);
    Portrait->LampLists=FMath::Clamp(Portrait->LampLists,0,5);
    Portrait->bLitFog=!FParse::Param(Cmd,TEXT("LampNoFog"));
    Portrait->bLitGround=!FParse::Param(Cmd,TEXT("LampNoFloor"));
    Portrait->bLitPeople=!FParse::Param(Cmd,TEXT("LampNoActor"));
    Portrait->bActorCulling=!FParse::Param(Cmd,TEXT("LampAllActors"));
    FParse::Value(Cmd,TEXT("KeyHalf="),Portrait->KeyHalfWidth);
    UE_LOG(LogTemp,Display,TEXT("FF_RIG lamps=%d lists=%d volume=%d policy=%d budget=%d gate=%d demo=%d"),
        LampCount,Portrait->LampLists,Portrait->LampMedium,Portrait->ShadowPolicy,Portrait->ShadowLimit,Grille,int32(bDemo));
    if(Grille)
    {
        ForgeSet::FMesh Rail,Panel;
        ForgeSet::FGallery::MakeScreen(Rail,Panel,Grille);
        auto Add=[&](const TCHAR* Label,ForgeSet::FMesh& Mesh,int32 Id)
        {
            if(!Mesh.Indices.Num()) return;
            Layer(TEXT("Stone"),Label,Mesh,true);
            if(bSceneMissing) return;
            FFlowPortraitPart Occluder;
            Occluder.Mesh=GalleryMeshes.Last().Get();
            Occluder.Positions=MoveTemp(Mesh.Points);
            Occluder.Indices=MoveTemp(Mesh.Indices);
            if(!Portrait->SetOccluder(Id,Occluder,true,true))
                UE_LOG(LogTemp,Error,TEXT("FF_SCREEN bad occluder %d"),Id);
        };
        Add(TEXT("AstrolabeScreen"),Rail,1);
        Add(TEXT("EclipseLeaf"),Panel,2);
        if(bSceneMissing) { Finish(false); return; }
    }
    for(int32 K=0;K<Players.Num();++K)
    {
        FFlowPortraitStyle Settings;
        Settings.Stencil=K?5:7; // retain the upstream fluid's group IDs in this scene only
        Settings.bDriveMaterial=true;
        Settings.bSolarMaterial=true;
        Settings.bCastSpotShadows=!FParse::Param(Cmd,K?TEXT("LampDropB"):TEXT("LampDropA"));
        Settings.LineColor=K?FLinearColor(.018f,.009f,.019f):FLinearColor(.013f,.006f,.023f);
        if(!Portrait->AddSubject(Players[K],Settings))
        {
            UE_LOG(LogTemp,Error,TEXT("PORTRAIT caster data unavailable. Rebuild both meshes with FlowCast."));
            bSceneMissing=true; Finish(false); return;
        }
    }
    if(LampCount)
    {
        auto AddStage=[&](int32 Handle,int32 Index,const ForgeSet::FMesh& Shape)
        {
            FFlowPortraitPart Part;
            Part.Mesh=GalleryMeshes[Index].Get();
            Part.Positions=Shape.Points;
            Part.Indices=Shape.Indices;
            if(!Portrait->SetOccluder(Handle,Part,false,true))
                UE_LOG(LogTemp,Error,TEXT("FF_SCREEN invalid light occluder %d"),Handle);
        };
        // The pillars and solid parapet use their authored opaque triangles.
        // Omit the planar floor from this caster set to avoid self-acne.
        AddStage(3,4,Geometry.Wall);
        AddStage(4,5,Geometry.WallTrim);
        AddStage(5,0,Geometry.Spots);
        BuildFixtures();
    }
    GalleryMeshes[3]->CreateDynamicMaterialInstance(0);
    DuetMotion=FDuetMotion::Create(Players[0],Players[1]);
    if(!DuetMotion) { bSceneMissing=true; Finish(false); return; }
    auto Lamp=[&](FRotator Angle,FLinearColor Color,float Intensity,bool bShadow)
    {
        auto* Light=GetWorld()->SpawnActor<ADirectionalLight>();
        auto* Beam=CastChecked<UDirectionalLightComponent>(Light->GetLightComponent());
        Beam->SetMobility(EComponentMobility::Movable);
        Beam->SetCastShadows(bShadow);
        if (bShadow)
        {
            Beam->SetDynamicShadowDistanceMovableLight(4600.f);
            Beam->SetDynamicShadowCascades(2);
            Beam->SetLightSourceAngle(1.8f);
            Beam->ContactShadowLength=.035f;
        }
        Beam->SetIntensity(Intensity);
        Beam->SetLightColor(Color);
        Light->SetActorRotation(Angle);
        GalleryRig.Add(Light);
        return Light;
    };
    Sun=Lamp(FRotator(-19,120,0),FLinearColor(1,.78f,.55f),5.f,true);
    CoolFill=Lamp(FRotator(-33,-35,0),FLinearColor(.48f,.69f,1),1.08f,false);
    FarFill=Lamp(FRotator(-15,181,0),FLinearColor(.43f,.63f,1),.82f,false);
    MakeRegion();
    if (bSplit)
    {
        if(auto* Second=UGameplayStatics::CreatePlayer(GetWorld(),-1,true))
        {
            ExtraEye=GetWorld()->SpawnActor<ACameraActor>();
            ExtraEye->SetActorLocationAndRotation(FVector(923,152,270),FRotator(-10,-171,0));
            ExtraEye->GetCameraComponent()->bConstrainAspectRatio=false;
            Second->bAutoManageActiveCameraTarget=false;
            Second->SetViewTarget(ExtraEye);
            UE_LOG(LogTemp,Display,TEXT("FF_SPLIT player 2 ready"));
        }
    }
}

float AFlowStage::FillTimeMS() const
{
    return PairedFill?.001f*PairedFill->Microseconds():-1.f;
}

void AFlowStage::SetGallery(bool On)
{
    if(!On && Portrait) Portrait->Disable();
    if(!On)
    {
        PairedFill.Reset();
        bRequestedFill=false;
    }
    if(!On && !Region)
        for(TActorIterator<AFlowForgeVolume> It(GetWorld());It;++It)
            if(IsValid(*It)) { Region=It->Region; Region->bAutomaticStep=false; break; }
    for(auto& Item : GalleryMeshes) Item->SetVisibility(On);
    for(auto& Item : Fixtures) Item->SetVisibility(On && bShowLamp);
    for(auto& Item : GalleryRig)
        Item->SetActorHiddenInGame(!On || (PairedFill && (Item.Get()==CoolFill.Get() || Item.Get()==FarFill.Get())));
    for(auto& Runner : Players) Runner->SetVisibility(On);
    if(!On && Region)
    {
        Region->bEnabled=false;
        Region->Advance(0);
    }
}

void AFlowStage::SwitchRoute(int32 Index)
{
    if(!Region) return;
    TapeState=0;
    Route=FMath::Clamp(Index,0,3);
    Region->bEnabled=Route==3;
    Set(TEXT("Enable"),int32(Route==1 || Route==2));
    Set(TEXT("ResetId"),Read(TEXT("ResetId"))+1);
    Set(TEXT("Fixed60"),int32(Route==2));
    Set(TEXT("StencilGroups"),int32(Route==2));
    Control(TEXT("MaxInk"),Route==2 ? TEXT(".055") : TEXT("0"));
    Control(TEXT("MaskShowModel"),TEXT("1"));
    Control(TEXT("MaskInkStrength"),TEXT(".042"));
    Control(TEXT("MotionInkStrength"),TEXT(".15"));
    Control(TEXT("Distortion"),TEXT(".008"));
    Control(TEXT("NoiseStrength"),TEXT("12"));
    Control(TEXT("DyeIntensity"),TEXT("1.10"));
    Control(TEXT("DyeDissipation"),TEXT(".986"));
    Set(TEXT("Palette"),0);
    Set(TEXT("MotionForce"),1);
    Set(TEXT("DepthMask"),1);
    Set(TEXT("MotionForceMasked"),1);
    Set(TEXT("NoiseForce"),1);
    Region->ResetFlow();
    bHaveFeet[0]=bHaveFeet[1]=false;
    for(auto& Driver : Interactors) Driver->ResetTrack();
}

void AFlowStage::InitGallery()
{
    if(!Region || bSceneMissing) return;
    if(!DuetMotion) return;
    LastRunLens=INDEX_NONE;
    DuetMotion->Reset(Mode,Test);
    if(MotionAudit>0 && !DuetMotion->Audit(Folder,Players[0],Players[1],MotionAudit))
    {
        UE_LOG(LogTemp,Error,TEXT("DUET incorrect joint position or export failed"));
        Finish(false); return;
    }
    bRunning=true;
    bExplore=false;
    Orbit=0; Scroll=1;
    SwitchRoute(Route);
    Configure();
    ResetCamera();
    SetSun(0);
    SlideScreen(0);
    Cinematic(0,0);
    Act(0,0);
    if(bSaveTape) Region->StartRecording();
    if(bLoadTape)
    {
        FString Tape;
        if (!FFileHelper::LoadFileToString(Tape,*ReplayPath) || !Region->PlayRecording(Tape))
        {
            UE_LOG(LogTemp,Error,TEXT("FLOW_REPLAY bad stream %s"),*ReplayPath);
            Finish(false);
            return;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("FF_START path=%d scenario=%d mode=%d sample=%d scale=%d width=%d"),
        Route,Test,Mode,Region->Performance.Samples,Region->Performance.Downsample,Region->Performance.Width);
}

void AFlowStage::Configure()
{
    const TCHAR* Cmd=FCommandLine::Get();
    if(bUseVolume)
    {
        for(int I=4; I<GalleryMeshes.Num(); ++I) GalleryMeshes[I]->SetVisibility(false);
        return;
    }
    Region->ApplyQuality(EFlowForgeQuality(Quality));
    Region->Look=FFlowForgeLook();
    Region->bPaused=false;
    Region->bProfile=Bench>0 || bStats || FParse::Param(Cmd,TEXT("ForgeProfile"));
    Region->Display=EFlowForgeDisplay(Effect);
    Region->Obstacles=Registered;
    auto& L=Region->Look;
    auto& Q=Region->Performance;
    bWall=(Mode==10 || Test==7 || bSlideWall || FParse::Param(Cmd,TEXT("ForgeWall")));
    if (bWall)
    {
        FFlowForgeObstacle Wall;
        Wall.Center=FVector2D(0,-60);
        Wall.HalfSize=FVector2D(22,106);
        Wall.Height=108;
        Region->Obstacles.Add(Wall);
    }
    for(int I=4; I<6; ++I) GalleryMeshes[I]->SetVisibility(bWall);
    for(int I=6; I<GalleryMeshes.Num(); ++I) GalleryMeshes[I]->SetVisibility(true);
    const bool ShowPlayers=(Mode==6 || Mode==7 || Mode==10 || Mode==11 || Test==7 || Test==4 || Test==8)
        && Test!=1 && Test!=2 && Test!=3 && Test!=5;
    for(int I=0; I<Players.Num(); ++I)
        Players[I]->SetVisibility(ShowPlayers && (!bSolo || I==((Take==2 || Take==4 || Take==7 || Take==10)?1:0)));
    if(Mode==6 || Mode==7)
    {
        L.InitialMist=Mode==7?.27f:.32f;
        L.Extinction=Mode==7?.00245f:.00282f;
        L.HeightFalloff=Mode==7?5.5f:4.6f;
        L.DensityDecay=.31f;
        L.Detail=.83f;
        L.Turbulence=68;
    }
    if(Mode==10)
    {
        L.InitialMist=.36f;
        L.Extinction=.0048f;
        L.HeightFalloff=3.35f;
        L.Detail=.93f;
        L.Turbulence=85;
    }
    if(Mode==8)
    {
        L.InitialMist=.89f;
        L.Extinction=.0045f;
        L.HeightFalloff=2.45f;
        L.Anisotropy=.22f;
        L.Detail=.53f;
        L.Turbulence=45;
    }
    if(Mode==9)
    {
        L.InitialMist=.15f;
        L.Extinction=.0062f;
        L.Detail=.94f;
        L.Turbulence=28;
        L.Wind=FVector2D(10,0);
    }
    if(Mode==11)
    {
        L.InitialMist=.21f;
        L.Turbulence=136;
        L.Extinction=.0063f;
        L.Wind=FVector2D(-44,6);
    }
    if (Test==1 || Test==2 || Test==3 || Test==5)
    {
        L.InitialMist=Test==5 ? 1.12f : 0;
        L.Turbulence=L.Recovery=L.Vorticity=0;
        L.Detail=Test==5 ? .6f : 0.f;
        L.VelocityDecay=.4f;
        L.DensityDecay=Test==1 || Test==2 ? .16f : 0;
        L.Wind=FVector2D::ZeroVector;
        if (Test==1 || Test==2)
        {
            Region->Obstacles.Reset();
            if(Test==2)
            {
                FFlowForgeObstacle Divider;
                Divider.HalfSize=FVector2D(11,910);
                Region->Obstacles.Add(Divider);
            }
        }
    }
    if(Test==7)
    {
        Set(TEXT("NoiseForce"),0);
        Control(TEXT("MaskInkStrength"),TEXT(".074"));
        Control(TEXT("MotionInkStrength"),TEXT(".25"));
    }
    if(Test==6 || Test==9)
    {
        L.DensityDecay=0;
        L.Recovery=0;
        L.Turbulence=L.Vorticity=L.Detail=0;
        L.Wind=FVector2D(97,0);
        L.InitialMist=0;
        Region->Obstacles.Reset();
    }

    if(RunningMist()) ConfigureRun();
    auto Bool=[&](const TCHAR* Key,bool& Flag)
    {
        int32 N=0;
        if(FParse::Value(Cmd,Key,N)) Flag=N!=0;
    };
    FParse::Value(Cmd,TEXT("ForgeWidth="),Q.Width);
    FParse::Value(Cmd,TEXT("ForgeIterations="),Q.PressureIterations);
    FParse::Value(Cmd,TEXT("ForgeScale="),Q.Downsample);
    FParse::Value(Cmd,TEXT("ForgeSamples="),Q.Samples);
    FParse::Value(Cmd,TEXT("ForgeLightSteps="),Q.LightSteps);
    FParse::Value(Cmd,TEXT("ForgeWeight="),Q.HistoryWeight);
    FParse::Value(Cmd,TEXT("ForgeBudget="),Region->AdaptiveBudgetMs);
    FParse::Value(Cmd,TEXT("ForgeMist="),L.InitialMist);
    FParse::Value(Cmd,TEXT("ForgeExtinction="),L.Extinction);
    FParse::Value(Cmd,TEXT("ForgeTurbulence="),L.Turbulence);
    FParse::Value(Cmd,TEXT("ForgeDecay="),L.DensityDecay);
    if(RunningMist())
    {
        MistExtinction=L.Extinction;
        UpdateRunOptics();
    }
    FParse::Value(Cmd,TEXT("ForgeG="),L.Anisotropy);
    FParse::Value(Cmd,TEXT("ForgeFalloff="),L.HeightFalloff);
    FParse::Value(Cmd,TEXT("ForgeDetail="),L.Detail);
    FParse::Value(Cmd,TEXT("ForgeVorticity="),L.Vorticity);
    Bool(TEXT("ForgeLight="),L.bLighting);
    Bool(TEXT("ForgeShadow="),L.bShadows);
    Bool(TEXT("ForgeSelf="),L.bSelfShadow);
    Bool(TEXT("ForgeCache="),Q.bCacheLighting);
    Bool(TEXT("ForgeCrop="),Q.bCrop);
    Q.ScatterMode=InkStage>=26?9:0;
    FParse::Value(Cmd,TEXT("MistMode="),Q.ScatterMode);
    Q.bMeasureSpatial=FParse::Param(Cmd,TEXT("MistInspect"));
    Bool(TEXT("ForgeJitter="),Q.bBlueNoise);
    Bool(TEXT("ForgeTiled="),Q.bTiledPressure);
    Bool(TEXT("ForgeWide="),Q.bWideTile);
    Bool(TEXT("ForgeMac="),Q.bMacCormack);
    int32 History=int32(Q.Reconstruction);
    FParse::Value(Cmd,TEXT("ForgeHistory="),History);
    Q.Reconstruction=EFlowForgeReconstruction(FMath::Clamp(History,0,4));
    if((Effect==7 || Effect==8) && History==0) Q.Reconstruction=EFlowForgeReconstruction::Adaptive;
    for(int I=0; I<Players.Num(); ++I)
    {
        int32 Mask=I==0 ? 7 : 5;
        FParse::Value(Cmd,I==0 ? TEXT("ForgeRed=") : TEXT("ForgeBlue="),Mask);
        Players[I]->SetCustomDepthStencilValue(FMath::Clamp(Mask,0,255));
        const bool bLowTrail=(Mode==6 || Mode==7) && Test==0;
        Interactors[I]->CapsuleRadius=bLowTrail?37.f:45.f;
        Interactors[I]->Tint=I?FLinearColor(.078f,.53f,1.08f):
            bLowTrail?FLinearColor(1.10f,.145f,.055f):FLinearColor(1.5f,.24f,.042f);
        Interactors[I]->bDye=Test==7 ? (Mask&2)!=0 : true;
        Interactors[I]->bStir=(Mask&1)!=0;
    }
}

void AFlowStage::SlideScreen(double Time)
{
    if(Grille==0) return;
    for(int32 K=6;K<GalleryMeshes.Num();++K)
        if(GalleryMeshes[K]->IsVisible()!=(InkStage>=27)) GalleryMeshes[K]->SetVisibility(InkStage>=27);
    if(Grille>=2 && Grille<=4)
    {
        const float X=bGateStill?PanelShift:207.f+float(279.*FMath::Sin(Time*1.72));
        GalleryMeshes.Last()->SetRelativeLocation(FVector(X,0,0));
    }
}

void AFlowStage::SetSun(double Time)
{
    const bool Twilight=InkStage>=28 && (bNight || bSunset);
    Night=!Twilight?0.f:bSunset?float(FMath::SmoothStep(1.18,4.86,Time)):1.f;
    if(auto* Dome=Cast<UMaterialInstanceDynamic>(GalleryMeshes[3]->GetMaterial(0)))
        Dome->SetScalarParameterValue(TEXT("Nightfall"),Night);
    for(int I=0;I<2;++I)
        if(auto* Tile=Cast<UMaterialInstanceDynamic>(GalleryMeshes[I]->GetMaterial(0)))
            Tile->SetScalarParameterValue(TEXT("Nightfall"),Night);
    auto* SunLight=CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    SunLight->SetLightColor(FMath::Lerp(FLinearColor(1,.78f,.55f),FLinearColor(.32f,.53f,1.f),Night));
    double T0=bSunLocked ? 0. : Time;
    float Azimuth=Mode==8 ? -88.f+float(55.*FMath::Sin(.57*T0-.98)) : -61.f;
    if(Mode==6) Azimuth=-58.f+float(13.*FMath::Sin(.42*T0));
    if(Test==4 || Test==5) Azimuth=-57.f;
    float Altitude=Mode==8 ? 14.f : 18.f;
    float Lux=Test==4 && Time>=2.5 && Time<3.5 ? 0.f : 5.f;
    FParse::Value(FCommandLine::Get(),TEXT("ForgeAzimuth="),Azimuth);
    FParse::Value(FCommandLine::Get(),TEXT("ForgeAltitude="),Altitude);
    Lux*=1.f-(RunningMist()?.856f:.932f)*Night;
    FParse::Value(FCommandLine::Get(),TEXT("ForgeLux="),Lux);
    if(bOrbitLight) Azimuth+=float(T0)*45.f;
    if(InkJump>=0 && Step>=InkJump) Azimuth+=117.f;
    Sun->SetActorRotation(FRotator(-Altitude,Azimuth+LightOffset+180,0));
    Sun->GetLightComponent()->SetIntensity(Lux);
}

// Synchronize the unlit, authored character BRDF with the same directional
// component that lights the floor, casts the long shadows and feeds the mist.
void AFlowStage::LightPortraits()
{
    if(!Sun || !Portrait) return;
    Portrait->bEnabled=true;
    Portrait->bLocalKey=Grille>0 && !bOpenKey;
    Portrait->LightingDebug=InkStage>=27?BeamDebug:0;
    Portrait->LightingStep=Step;
    Portrait->LightProbeFile.Reset();
    Portrait->AuditFile.Reset();
    if(bLightAudit && bStarted && Step>=Clip && Step<Clip+Count*Stride && (Step-Clip)%Stride==0)
        Portrait->AuditFile=FPaths::Combine(Folder,FString::Printf(TEXT("Check-%05d"),(Step-Clip)/Stride));
    if(Dumps.Contains(Step))
    {
        Portrait->LightProbeFile=FPaths::Combine(Folder,FString::Printf(TEXT("Beam-%05d"),Step));
        const FVector Direction=-Sun->GetActorForwardVector();
        const double Shift=Grille>=2 && Grille<=4?GalleryMeshes.Last()->GetComponentLocation().X:0.;
        UE_LOG(LogTemp,Display,TEXT("FF_OPTIC,%d,%d,%.8f,%.8f,%.8f,%.6f,%.4f"),Step,Grille,
            Direction.X,Direction.Y,Direction.Z,Shift,Portrait->KeyHalfWidth);
    }
    Portrait->KeyLight=Sun;
    Portrait->Stage=InkStage;
    Portrait->DebugMode=InkDebug;
    Portrait->Quality=Quality;
    Portrait->HistoryMode=InkStudy>=0?InkStudy:(InkStage==23?6:0);
    Portrait->bProfile=!bQuietStats && (Bench>0 || bStats || FParse::Param(FCommandLine::Get(),TEXT("ForgeProfile")));
    const bool Request=FillMode>0 || (FillMode==0 && InkStage>=22);
    if(Request!=bRequestedFill)
    {
        bRequestedFill=Request;
        PairedFill.Reset();
        if(Request)
        {
            CoolFill->GetLightComponent()->SetIntensity(1.08f);
            FarFill->GetLightComponent()->SetIntensity(.82f);
            PairedFill=IFlowPairedFill::TryCreate(GetWorld(),CoolFill,FarFill,Portrait->bProfile);
        }
        CoolFill->SetActorHiddenInGame(PairedFill.IsValid());
        FarFill->SetActorHiddenInGame(PairedFill.IsValid());
        UE_LOG(LogTemp,Display,TEXT("FF_LIGHT requested=%d paired=%d"),int32(Request),int32(PairedFill.IsValid()));
    }
    const float FillGain=1.f-.73f*Night;
    if(PairedFill)
    {
        PairedFill->SetProfile(Portrait->bProfile);
        PairedFill->SetGain(FillGain);
    }
    else
    {
        CoolFill->GetLightComponent()->SetIntensity(1.08f*FillGain);
        FarFill->GetLightComponent()->SetIntensity(.82f*FillGain);
    }
    Portrait->Occluders.Reset();
    if(Region)
    {
        const FVector Base=Region->GetComponentLocation();
        Portrait->FloorZ=float(Base.Z-Region->GetScaledBoxExtent().Z);
        for(auto Shape:Region->Obstacles)
        {
            Shape.Center+=FVector2D(Base.X,Base.Y);
            // The mist uses a conservative 67 cm plinth. Shade the
            // runners against the narrower mean radius of the stone shaft.
            if(!bUseVolume && Shape.Shape==EFlowForgeShape::Cylinder) Shape.HalfSize=FVector2D(56.5,56.5);
            Portrait->Occluders.Add(Shape);
        }
    }
    Portrait->ProbeFile.Reset();
    if(bProbe && !bSplit && bStarted && Step>=Clip && Step<Clip+Count*Stride && (Step-Clip)%Stride==0)
        Portrait->ProbeFile=FPaths::Combine(Folder,FString::Printf(TEXT("Mask-%05d.bin"),(Step-Clip)/Stride));
    Portrait->Submit();
}

void AFlowStage::ResetCamera()
{
    UCameraComponent* Lens=Camera->GetCameraComponent();
    auto& P=Lens->PostProcessSettings;
    P.VignetteIntensity=.28f;
    P.AutoExposureBias=-.36f;
    P.bOverride_ColorContrast=true;
    P.ColorContrast=FVector4(1,1,1,1.09);
    P.bOverride_ColorSaturation=true;
    P.ColorSaturation=FVector4(1,1,1,.97);
    P.bOverride_BloomIntensity=true;
    P.BloomIntensity=.18f;
    if(bMistRun)
    {
        P.bOverride_BloomThreshold=true;
        P.BloomThreshold=.77f;
        FParse::Value(FCommandLine::Get(),TEXT("RunBloom="),P.BloomIntensity);
    }
    PC->bShowMouseCursor=true;
    if(PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
}

void AFlowStage::Act(double Time,float Dt)
{
    if(!DuetMotion) return;
    const double Now=MotionOffset+(bFixedPose?0.:Time);
    for(int I=0;I<Players.Num();++I)
    {
        auto* Mesh=Players[I].Get();
        if(!Mesh->IsVisible()) continue;
        DuetMotion->Pose(Mesh,I,Now);
        if(Route==3 && Dt>0)
        {
            if(RunningMist()) TrailStep(I,Now,Dt);
            else Interactors[I]->TrackSkinned(Mesh,Dt);
        }
    }
    UpdateFixtures(Time);
    LightPortraits();
    // Derive contact from the evaluated ankle transforms including foot roll.
    // Both inlays and tiles receive the same values, including through a turn.
    auto* Tiles=Cast<UMaterialInstanceDynamic>(GalleryMeshes[0]->GetMaterial(0));
    auto* Inlays=Cast<UMaterialInstanceDynamic>(GalleryMeshes[1]->GetMaterial(0));
    const FName Heel[]={TEXT("HeelAL"),TEXT("HeelAR"),TEXT("HeelBL"),TEXT("HeelBR")};
    const FName Toe[]={TEXT("ToeAL"),TEXT("ToeAR"),TEXT("ToeBL"),TEXT("ToeBR")};
    auto Update=[&](FName Key,const FVector& Ground)
    {
        const FLinearColor Value(Ground);
        if(Tiles) Tiles->SetVectorParameterValue(Key,Value);
        if(Inlays) Inlays->SetVectorParameterValue(Key,Value);
    };
    for(int I=0;I<Players.Num();++I)
    {
        auto* Mesh=Players[I].Get();
        const double Height=I?16.668:11.792;
        for(int J=0;J<2;++J)
        {
            int32 Slot=I*2+J;
            if(!Mesh->IsVisible())
            {
                Update(Heel[Slot],FVector(0,0,10000));
                Update(Toe[Slot],FVector(0,0,10000));
                continue;
            }
            const FTransform Ankle=Mesh->GetSocketTransform(J?TEXT("foot_r"):TEXT("foot_l"));
            Update(Heel[Slot],Ankle.TransformPosition(FVector(-2.3,0,-Height-.32)));
            Update(Toe[Slot],Ankle.TransformPosition(FVector(I?14.9:15.2,0,-Height+.04)));
        }
    }
}

void AFlowStage::Cinematic(double Time,float Dt)
{
    if (bExplore) return;
    const double Clock=bFreezeCamera || bFixedPose ? 0. : Time;
    const double A=Clock*UE_TWO_PI/16.;
    const double Now=MotionOffset+Clock;
    const FVector Hero=DuetMotion->Position(0,Now);
    const FVector Partner=DuetMotion->Position(1,Now);
    FVector Eye(-1230,-185,157),Target(450,35,89);
    float Fov=63;
    if(Mode==6 || Mode==7)
    {
        const FVector Center=.5*(Hero+Partner);
        const double Reveal=FMath::SmoothStep(120.,392.,FMath::Abs(Hero.Y-Partner.Y));
        const double Arc=2.*UE_DOUBLE_PI*Now/DuetMotion->Duration();
        const double Sweep=FMath::Sin(Arc*2.-.8);
        const double Dolly=FMath::Sin(Arc*3.+1.3);
        Target=Center+FVector(0.,0.,87.-20.*Reveal);
        Eye=Center+FVector(-419.-22.*Dolly-48.*Reveal,96.*Sweep*(1.-.68*Reveal),127.+33.*Dolly+159.*Reveal);
        Fov=52.4f+float(Reveal*18.);
        if(Mode==7 || Take==1 || Take==2 || Take==3 || Take==4)
        {
            const bool bSecond=Take==2 || Take==4;
            const double Side=bSecond?1.:-1.;
            const FVector Actor=bSecond?Partner:Hero;
            Target=Actor+FVector(0,0,87.);
            const double Cross=FMath::Lerp(149.+40.*Sweep,-118.,Reveal);
            Eye=Actor+FVector(-369.+36.*Sweep,Side*Cross,122.+21.*Dolly);
            Fov=57.5f;
            if(Take==3 || Take==4)
            {
                const double View=FMath::Lerp(0.,UE_DOUBLE_PI,Reveal);
                Eye=Actor+FVector(-44.+66.*Sweep-214.*FMath::Sin(View),
                    Side*(208.*FMath::Cos(View)-16.*Reveal),111.);
                Fov=82.f;
            }
        }
        // Retain the trailing fin through the bends. Truck the lens along
        // its horizontal axis with the target so neither distance nor yaw
        // changes. Only the outside edge of the pair needs extra clearance.
        if(Take==0 || Take==1)
        {
            const FVector Right=FVector::CrossProduct(FVector::UpVector,Target-Eye).GetSafeNormal();
            const FVector Forward=FRotator(0.,DuetMotion->Heading(0,Now),0.).Vector();
            const double Lateral=Right|Forward;
            const double Slack=(Mode==6 && Take==0) ? 42.*FMath::SmoothStep(0.,1.,Lateral) : 34.*Lateral;
            Eye-=Right*Slack;
            Target-=Right*Slack;
        }
        if(Take==6 || Take==7)
        {
            const int I=Take-6;
            const FVector Actor=I?Partner:Hero;
            const double H=DuetMotion->Heading(I,Now);
            Target=Actor+FVector(0,0,132.);
            Eye=Actor+FRotator(0,H+(I?-13.:13.),0).Vector()*212.+FVector(0,0,151.);
            Fov=43.f;
        }
        if(Take==9 || Take==10)
        {
            const int I=Take-9;
            const FVector Actor=I?Partner:Hero;
            const double H=DuetMotion->Heading(I,Now);
            Target=Actor+FVector(0,0,(I?150.4:144.4)+1.1*Dolly);
            Eye=Actor+FRotator(0,H+(I?-8.:8.)+6*Sweep,0).Vector()*133.+FVector(0,0,I?157.:151.);
            Fov=39.5f;
        }
        if(Take==8)
        {
            Eye=Center+FVector(384.,72.*Sweep,201.);
            Target=Center+FVector(0,0,72.);
            Fov=59.f+float(17.*Reveal);
        }
    }
    if(Mode==8)
    {
        Eye=FVector(-862+116*FMath::Sin(A),-108+95*FMath::Sin(A),202+63*FMath::Cos(A));
        Target=FVector(452,-97,65);
        Fov=67;
    }
    if(Mode==9)
    {
        const double Angle=Clock*UE_PI/6.-2.42;
        Target=FVector(-42,-68,63);
        Eye=FVector(-42+519*FMath::Cos(Angle),218*FMath::Sin(Angle),372.+52*FMath::Cos(Angle*1.6));
        Fov=61;
    }
    if(Mode==10)
    {
        Eye=FVector(-616.,-151+116*FMath::Sin(A),167);
        Target=FVector(65,-31,70);
        Fov=56;
    }
    if(Mode==11)
    {
        Eye=FVector(-8.*FMath::Cos(A),-96.+18.*FMath::Sin(A),535.);
        Target=FVector(0,0,49);
        Fov=97;
    }
    if(Test==3)
    {
        const double Angle=Clock*UE_PI/6.-.38;
        Target=FVector(-140,-55,34);
        Eye=Target+FVector(438*FMath::Cos(Angle),185*FMath::Sin(Angle),319.);
        Fov=62;
    }
    if(Test==4)
    {
        const double Snatch=FMath::SmoothStep(.99,1.38,Clock);
        Eye=FVector(-645+265*Snatch,-165+413*Snatch,111.+54.*Snatch);
        Target=FVector(330,0,105);
        if(Clock>=4.)
        {
            Eye=FVector(770,172,183);
            Target=FVector(-215,-19,43);
            if(Clock<4.+Dt)
            {
                if(PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
                Region->CutHistory();
            }
        }
    }
    if(Test==7) { Eye=FVector(-667,0,162); Target=FVector(120,0,89); Fov=55; }
    if(Test==8)
    {
        const double U=FMath::SmoothStep(0.,4.5,Clock);
        Eye=FVector(-940+1320*U,-91.,428.-356*U);
        Target=Eye+FVector(633,71,-90+125*U);
        Fov=68;
    }
    if(Take==5)
    {
        Eye=FVector(0,0,606);
        Target=FVector(4,0,0);
        Fov=87;
    }
    if(Take==11 || Take==12)
    {
        Target=.5*(Hero+Partner)+FVector(0,0,84.);
        const FVector Back=Take==11?FVector(-766,53,133):FVector(-1234,0,315);
        Eye=Target+Back;
        Fov=60;
        if(InkStage>=30)
        {
            // Ease the two survey lenses to a stop inside the west dial at
            // X=-1480. Smooth max retains velocity at both ends of the ramp.
            constexpr double End=-1340.,Width=164.;
            const double U=FMath::Clamp((Eye.X-End+Width)/(2.*Width),0.,1.);
            const double Limit=Eye.X>End+Width?Eye.X:End+Width*U*U;
            const double Scale=FMath::Clamp((Limit-Target.X)/Back.X,.26,1.);
            Eye=Target+Back*Scale;
            Fov+=float(27.*(1.-Scale));
        }
    }
    if(Take==13)
    {
        Target=Hero+FVector(0,0,76.);
        Eye=Target+FVector(-237,0,8);
        Fov=64;
    }
    if(Take==14)
    {
        Target=Hero+FVector(0,0,144.);
        Eye=Target+FRotator(0,DuetMotion->Heading(0,Now),0).Vector()*30.;
        Fov=70;
    }
    if(Take>=17 && Take<=19)
    {
        // Three continuous study lenses: companion, heel light and two-shot.
        // The camera tracks body roots, never the IK end-effectors.
        const FVector Ahead=FRotator(0,DuetMotion->Heading(0,Now),0).Vector();
        const FVector Side=FVector::CrossProduct(FVector::UpVector,Ahead);
        const double Wave=FMath::Sin(.89*Clock-.8);
        if(Take==17)
        {
            Target=Hero+FVector(0,0,119.+6.*Wave);
            Eye=Target+Ahead*(216.+22.*Wave)+Side*(88.-20.*Wave)+FVector(0,0,18.-9.*Wave);
            Fov=49.f;
        }
        if(Take==18)
        {
            Target=Hero+FVector(0,0,30.);
            Eye=Target+Ahead*64.+Side*(146.+14.*Wave)+FVector(0,0,-11.+4.*Wave);
            Fov=59.f;
        }
        if(Take==19)
        {
            Target=.5*(Hero+Partner)+FVector(0,0,119.+5.*Wave);
            Eye=Target+FVector(-309.-36.*Wave,75.*Wave,14.-21.*Wave);
            Fov=56.f;
        }
    }
    if(Take==20)
    {
        // Start on both subjects and settle on the lead before the beam moves
        // behind the companion. No actor is hidden or removed from the rig.
        const double U=FMath::SmoothStep(.13,1.80,Clock);
        const double Yaw=DuetMotion->Heading(0,Now);
        const FVector Forward=FRotator(0,Yaw+2.,0).Vector();
        const FVector Close=Hero+FVector(0,0,145.);
        Target=FMath::Lerp(.5*(Hero+Partner)+FVector(0,0,129.),Close,U);
        Eye=Target+Forward*FMath::Lerp(310.,117.,U)+FVector(0,-8.,FMath::Lerp(15.,6.,U));
        Fov=float(FMath::Lerp(53.,35.,U));
    }
    if(Take==16)
    {
        Eye=FVector(-85,211,149); Target=FVector(186,-220,158);
        Fov=73;
    }
    if(Take==15)
    {
        Target=FVector(0.,0.,0.);
        Eye=FVector(-60.,0.,1550.);
        Fov=73;
    }
    if(RunningMist() && !bSolo && (Take==0 || (Take>=21 && Take<=28)))
    {
        const int32 Lens=RunLens(Clock);
        if(LastRunLens!=Lens)
        {
            if(LastRunLens!=INDEX_NONE)
            {
                // Discard screen history, never the persistent world fields.
                if(PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
                if(Portrait) Portrait->CutHistory();
                Region->CutHistory();
            }
            LastRunLens=Lens;
            UE_LOG(LogTemp,Display,TEXT("FF_RUN_LENS frame=%d time=%.5f take=%d lens=%d"),Step,Clock,Take,Lens);
        }
        RunCamera(Lens,Clock,Hero,Partner,Eye,Target,Fov);
    }
    if(InkCut>=0 && Step>=InkCut)
    {
        Eye=Target+(Eye-Target).RotateAngleAxis(125.,FVector::UpVector);
        if(Step==InkCut)
        {
            if(PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
            if(Portrait) Portrait->CutHistory();
            Region->CutHistory();
        }
    }
    Eye=Target+(Eye-Target).RotateAngleAxis(Orbit,FVector::UpVector)*Scroll;
    Camera->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
    Camera->GetCameraComponent()->SetFieldOfView(Fov);
}

void AFlowStage::CheckScenario(double Time,float Dt)
{
    if(Route!=3 || bLoadTape) return;
    if(Test==1)
    {
        // Constant rate plus one burst at the start of an exact fixed interval.
        FFlowForgeSource S;
        S.Position=FVector(-236,127,35);
        S.Density=1.14f;
        S.Radius=134;
        S.Color=FLinearColor(.26f,.75f,.98f);
        Region->Emit(S);
        if(Step==Rate/2)
        {
            S.Position=FVector(210,-53,20);
            S.Color=FLinearColor(1,.11f,.025f);
            S.Radius=139;
            S.Spin=214;
            S.Density=1.65f;
            S.Seed=47;
            Region->Burst(S);
        }
        return;
    }
    if(Test==2)
    {
        FFlowForgeSource S;
        S.Position=FVector(-131,0,8);
        S.Velocity=FVector2D(1550,0);
        S.Density=1.5f;
        S.Radius=74;
        Region->Emit(S);
        return;
    }
    if(Test==3 || Test==6)
    {
        if(Step==0)
        {
            FFlowForgeSource S;
            S.Position=Test==3 ? FVector(-140,-55,10) : FVector(-210,-82,10);
            if(Test==3) S.Color=FLinearColor(.013f,.68f,1.6f);
            S.Density=2;
            S.Radius=Test==3 ? 126 : 42;
            Region->Burst(S);
        }
        return;
    }
    if(Test==5 || Test==7 || Test==9) return;
    if(Mode==9)
    {
        if(Step==0)
        {
            FFlowForgeSource S;
            S.Density=2.7f;
            S.Spin=-578;
            S.Expansion=172;
            S.Radius=168;
            S.Position=FVector(-52,-135,4);
            S.Color=FLinearColor(.055f,.75f,1.28f);
            S.Seed=113;
            Region->Burst(S);
        }
        FFlowForgeSource S;
        S.Position=FVector(-131,-107,15);
        S.Radius=90;
        S.Velocity=FVector2D(441,87);
        S.Spin=-929;
        S.Density=3.24f;
        S.Color=FLinearColor(.06f,.72f,1.23f);
        S.Seed=337;
        Region->Emit(S);
    }
    else if(Mode==11)
    {
        for(int I=0; I<2; ++I)
        {
            const double Phi=Time*1.18+I*UE_PI;
            FFlowForgeSource S;
            S.Position=FVector(274*FMath::Cos(Phi),125*FMath::Sin(1.0*Phi),3);
            S.Velocity=FVector2D(-496*FMath::Sin(Phi),487*FMath::Cos(Phi));
            S.Radius=92;
            S.Spin=I==0 ? -931.f : 932.f;
            S.Density=7.2f;
            S.Color=I==0 ? FLinearColor(1.5f,.24f,.05f) : FLinearColor(.015f,.52f,1.34f);
            S.Seed=19+I;
            Region->Emit(S);
        }
    }
    // Gallery jets belong to the legacy demo. Only the footsteps colour
    // the two advected channels during a Mist Run performance.
    else if((Mode==6 || Mode==7) && !RunningMist())
    {
        for (int I=0; I<2; ++I)
        {
            FFlowForgeSource S;
            S.Position=FVector(-521+I*825,I==0 ? 252 : -246,5);
            S.Velocity=FVector2D(239,146*(I ? 1 : -1));
            S.Spin=I ? 378 : -431;
            S.Radius=143;
            S.Density=.48f;
            S.Color=FLinearColor(.37f,.68f,.96f);
            Region->Emit(S);
        }
    }
}

void AFlowStage::Lifecycle()
{
    if(!bCycle || !Region) return;
    const int32 Stage=Step%80;
    if(Stage==8 || Stage==17)
    {
        Region->bEnabled=Stage==17;
        UE_LOG(LogTemp,Display,TEXT("FF_LIFE step=%d on=%d"),Step,int32(Region->bEnabled));
    }
    if(Stage==28)
    {
        Volume->Destroy();
        Region=nullptr;
        MakeRegion();
        Configure();
        Region->bEnabled=true;
        UE_LOG(LogTemp,Display,TEXT("FF_LIFE step=%d replaced"),Step);
    }
    if(Stage==38 || Stage==55)
    {
        PC->ConsoleCommand(Stage==38 ? TEXT("r.SetRes 960x540w") : TEXT("r.SetRes 1280x720w"),true);
        UE_LOG(LogTemp,Display,TEXT("FF_LIFE step=%d requested resize"),Step);
    }
    if(Stage==68)
    {
        static int32 LevelChanges=0;
        if(LevelChanges<2)
        {
            const FName Next=LevelChanges==0 ? FName(TEXT("/Engine/Maps/Entry")) : FName(TEXT("/Game/Forge/FlowGallery"));
            ++LevelChanges;
            UE_LOG(LogTemp,Display,TEXT("FF_LIFE travel=%d next=%s"),LevelChanges,*Next.ToString());
            UGameplayStatics::OpenLevel(GetWorld(),Next);
        }
    }
}

void AFlowStage::GalleryTick(double Time,float Dt)
{
    if (!Region || bSceneMissing) return;
    Lifecycle();
    if(InkSwap>=0 && Step==InkSwap && Portrait)
    {
        FFlowPortraitStyle Style;
        Style.Stencil=23; Style.bDriveMaterial=Style.bSolarMaterial=true;
        Style.bCastSpotShadows=!FParse::Param(FCommandLine::Get(),TEXT("LampDropA"));
        const bool Removed=Portrait->RemoveSubject(7);
        const int32 Assigned=Portrait->AddSubject(Players[0],Style);
        UE_LOG(LogTemp,Display,TEXT("FF_REBIND removed=%d new=%d count=%d"),int32(Removed),Assigned,Portrait->SubjectCount());
    }
    if(bSlideWall && bWall && GalleryMeshes.Num()>=6 && Region->Obstacles.Num())
    {
        const float Offset=230.f*FMath::Sin(float(Time)*2.1f);
        GalleryMeshes[4]->SetRelativeLocation(FVector(0,Offset,0));
        GalleryMeshes[5]->SetRelativeLocation(FVector(0,Offset,0));
        Region->Obstacles.Last().Center.Y=-60.+Offset;
    }
    SetSun(Time);
    SlideScreen(Time);
    Cinematic(Time,Dt);
    Act(Time,Dt);
    if (Route==1 || Route==2)
    {
        if(Mode==9)
        {
            const FVector At(-131,-107,12);
            Solver->AddWorldImpulse(At,At+FVector(142*Dt,104*Dt,0),.048f,FLinearColor(.01f,.42f,.93f),Dt*4.9f);
        }
        if(Mode==8)
        {
            Solver->AddWorldImpulse(FVector(29,0,12),FVector(29,523*Dt,24),.12f,
                FLinearColor(.42f,.58f,1.f),Dt*2.1f);
        }
    }
    CheckScenario(Time,Dt);
    if (Dumps.Contains(Step)) Region->ReadBackNextStep(
        FPaths::Combine(Folder,FString::Printf(TEXT("Grid-%05d"),Step)));
    Region->bProfile=!bQuietStats && (Bench>0 || bStats || FParse::Param(FCommandLine::Get(),TEXT("ForgeProfile")));
    Region->Advance(Dt);
}

FString AFlowStage::ViewName() const
{
    if(!Region) return FString();
    const TCHAR* Labels[]={TEXT("Composite"),TEXT("Density"),TEXT("Velocity"),TEXT("Registered solids"),
        TEXT("Illumination"),TEXT("Occlusion"),TEXT("Transmittance"),TEXT("History"),TEXT("Confidence"),TEXT("Footprint"),
        TEXT("Dye map"),TEXT("Velocity map"),TEXT("Pressure map"),TEXT("Light map")};
    return Labels[FMath::Clamp(int32(Region->Display),0,13)];
}

void AFlowStage::GalleryInput(float Dt)
{
    if(!Region) return;
    auto Press=[&](const FKey& Key) { return PC->WasInputKeyJustPressed(Key); };
    auto Down=[&](const FKey& Key) { return PC->IsInputKeyDown(Key); };
    bool Change=false;
    if(RunningMist() && !bExplore)
    {
        if(Press(EKeys::A)) { bShowWake=!bShowWake; UpdateRunOptics(); }
        if(Press(EKeys::S) && Portrait)
        {
            Portrait->bLitFog=!Portrait->bLitFog;
            if(!bRunning) LightPortraits();
            Region->CutHistory();
        }
        if(Press(EKeys::D)) { bShowMist=!bShowMist; UpdateRunOptics(); }
    }
    if(Press(EKeys::Y)) { InkStage=InkStage==30?24:30; BeamDebug=0; InkDebug=0; InkStudy=-1; Change=true; }
    if(Press(EKeys::Seven) && Portrait)
    {
        // Cycle just the lighting while the camera and the actors continue.
        InkStage=30; InkDebug=0; BeamDebug=0;
        if(bSunset) { bSunset=false; bNight=true; bUseFixtures=true; }
        else if(bNight) { bNight=false; bUseFixtures=false; }
        else { bNight=true; bUseFixtures=true; }
        Change=true;
    }
    if(Press(EKeys::Eight) && Portrait)
    {
        InkStage=30; InkDebug=0;
        if(BeamDebug==0) BeamDebug=9;
        else if(BeamDebug==9) BeamDebug=2;
        else if(BeamDebug==2) BeamDebug=4;
        else if(BeamDebug==4) BeamDebug=6;
        else BeamDebug=(BeamDebug==6 || BeamDebug==7)?BeamDebug+1:0;
        Change=true;
    }
    if(Press(EKeys::Nine) && Portrait)
    {
        InkStage=30; InkDebug=0;
        Portrait->ShadowPolicy=(Portrait->ShadowPolicy+1)%4; Change=true;
    }
    if(Press(EKeys::Zero) && Portrait)
    {
        Portrait->ShadowLimit=Portrait->ShadowLimit==1?2:1;
        Change=true;
    }
    if(Press(EKeys::Comma) && Portrait)
    {
        Portrait->LampLists=(Portrait->LampLists+1)%6; Change=true;
    }
    if(Press(EKeys::Period) && Portrait)
    {
        Portrait->LampMedium=(Portrait->LampMedium+1)%5; Change=true;
    }
    if(Press(EKeys::J)) { InkStage=InkStage>=30?16:InkStage+1; BeamDebug=0; InkDebug=0; InkStudy=-1; Change=true; }
    if(Press(EKeys::U))
    {
        InkStage=24; BeamDebug=0; InkDebug=(InkDebug+1)%11;
        if(InkDebug>=7 && InkStudy<=0) InkStudy=6;
        if(InkDebug==0) InkStudy=-1;
        Change=true;
    }
    if(Press(EKeys::O) && Portrait)
    {
        InkStage=24; BeamDebug=0; InkStudy=(Portrait->HistoryMode+1)%8;
        if(!InkStudy && InkDebug>=7) InkDebug=0;
        Change=true;
    }
    if(Press(EKeys::F7) && Portrait) { Portrait->bEnvironment=!Portrait->bEnvironment; Change=true; }
    if(Press(EKeys::F8) && Portrait) { Portrait->bCastAcross=!Portrait->bCastAcross; Change=true; }
    if(Press(EKeys::I))
    {
        // Enter or leave the orbit at exactly the current light direction.
        if(!bSunLocked) LightOffset=FMath::Fmod(LightOffset+(bOrbitLight?1.f:-1.f)*float(T)*45.f,360.f);
        bOrbitLight=!bOrbitLight;
        Change=true;
    }
    const int32 Yaw=int32(Down(EKeys::RightBracket))-int32(Down(EKeys::LeftBracket));
    if(Yaw) { LightOffset=FMath::Fmod(LightOffset+Yaw*72.f*Dt,360.f); Change=true; }
    if(Change)
    {
        Region->Performance.ScatterMode=InkStage>=26?9:0;
        FParse::Value(FCommandLine::Get(),TEXT("MistMode="),Region->Performance.ScatterMode);
        SetSun(T);
        if(!bRunning) { SlideScreen(T); UpdateFixtures(T); LightPortraits(); }
        if(!Yaw)
        {
            Region->CutHistory();
            if(Portrait) Portrait->CutHistory();
            if(PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        }
    }
    if(Press(EKeys::V)) SwitchRoute(Route==3 ? 1 : Route+1);
    if(!bExplore && Press(EKeys::X) && (Mode==6 || Mode==7))
    {
        if(RunningMist() && !bSolo)
        {
            const int32 Last=Mode==7?28:27;
            Take=(Take>=21 && Take<Last)?Take+1:(Take>=Last?0:21);
        }
        else if(Take>=0 && Take<4) ++Take;
        else if(Take==4) Take=6;
        else if(Take==6) Take=7;
        else if(Take==7) Take=9;
        else if(Take==9) Take=10;
        else Take=0;
        if(Mode==7 && Take==1) Take=2;
        if(bSolo)
        {
            const int32 Focus=Take==2 || Take==4 || Take==7 || Take==10 ? 1 : 0;
            for(int I=0;I<Players.Num();++I)
            {
                Players[I]->SetVisibility(I==Focus);
                Interactors[I]->ResetTrack();
            }
            Act(T,0.);
        }
        Scroll=1; Orbit=0;
        Region->CutHistory();
        if(PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        Cinematic(T,0.);
    }
    if(Press(EKeys::SpaceBar)) SwitchRoute(Route==0 ? 3 : 0);
    if(Press(EKeys::P)) bRunning=!bRunning;
    if(Press(EKeys::Z)) MotionSpeed=MotionSpeed>.75f?.5f:MotionSpeed>.35f?.25f:1.f;
    if(Route==3 && Press(EKeys::F5))
    {
        if(TapeState==1)
        {
            const bool Saved=FFileHelper::SaveStringToFile(Region->EndRecording(),*RecordPath,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
            TapeState=Saved ? 3 : -1;
        }
        else
        {
            Region->StartRecording();
            bHaveFeet[0]=bHaveFeet[1]=false;
            for(auto& Driver : Interactors) Driver->ResetTrack();
            Step=0; T=0.; bRunning=true;
            TapeState=1;
        }
    }
    if(Route==3 && Press(EKeys::F6))
    {
        FString Stream;
        if(FFileHelper::LoadFileToString(Stream,*RecordPath) && Region->PlayRecording(Stream))
        {
            Step=0; T=0.; bRunning=true;
            TapeState=2;
        }
        else TapeState=-1;
    }
    if(Press(EKeys::Q))
    {
        TapeState=0;
        Quality=(Quality+1)%4;
        if(RunningMist()) Configure();
        else Region->ApplyQuality(EFlowForgeQuality(Quality));
        Region->Performance.ScatterMode=InkStage>=26?9:0;
        FParse::Value(FCommandLine::Get(),TEXT("MistMode="),Region->Performance.ScatterMode);
        Region->ResetFlow();
    }
    if(Press(EKeys::B))
    {
        Effect=(Effect+1)%14;
        Region->Display=EFlowForgeDisplay(Effect);
        if(Effect==7 || Effect==8) Region->Performance.Reconstruction=EFlowForgeReconstruction::Adaptive;
    }
    if(Press(EKeys::L)) Region->Look.bLighting=!Region->Look.bLighting;
    if(Press(EKeys::K)) Region->Look.bShadows=!Region->Look.bShadows;
    if(Press(EKeys::N)) Region->Look.bSelfShadow=!Region->Look.bSelfShadow;
    if(Press(EKeys::M)) Region->Performance.bMacCormack=!Region->Performance.bMacCormack;
    if(Press(EKeys::T))
    {
        int32 Next=(int32(Region->Performance.Reconstruction)+1)%5;
        Region->Performance.Reconstruction=EFlowForgeReconstruction(Next);
    }
    if(Press(EKeys::F))
    {
        bExplore=!bExplore;
        PC->bShowMouseCursor=!bExplore;
        if(bExplore) PC->SetInputMode(FInputModeGameOnly());
        else
        {
            FInputModeGameAndUI UI;
            UI.SetHideCursorDuringCapture(false);
            PC->SetInputMode(UI);
        }
        Region->CutHistory();
    }
    if (bExplore)
    {
        float DX=0,DY=0;
        PC->GetInputMouseDelta(DX,DY);
        FRotator R=Camera->GetActorRotation();
        R.Yaw+=DX*.18;
        R.Pitch=FMath::Clamp(R.Pitch+DY*.18,-89.,89.);
        FVector V=R.Vector()*(int32(Down(EKeys::W))-int32(Down(EKeys::S)))+
            FRotator(0,R.Yaw+90,0).Vector()*(int32(Down(EKeys::D))-int32(Down(EKeys::A)))+
            FVector::UpVector*(int32(Down(EKeys::E))-int32(Down(EKeys::C)));
        FVector Pos=Camera->GetActorLocation()+V.GetSafeNormal()*Dt*(Down(EKeys::LeftShift)?780:310);
        Pos.Z=FMath::Clamp(Pos.Z,11.,601.);
        Camera->SetActorLocationAndRotation(Pos,R);
    }
    else
    {
        Orbit+=Dt*44*(int32(Down(EKeys::Right))-int32(Down(EKeys::Left)));
        Scroll=FMath::Clamp(Scroll+Dt*.55f*(int32(Down(EKeys::Down))-int32(Down(EKeys::Up))),.16f,2.15f);
        if(!bRunning) Cinematic(T,0.f);
    }

    const bool Left=Down(EKeys::LeftMouseButton);
    if (!bRunning || !Left)
    {
        bMoving=false;
        return;
    }
    if(Route==1 || Route==2)
    {
        FVector2D UV;
        if(UFluid2DSubsystem::GetMouseViewportUV(this,UV))
        {
            if(!bMoving) Solver->AddExplosion(UV,.095f,380,.4f,FLinearColor(.15,.68,1),1);
            else Solver->AddImpulse(LastUV,UV,.023f,FLinearColor(.06,.62,1),.3f);
            LastUV=UV;
            bMoving=true;
        }
        return;
    }
    if(Route!=3) return;
    FVector Origin,Ray;
    bool OK=PC->DeprojectMousePositionToWorld(Origin,Ray);
    if(bExplore) { Origin=Camera->GetActorLocation(); Ray=Camera->GetActorForwardVector(); OK=true; }
    if(!OK || Ray.Z>-.02) { bMoving=false; return; }
    const FVector Hit=Origin+Ray*((4-Origin.Z)/Ray.Z);
    FFlowForgeSource Source;
    Source.Position=Hit;
    Source.Color=Down(EKeys::LeftShift) ? FLinearColor(1.36f,.18f,.041f) : FLinearColor(.028f,.65f,1.13f);
    Source.Radius=bMoving ? 83 : 164;
    Source.Spin=bMoving ? -860 : 310;
    Source.Expansion=bMoving ? 321 : 481;
    Source.Density=bMoving ? 7 : 2.65;
    if(!bMoving) Region->Burst(Source);
    else
    {
        Source.Velocity=FVector2D((Hit-PrevCursor).GetClampedToMaxSize(92.)/Dt*1.8);
        Region->Emit(Source);
    }
    PrevCursor=Hit;
    bMoving=true;
}
