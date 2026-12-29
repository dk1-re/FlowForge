#include "FlowStage.h"
#include "DuetMotion.h"
#include "GalleryGeometry.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace
{
    using namespace ForgeSet;

    // A little armillary pendant. Both meshes are purely decorative. The
    // visible bulb is unlit and never injects native lights into the renderer.
    void Pendant(FMesh& Cage,FMesh& Bulb,bool Cool)
    {
        const C Gold=Paint(0xf5b25d),Oxide=Paint(0x60321d);
        const C Spark=Paint(Cool?0x589ffd:0xff8f2e);
        Cage.Pillar(Up(29),84,1.6,1.6,Oxide,8);
        Cage.Pillar(Up(14),16,7.5,2.,Gold,10);
        Cage.Pillar(Up(12),7,17.,7.,Oxide,12);
        Cage.Pillar(Up(11),2.4,18.,18.,Gold,12);
        Cage.Pillar(Up(-11),2.,15.,15.,Gold,12);
        Cage.Pillar(Up(-14),3.2,8.,14.,Oxide,12);
        for(int J=0;J<6;++J)
        {
            V A=XY(Tau*J/6);
            V P=A*13.;
            Cage.Beam(P+Up(-11),A*15.+Up(12),1.5,1.5,Gold);
            Cage.Beam(A*15.+Up(11),A*21.+Up(1.),1.,1.,Gold);
            Cage.Beam(A*21.+Up(1.),P+Up(-11.),1.,1.,Gold);
        }
        Bulb.Pillar(Up(-9),20,9.,12.,Spark,12);
        Bulb.Pillar(Up(-17),4,4.,8.,Paint(0xffce91),10);
    }
}

void AFlowStage::BuildFixtures()
{
    if(!bShowLamp) return;
    for(int32 J=0;J<LampCount;++J)
    {
        ForgeSet::FMesh FrameMesh,LampMesh;
        Pendant(FrameMesh,LampMesh,J%4==1 || (LampLayout==8 && J%4==3));
        for(int32 K=0;K<2;++K)
        {
            UMaterialInterface* Metal=LoadObject<UMaterialInterface>(nullptr,K?
                TEXT("/Game/Forge/M_FlowGlow.M_FlowGlow"):TEXT("/Game/Forge/M_FlowBrass.M_FlowBrass"));
            auto* M=NewObject<UProceduralMeshComponent>(this);
            M->SetupAttachment(RootComponent);
            M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            M->SetCastShadow(false);
            M->SetMaterial(0,Metal);
            (K?LampMesh:FrameMesh).Upload(*M);
            M->RegisterComponent();
            Fixtures.Add(M);
        }
    }
}

