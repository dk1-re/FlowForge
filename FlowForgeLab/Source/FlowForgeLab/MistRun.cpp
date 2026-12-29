#include "FlowStage.h"

#include "Components/PoseableMeshComponent.h"
#include "DuetMotion.h"
#include "Misc/CommandLine.h"

void AFlowStage::ConfigureRun()
{
    const TCHAR* Cmd=FCommandLine::Get();
    auto& L=Region->Look;
    auto& Q=Region->Performance;
    L.bVolumeWake=true;
    L.InitialMist=1.09f;
    L.MistTint=FLinearColor(.43f,.58f,.81f);
    L.Ambient=FLinearColor(.068f,.103f,.195f);
    L.Turbulence=86;
    L.Wind=FVector2D(9.,7.);
    L.Vorticity=3.45f;
    L.Extinction=.0059f;
    L.VelocityDecay=1.24f;
    L.DensityDecay=.168f;
    L.Recovery=.242f;
    L.HeightFalloff=2.78f;
    L.Detail=.87f;
    L.Anisotropy=.25f;
    L.WakeGain=.76f;
    L.WakeOpacity=.88f;
    L.WakeDetail=.92f;
    L.WakeDecay=1.42f;
    L.WakeCurl=1.36f;
    L.WakeLift=.88f;
    L.ShaftGain=1.04f;
    Q.Samples=Quality==3?96:Quality==2?65:Quality==1?38:23;
    Q.bBlueNoise=false;
    if(Quality==3) Q.Width=608;
    FParse::Value(Cmd,TEXT("WakeGain="),L.WakeGain);
    FParse::Value(Cmd,TEXT("WakeOpacity="),L.WakeOpacity);
    FParse::Value(Cmd,TEXT("WakeLift="),L.WakeLift);
    FParse::Value(Cmd,TEXT("WakeCurl="),L.WakeCurl);
    FParse::Value(Cmd,TEXT("WakeDetail="),L.WakeDetail);
    FParse::Value(Cmd,TEXT("WakeDecay="),L.WakeDecay);
    FParse::Value(Cmd,TEXT("ShaftGain="),L.ShaftGain);
    FParse::Value(Cmd,TEXT("MistReturn="),L.Recovery);
    FParse::Value(Cmd,TEXT("MistDrag="),L.VelocityDecay);
    if(FParse::Param(Cmd,TEXT("WakeReverse"))) Swap(L.WarmWake,L.ColdWake);
    WakeLight=L.WakeGain;
    WakeAlpha=L.WakeOpacity;
}

void AFlowStage::UpdateRunOptics()
{
    // Comparing the layers does not flush the field or restart the animation.
    Region->Look.Extinction=bShowMist?MistExtinction:0.f;
    Region->Look.WakeGain=bShowWake?WakeLight:0.f;
    Region->Look.WakeOpacity=bShowWake?WakeAlpha:0.f;
    Region->CutHistory();
}

