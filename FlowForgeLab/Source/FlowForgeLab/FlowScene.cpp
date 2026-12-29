#include "FlowStage.h"

#include "Animation/AnimSequence.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

namespace FlowScene
{
#include "FlowLayout.inl"

    // BP_AnimCharacter's mesh transform relative to its capsule.
    static const FTransform Local(FRotator(0,270,0),FVector(0,0,-89));
}

void AFlowStage::BuildScene()
{
    using namespace FlowScene;
    if(bHaveRig) return;
    bHaveRig=true;
    auto Light=[&](float Pitch,float Yaw,float Intensity,const FLinearColor& Color,bool bShadow)
    {
        ADirectionalLight* Lamp=GetWorld()->SpawnActor<ADirectionalLight>();
        UDirectionalLightComponent* Beam=CastChecked<UDirectionalLightComponent>(Lamp->GetLightComponent());
        Beam->SetMobility(EComponentMobility::Movable);
        Lamp->SetActorRotation(FRotator(Pitch,Yaw,0));
        Beam->SetIntensity(Intensity);
        Beam->SetLightColor(Color);
        Beam->SetCastShadows(bShadow);
        Rig.Add(Lamp);
    };
    // This is a lightweight relight, not a conversion of the 5.8 sky or level blueprint.
    Light(-46,25,3.35f,FLinearColor(1.f,.94f,.85f),true);
    Light(-13,165,2.65f,FLinearColor(.55f,.76f,1.f),false);
    Light(14,-75,1.65f,FLinearColor(.62f,.8f,1.f),false);

    UStaticMesh* Meshes[]={
        LoadObject<UStaticMesh>(nullptr,TEXT("/Game/LevelPrototyping/Meshes/SM_Cube.SM_Cube")),
        LoadObject<UStaticMesh>(nullptr,TEXT("/Game/LevelPrototyping/Meshes/SM_QuarterCylinder.SM_QuarterCylinder")),
        LoadObject<UStaticMesh>(nullptr,TEXT("/Game/LevelPrototyping/Meshes/SM_Ramp.SM_Ramp")),
        LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/MapTemplates/SM_Template_Map_Floor.SM_Template_Map_Floor"))
    };
    UMaterialInterface* Materials[]={
        LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ThirdPerson/MI_ThirdPersonColWay.MI_ThirdPersonColWay")),
        LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray.MI_PrototypeGrid_Gray"))
    };
    USkeletalMesh* Model=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple"));
    UAnimSequence* ClipAsset=LoadObject<UAnimSequence>(nullptr,TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jog/MF_Unarmed_Jog_Fwd_Right.MF_Unarmed_Jog_Fwd_Right"));
    UMaterialInterface* Metal=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/TemplateResources/MI_Template_BaseOrange_Metal.MI_Template_BaseOrange_Metal"));
    if(!Model || !ClipAsset || !Metal || !Meshes[0] || !Meshes[1] || !Meshes[2] || !Meshes[3] || !Materials[0] || !Materials[1])
    {
        UE_LOG(LogTemp,Error,TEXT("FLOW_STAGE incomplete scene. Close UE and run Tools/PrepareTemplate.py against your UE 5.6 installation."));
        bSceneMissing=true;
        if(bBatch) Finish(false);
        return;
    }
    for(const FPreviewBlock& Block:Blocks)
    {
        UStaticMeshComponent* Mesh=NewObject<UStaticMeshComponent>(this);
        Mesh->SetupAttachment(RootComponent);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetStaticMesh(Meshes[Block.Shape]);
        if(Block.Material>=0) Mesh->SetMaterial(0,Materials[Block.Material]);
        Mesh->SetRelativeTransform(Block.Transform);
        Mesh->RegisterComponent();
        Shapes.Add(Mesh);
    }
    for(const FTransform& At:Runners)
    {
        USkeletalMeshComponent* Body=NewObject<USkeletalMeshComponent>(this);
        Body->SetupAttachment(RootComponent);
        Body->SetMobility(EComponentMobility::Movable);
        Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Body->SetSkeletalMesh(Model);
        Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
        Body->SetRenderCustomDepth(true);
        Body->SetCustomDepthStencilValue(1);
        Body->SetRelativeTransform(Local*At);
        for(int32 I=0;I<Body->GetNumMaterials();++I) Body->SetMaterial(I,Metal);
        Body->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        Body->bEnableUpdateRateOptimizations=false;
        Body->RegisterComponent();
        Body->PlayAnimation(ClipAsset,true);
        Bodies.Add(Body);
    }
    UE_LOG(LogTemp,Display,TEXT("FLOW_STAGE blocks=%d actors=%d clip=%s length=%.4f customDepth=1"),Shapes.Num(),Bodies.Num(),*ClipAsset->GetName(),ClipAsset->GetPlayLength());
}

void AFlowStage::MoveScene(double Time,float DeltaTime)
{
    using namespace FlowScene;
    if(Bodies.Num()!=UE_ARRAY_COUNT(Runners)) return;
    UCameraComponent* Lens=Camera->GetCameraComponent();
    const double CamTime=bFreezeCamera?0.:Time;
    if(Mode==5)
    {
        // A separate studio camera for looking at the masked per-limb wake.
        const double Phase=Time*UE_TWO_PI/9.;
        const double Y=Variant==1?0.:-138.*FMath::Cos(Phase);
        const double Heading=Variant==1?90.:90.*FMath::Clamp(4.*FMath::Sin(Phase+.02),-1.,1.);
        const FTransform Run(FRotator(0,Heading,0),FVector(0,Y,89));
        Bodies[2]->SetWorldTransform(Local*Run);
        Lens->SetFieldOfView(51.f);
        Camera->SetActorLocationAndRotation(FVector(-456,0,101),FRotator(-1.5,0,0));
        return;
    }

    // Reuse all three original actor transforms. The two cameras are host controls.
    if(DeltaTime==0.f)
    {
        for(int32 I=0;I<Bodies.Num();++I)
            Bodies[I]->SetWorldTransform(Local*Runners[I]);
    }
    if(bReference)
    {
        // Perspective editor view saved in the sample's Lvl_ThirdPerson1 map.
        Lens->SetFieldOfView(90.f);
        Camera->SetActorLocationAndRotation(FVector(-212.411613,-87.902893,532.872226),FRotator(-33.775001,72.999991,0));
        return;
    }
    const int32 Hero=Variant==1?1:2;
    FVector Pivot=Runners[Hero].GetLocation()+FVector(0,0,6);
    double A=FMath::DegreesToRadians((Hero==2?35.:146.)+24.*FMath::Sin(.45*CamTime-.82));
    double Radius=427.-32.*FMath::Sin(.5*CamTime-.88);
    FVector Eye=Pivot-FVector(FMath::Cos(A)*Radius,FMath::Sin(A)*Radius,-(125.+26.*FMath::Cos(.39*CamTime)));
    Lens->SetFieldOfView(52.f);
    Camera->SetActorLocationAndRotation(Eye,(Pivot-Eye).Rotation());
}