void AFlowStage::UpdateFixtures(double Time)
{
    if(!Portrait) return;
    Portrait->NightBlend=Night;
    Portrait->Lamps.Reset();
    if(!LampCount || InkStage<28 || !bUseFixtures)
    {
        for(auto& Part:Fixtures) Part->SetVisibility(false);
        return;
    }
    // The two controls are independent. Freeze the rig while keeping the
    // performance live, or freeze the subjects during a beam sweep.
    const double T0=bStillLamp?0.:Time;
    const double Now=MotionOffset+(bFixedPose?0.:T0);
    const FVector A=DuetMotion->Position(0,Now);
    const FVector B=DuetMotion->Position(1,Now);
    const FVector Center=(A+B)*.5;
    const FVector Lift(0,0,1);
    const float Dimmer=bSunset?FMath::SmoothStep(.38f,.9f,Night):1.f;
    const bool Blackout=LampOff>=0 && Step>=LampOff;
    for(int32 I=0;I<LampCount;++I)
    {
        auto& L=Portrait->Lamps.AddDefaulted_GetRef();
        const int32 K=I%4;
        const double Sign=(I%2)?1.:-1.;
        const double Phase=T0*.83+I*.9;
        const double S=FMath::Sin(Phase),C=FMath::Cos(Phase);
        const double Lane=double(I+.5)/LampCount;
        FLinearColor Colors[4]={
            FLinearColor(1.f,.55f,.245f),FLinearColor(.19f,.52f,1.f),
            FLinearColor(1.f,.28f,.125f),FLinearColor(.94f,.6f,.255f)};
        FVector Target=Center+Lift*75;
        float Bright=1.f;
        L.Importance=I==0?2.f:1.f;
        L.bShadows=bLampShadows;
        L.InnerDegrees=14; L.OuterDegrees=29; L.Range=630.f;
        if(LampLayout==8 && I<6)
        {
            // Keep the pendants, BRDF, shadow atlas and beam volume on the same
            // transforms. The key pair sweeps across the two runners.
            Colors[0]=FLinearColor(1.f,.53f,.235f);
            Colors[1]=FLinearColor(.14f,.52f,1.f);
            Colors[2]=FLinearColor(1.f,.325f,.096f);
            Colors[3]=FLinearColor(.17f,.39f,1.f);
            if(I<2)
            {
                const double Sweep=FMath::Sin(T0*.96+I*2.7);
                L.Position=Center+FVector(Sign*(142.+30.*C),Sign*(227.+12.*S),314.+11.*C);
                Target=Center+FVector(38.*S,-Sign*(31.+79.*Sweep),98.+15.*C);
                L.Range=725.f;
                L.InnerDegrees=9.1f; L.OuterDegrees=20.8f;
                Bright=I?2.57f:2.64f;
            }
            else if(I<4)
            {
                L.Position=FVector(Sign*512.,-Sign*226.,342.);
                Target=FVector(Sign*354.+46.*S,Sign*72.,17.);
                L.InnerDegrees=8.2f; L.OuterDegrees=17.f; L.Range=764.f;
                Bright=4.9f;
            }
            else
            {
                // A narrower pair grazes the wake. The two headings cancel
                // laterally in a turn so use their signed longitudinal motion.
                const double Trailing=-.5*(
                    FMath::Cos(FMath::DegreesToRadians(double(DuetMotion->Heading(0,Now))))+
                    FMath::Cos(FMath::DegreesToRadians(double(DuetMotion->Heading(1,Now)))));
                const double Spread=FMath::SmoothStep(117.,400.,FMath::Abs(A.Y-B.Y));
                const double PhaseB=T0*1.23+I*1.67;
                const double Track=FMath::Sin(PhaseB);
                L.Position=Center+FVector(Trailing*(268.+51.*C)+41.*Sign,
                    Sign*(236.+26.*S),277.+14.*S);
                Target=Center+FVector(Trailing*(136.+64.*Track),
                    Sign*(-32.+131.*Spread+62.*Track),19.);
                L.InnerDegrees=4.5f; L.OuterDegrees=11.6f; L.Range=681.f;
                Colors[0]=FLinearColor(1.f,.42f,.09f);
                Colors[1]=FLinearColor(.16f,.64f,1.f);
                Bright=Backlight*(I==4?5.8f:4.48f);
            }
        }
        else if(LampLayout==1 || (LampLayout==0 && I>=4))
        {
            // Stationary pools covering the length of the aisle.
            const double X=(Lane-.5)*2540.;
            L.Position=FVector(X-54.,Sign*193,326);
            Target=FVector(X+33.,Sign*76,12);
            L.Range=538.f; L.InnerDegrees=13; L.OuterDegrees=24;
            Bright=3.7f;
        }
        else if(LampLayout==2 || LampLayout==5)
        {
            // Dense overlap for the reference and budget experiments.
            const double Heading=Lane*UE_TWO_PI+.25;
            L.Position=Center+FVector(233.*FMath::Cos(Heading),227.*FMath::Sin(Heading),277.+I%3*32.);
            Target=Center+FVector(52.*S,95.*C,79.);
            L.InnerDegrees=19; L.OuterDegrees=36;
            Bright=LampCount>4?13.f/LampCount:2.65f;
            if(LampLayout==5) { L.Position.X-=Center.X; L.Position.Y-=Center.Y; }
        }
        else if(LampLayout==3)
        {
            // The plane at y=-216 separates the source from both people.
            L.Position=Center+FVector(-94.,-260.,248.);
            Target=Center+Lift*96.;
            L.InnerDegrees=24; L.OuterDegrees=41; Bright=3.5f;
        }
        else if(LampLayout==6 || LampLayout==7)
        {
            // Verification rig. Shine past a visible or off-screen partner.
            Target=A+Lift*141.;
            const FVector Blocker=B+Lift*153.;
            L.Position=Blocker+(Blocker-Target).GetSafeNormal()*155.+Lift*5.;
            L.InnerDegrees=12; L.OuterDegrees=24; L.Range=845.f; Bright=4.2f;
            if(LampLayout==7)
            {
                // One moving source in world space. Following the subjects
                // only sets the stage origin. Visibility still comes entirely
                // from the current pose and the perspective depth test.
                const double Trace=FMath::SmoothStep(1.36,3.94,T0);
                const FVector Across=FVector::CrossProduct(Lift,Blocker-Target).GetSafeNormal();
                L.Position+=Across*(177.*(1.-2.*Trace));
                L.Position.Z+=8.+9.*FMath::Cos(UE_DOUBLE_PI*Trace);
                Bright=4.85f;
            }
        }
        else if(LampLayout==4)
        {
            // Look along the two shoulders. A caster behind the camera
            // edge must still write the spotlight atlas.
            L.Position=B+FVector(18.,246.,225.);
            Target=A+Lift*108.;
            L.InnerDegrees=19; L.OuterDegrees=37; L.Range=760.f; Bright=3.9f;
        }
        else if(I==0)
        {
            L.Position=Center+FVector(-212.+68.*C,-169.+55.*S,291.);
            Target=Center+FVector(44.*C,151.*FMath::Sin(1.67*T0-.43),106.+24.*C);
            L.InnerDegrees=13; L.OuterDegrees=29; L.Range=633.f; Bright=3.2f;
        }
        else if(I==1)
        {
            L.Position=Center+FVector(235.,207.,327.);
            Target=Center+FVector(-33.,18.+39.*S,67.);
            L.InnerDegrees=15; L.OuterDegrees=32; Bright=3.85f;
        }
        else
        {
            L.Position=FVector(Sign*436.,Sign*146.,331.);
            Target=FVector(Sign*366.,-Sign*36.,36.);
            L.InnerDegrees=12; L.OuterDegrees=31; L.Range=566.f;
            Bright=4.18f;
        }
        L.Direction=(Target-L.Position).GetSafeNormal();
        if(LampTurn>=0 && Step>=LampTurn) L.Direction=L.Direction.RotateAngleAxis(110.,Lift);
        const bool Enabled=!Blackout && (uint32(LampSwitch)&(1u<<I))!=0;
        L.Radiance=Colors[K]*(Enabled?Bright*LampPower*Dimmer:0.f);
        for(int32 J=0;J<2;++J) if(Fixtures.IsValidIndex(I*2+J))
        {
            auto* Part=Fixtures[I*2+J].Get();
            Part->SetVisibility(bShowLamp && (J==0 || (Enabled && Dimmer>.05f)));
            Part->SetRelativeLocation(L.Position);
        }
    }
}