void AFlowStage::TrailStep(int32 Index,double Now,float Dt)
{
    auto* Mesh=Players[Index].Get();
    const FVector Root=DuetMotion->Position(Index,Now);
    const FVector Ahead=FRotator(0.,DuetMotion->Heading(Index,Now),0.).Vector();
    const FVector Across=FVector::CrossProduct(FVector::UpVector,Ahead);
    const FVector Up(0,0,1);
    const float SampleSpeed=float(DuetMotion->Speed(Index,Now));
    const float Speed=bFixedPose || SampleSpeed<.001f ? 0.f : SampleSpeed;
    const float Run=FMath::SmoothStep(25.f,265.f,Speed);
    const float Pace=Speed/300.f;
    const float Amount=Interactors[Index]->bDye ? WakeSource*Pace*(.27f+.73f*Run) : 0.f;
    const bool Stir=Interactors[Index]->bStir;
    const FLinearColor Color=Index?FLinearColor(1.f,.042f,.001f):FLinearColor(.001f,.55f,1.f);
    int32 Slot=0;
    auto Source=[&](FVector P,float Radius,float Dye,FVector Force,float Spin,float Spread)
    {
        // All six slots remain present, including on a stationary foot. The
        // fixed step integrator can therefore mix adjacent samples by index.
        FFlowForgeSource S;
        S.Position=P;
        S.Radius=Radius;
        S.Color=Color;
        S.Density=Dye;
        S.Seed=11+Index*271+Slot++*47;
        if(Stir)
        {
            S.Velocity=FVector2D(Force);
            S.Spin=Spin;
            S.Expansion=Spread;
        }
        Region->Emit(S);
    };
    // Part the bank at the knees. Negative mass is applied only to the
    // suspended mist. The coloured plume is free to fold back into that gap.
    Source(Root+Ahead*15.+Up*22.,43.f,-3.55f*Pace,Ahead*(1.32*Speed),0,Speed*3.6f);
    Source(Root-Ahead*24.+Up*24.,29.f,14.5f*Amount,-Ahead*(Speed*1.58),0,Speed*.77f);
    for(int32 Foot=0;Foot<2;++Foot)
    {
        const int32 I=Index*2+Foot;
        const double Side=Foot?1.:-1.;
        const double Shoe=Index?16.668:11.792;
        const FTransform Ankle=Mesh->GetSocketTransform(Foot?TEXT("foot_r"):TEXT("foot_l"));
        const FVector Heel=Ankle.TransformPosition(FVector(-2.3,0,-Shoe-.32));
        const FVector Toe=Ankle.TransformPosition(FVector(Index?14.9:15.2,0,-Shoe+.04));
        const FVector Center=(Heel+Toe)*.5;
        FVector Delta=bHaveFeet[Index]?Center-ShoeHistory[I]:FVector::ZeroVector;
        ShoeHistory[I]=Center;
        if(Delta.SizeSquared()>10000.) Delta=FVector::ZeroVector;
        const FVector V=Delta/FMath::Max(.001,double(Dt));
        const float Low=1.f-FMath::SmoothStep(1.6f,18.f,float(FMath::Min(Heel.Z,Toe.Z)-Root.Z));
        const float Drop=FMath::Clamp(float(-V.Z/236.),0.f,1.f);
        const float Lift=FMath::Clamp(float(V.Z/196.),0.f,1.f);
        const float Contact=Low*(.58f+.85f*Drop+.48f*Lift);
        const FVector FootAt=Center-Delta*.5;
        const FVector Push=-Ahead*(1.27+.97*Contact)+Across*(Side*(1.26+.59*Contact));
        const float Spin=float(Side)*Speed*(6.9f+6.7f*Contact);
        Source(FootAt-Ahead*6.+Up*9.,22.f+5.f*Contact,Amount*(5.8f+24.f*Contact),
            Push*Speed,Spin,Speed*(.8f+2.9f*Contact));
        // The raised back foot peels off a secondary wisp. Its height, phase
        // and lateral position are all inherited from the evaluated pose.
        const float Back=FMath::SmoothStep(-14.f,38.f,float((Root-FootAt)|Ahead));
        const FVector Scuff=FootAt-Ahead*(17.+15.*Back)+Across*(15.*Side)+Up*(19.+14.*Lift+5.*Back);
        Source(Scuff,19.f+4.f*Back,Amount*(2.4f+16.f*Back+8.7f*Lift),
            (Across*(Side*.8)-Ahead*2.67)*Speed,-Spin*.85f,Speed*.62f);
    }
    bHaveFeet[Index]=true;
}

int32 AFlowStage::RunLens(double Clock) const
{
    if(Take!=28) return Take;
    if(Mode!=7) return 0;
    // Match cuts to the runners, independently of frame rate, slow motion
    // and replays. Two laps share the path but exhibit different angles.
    const double U=(MotionOffset+Clock+1.36)/DuetMotion->Duration();
    const double Beat=U-2.*FMath::FloorToDouble(U*.5);
    if(Beat<.218) return 0;
    if(Beat<.354) return 23;
    if(Beat<.507) return 22;
    if(Beat<.717) return 0;
    if(Beat<.852) return 25;
    if(Beat<1.184) return 21;
    if(Beat<1.337) return 26;
    if(Beat<1.502) return 0;
    if(Beat<1.709) return 27;
    if(Beat<1.899) return 22;
    return 24;
}

void AFlowStage::RunCamera(int32 Lens,double Clock,FVector A,FVector B,FVector& Eye,FVector& Target,float& Fov) const
{
    // The two runners bend in opposite directions. Use the midpoint and the
    // lane spacing, never the ill-defined average of their two yaw angles.
    const FVector Center=(A+B)*.5;
    const double Phase=UE_TWO_PI*(MotionOffset+Clock)/DuetMotion->Duration();
    const double Spread=FMath::SmoothStep(117.,400.,FMath::Abs(A.Y-B.Y));
    const double Track=FMath::Sin(Phase*2.-.53);
    const double Drift=FMath::Cos(Phase*2.+.91);
    const double Y=FMath::Clamp(double(RunLateral),-1.1,1.1);
    const double W=1.-Spread;
    // Both lenses and their sightlines stay inside the rows of columns.
    FVector Place(-381.+60.*Track-64.*Spread,(144.+83.*Track)*W+54.*Drift*Spread,
        149.+32.*Track+161.*Spread);
    FVector Focus(59.*W*(.72+.28*Track)-43.*Spread,0,79.-25.*Spread);
    double Angle=60.+12.*Spread;
    if(Lens==21)
    {
        Place=FVector(384.+48.*Spread,-177.*W-39.*Drift,241.+108.*Spread+22.*Track);
        Focus=FVector(58.*W-43.*Spread,0,76.-10.*Spread);
        Angle=65.+9.*Spread;
    }
    if(Lens==22)
    {
        Place=FVector(-202.+65.*Track,105.*W+40.*Drift,482.+81.*Spread);
        Focus=FVector(66.*W-48.*Spread,0,33.+36.*Spread);
        Angle=69.+9.*Spread;
    }
    if(Lens==23)
    {
        Place=FVector(-182.-199.*Spread,246.-173.*Spread,116.+176.*Spread);
        Focus=FVector(66.*W,0,80.-15.*Spread);
        Angle=71.7+8.*Spread;
    }
    if(Lens==24)
    {
        Place=FVector(-305.-128.*Spread,51.*Drift,124.+92.*Spread);
        Focus=FVector(0,0,108.-34.*Spread);
        Angle=50.+22.*Spread;
    }
    if(Lens==25)
    {
        Place=FVector(333.+102.*Spread,143.*Spread+73.*Track,158.+111.*Spread);
        Focus=FVector(23.*W-63.*Spread,0,77.-8.*Spread);
        Angle=66.+7.*Spread;
    }
    if(Lens==26)
    {
        // Skim the surface of the bank with the pendants at the top of frame.
        Place=FVector(-410.-54.*Spread,81.+35.*Drift,81.+144.*Spread);
        Focus=FVector(61.*W-45.*Spread,0,96.-17.*Spread);
        Angle=64.+12.*Spread;
    }
    if(Lens==27)
    {
        // A wider reverse along the floor shows both envelopes opening out.
        Place=FVector(478.+60.*Spread,-53.-41.*Drift,147.+119.*Spread);
        Focus=FVector(76.*W-54.*Spread,0,69.-24.*Spread);
        Angle=61.+11.*Spread;
    }
    if(Take==28)
    {
        if(Lens==26) Place.Y*=.19;
        if(Lens==0)
        {
            const double U=(MotionOffset+Clock+1.36)/DuetMotion->Duration();
            if(U-2.*FMath::FloorToDouble(U*.5)>=1.) Place.Y*=-1.;
        }
    }
    Place.Y*=Y;
    Place.Z+=FMath::Clamp(double(RunHeight),-100.,220.);
    Eye=Center+Place;
    Target=Center+Focus;
    Fov=FMath::Clamp(float(Angle)*RunFraming,31.f,99.f);
}
