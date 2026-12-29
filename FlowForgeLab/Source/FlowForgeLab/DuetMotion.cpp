#include "DuetMotion.h"
#include "Misc/CommandLine.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace Duet
{
    using V=FVector;
    using Q=FQuat;
    constexpr double Pi=UE_DOUBLE_PI;
    constexpr double Tau=2*Pi;
    constexpr double Deg=Pi/180.;
    constexpr double Floor=.32; // highest brass inlay is 0.30 cm
    static const V X(1,0,0),Y(0,1,0),Z(0,0,1);
    static double Ease(double A,double B,double T) { return FMath::SmoothStep(A,B,T); }
    static double Unit(double T) { return FMath::Clamp(T,0.,1.); }
    static double Wrap(double S,double L) { return S-L*FMath::FloorToDouble(S/L); }
    static double Diff(double To,double From) { return FMath::UnwindDegrees(To-From); }
    static Q Rot(double Pitch,double Yaw,double Roll=0) { return FRotator(Pitch,Yaw,Roll).Quaternion(); }
    static Q YawQ(double Yaw) { return Q(Z,Yaw*Deg); }
    static V Ahead(double Yaw) { return V(FMath::Cos(Yaw*Deg),FMath::Sin(Yaw*Deg),0); }
    static V Across(double Yaw) { return Z^Ahead(Yaw); }

    struct FStride
    {
        double U=0,Arc=0,Speed=0;
    };
    struct FRoot
    {
        V P;
        double Yaw;
    };

    // One coordinate for the stride and one for the travelled distance.
    // Cubic uniform splines are monotone for nondecreasing control points.
    // Solving T(u) synchronizes the two at arbitrary presentation rates,
    // including the stationary hold where dS/dt is zero.
    struct FRoute
    {
        struct FKey { double T,S; };
        TArray<FKey> Knots;
        TArray<FVector2D> Corner;
        double Lap=0,Distance=0,Length=0,Bend=0,Width=0;
        int32 Steps=0;
        V Axis,Side,Origin;
        int32 K=0, Mode=6, Test=0;

        void Set(int32 InMode,int32 InTest,int32 Performer)
        {
            K=Performer; Mode=InMode; Test=InTest;
            const double Sign=K?1.:-1.;
            Knots.Reset();
            Lap=0; Distance=0;
            auto Add=[&](double Stride,double Duration)
            {
                Knots.Add({Lap,Distance});
                Lap+=Duration;
                Distance+=Stride;
            };
            auto Step=[&](double Stride)
            {
                const double Duration=.536-.075*Ease(32,72,Stride)-.132*Ease(65,106,Stride);
                Add(Stride,Duration);
            };
            auto Row=[&](std::initializer_list<double> List)
            {
                for(double S:List) Step(S);
            };
            const bool Wall=Mode==10 || Test==7;
            if(Wall || Mode==11)
            {
                const bool Mask=Test==7;
                const int32 Count=Mask?4:8;
                const double Straight=Mask?14.:Wall?47.:52.;
                const int32 Curve=Wall?6:7;
                const double Stride=Mask?17.:Wall?38.:53.;
                Length=Count*Straight;
                Bend=Curve*Stride;
                for(int32 J=0;J<2;++J)
                {
                    for(int32 I=0;I<Count;++I) Step(Straight);
                    for(int32 I=0;I<Curve;++I) Step(Stride);
                }
                Axis=Wall?V(0,-Sign,0):V(K?1.:-1.,0,0);
                Side=Wall?X:V(0,-Sign,0);
            }
            else if(Mode==7)
            {
                // A separate uninterrupted tracking take. The straight and
                // the shorter bend steps share a cadence and stay in phase.
                Bend=275.;
                for(int32 J=0;J<2;++J)
                {
                    for(double S:{58.,73.,88.,97.,101.,103.,103.,103.,103.,103.,103.,101.,97.,88.,73.,58.})
                        Add(S,.344+.027*(1.-Ease(58.,98.,S)));
                    if(J==0) Length=Distance;
                    for(int32 I=0;I<5;++I) Add(55.,.369);
                }
                Axis=-X;
                Side=Y*Sign;
            }
            else
            {
                // Walk out of a short hold, gather speed and brake in steps.
                // The turn has zero curvature discontinuity at its two ends.
                for(int32 J=0;J<4;++J) Add(0,.414);
                Row({28,49,58,62,65,72,84,94,101,106,106,106,106,103,97,84,73,62,55,49});
                const double Brake=68;
                Length=Distance+Brake;
                Bend=6*46.;
                Row({46,46,46,46,46,46});
                const int32 Back=20;
                double Weights[Back];
                double Sum=0;
                for(int32 I=0;I<Back;++I)
                {
                    const double S=FMath::Min(I,Back-1-I);
                    Weights[I]=50+62*Ease(-.8,6.4,S);
                    Sum+=Weights[I];
                }
                for(double S:Weights) Step(S*Length/Sum);
                Row({46,46,46,46,46,46});
                Row({44,24});
                check(FMath::IsNearlyEqual(Distance,2*(Bend+Length),.001));
                for(auto& Key:Knots) Key.S+=Brake;
                Axis=-X;
                Side=Y*Sign;
            }
            Steps=Knots.Num();
            check(Steps%2==0);
            Corner.Reset();
            FVector2D P=FVector2D::ZeroVector;
            Corner.Add(P);
            for(int32 I=0;I<256;++I)
            {
                const double A=Angle((I+.5)/256.);
                P+=FVector2D(FMath::Cos(A),FMath::Sin(A))*(Bend/256.);
                Corner.Add(P);
            }
            Width=P.Y;
            if(Wall)
            {
                Origin=V(Test==7?129:(K?365:167),Test==7?(K?165:-212):0,Floor)-Side*Width*.5;
            }
            else if(Mode==11) Origin=-Side*(Width*.5)+Z*Floor;
            else Origin=V(K?11.:-11.,Sign*57,Floor);
        }
        static double Angle(double T)
        {
            // Smoothly build curvature over 16% at each end of the turn.
            constexpr double R=.16;
            if(T<R) return Pi*.5*T*T/R/(1-R);
            if(T>1-R) return Pi-Pi*.5*(1-T)*(1-T)/R/(1-R);
            return Pi*(T-.5*R)/(1-R);
        }
        FRoot Point(double S) const
        {
            S=Wrap(S,Distance);
            const bool Back=S>=Length+Bend;
            if(Back) S-=Length+Bend;
            double A=0,Along=S,Over=0;
            if(S>=Length)
            {
                const double U=Unit((S-Length)/Bend);
                A=Angle(U);
                const double J=U*256.;
                const int32 I=FMath::Min(255,int32(J));
                FVector2D C=FMath::Lerp(Corner[I],Corner[I+1],J-I);
                Along=Length+C.X;
                Over=C.Y;
            }
            if(Back) { Along=Length-Along; Over=Width-Over; A+=Pi; }
            V P=Origin+Axis*(Along-Length*.5)+Side*Over;
            const V Dir=Axis*FMath::Cos(A)+Side*FMath::Sin(A);
            return {P,FMath::RadiansToDegrees(FMath::Atan2(Dir.Y,Dir.X))};
        }
        FKey Key(int32 I) const
        {
            const int32 Index=(I%Steps+Steps)%Steps;
            const int32 Cycle=(I-Index)/Steps;
            const FKey& A=Knots[Index];
            return {A.T+Lap*Cycle,A.S+Distance*Cycle};
        }
        // The spline domain is step count and the range is elapsed time.
        // Call At(seconds) for the inverse, including the pause at the start.
        FStride Sample(double U,double* DTime=nullptr,double* TimeAtU=nullptr) const
        {
            int32 I=FMath::FloorToInt(U);
            double A=U-I,B=1-A;
            const double W[]={B*B*B/6.,(4.+A*A*(3*A-6))/6.,(4.+B*B*(3*B-6))/6.,A*A*A/6.};
            const double D[]={-.5*B*B,A*(1.5*A-2),B*(2-1.5*B),.5*A*A};
            double S=0,T=0,DS=0,DT=0;
            for(int J=0;J<4;++J)
            {
                const FKey P=Key(I+J-1);
                S+=P.S*W[J]; T+=P.T*W[J];
                DS+=P.S*D[J]; DT+=P.T*D[J];
            }
            if(DTime) *DTime=DT;
            if(TimeAtU) *TimeAtU=T;
            return {U,S,FMath::Max(0.,DS/DT)};
        }
        double Gait(double Velocity) const
        {
            return Mode==7 && Test!=7 ? .56+.44*Ease(149,291,Velocity) : Ease(140,305,Velocity);
        }
        FStride At(double Seconds) const
        {
            const double T=Wrap(Seconds-(K?.105:0.)+(Mode==7 && Test!=7 ? 1.79 : .0),Lap);
            int32 Lo=0,Hi=Steps;
            while(Hi-Lo>1)
            {
                const int Mid=(Hi+Lo)/2;
                if(Knots[Mid].T<=T) Lo=Mid; else Hi=Mid;
            }
            double U=Lo+(T-Knots[Lo].T)/(Key(Hi).T-Knots[Lo].T);
            for(int J=0;J<3;++J)
            {
                double DT,TimeAtU;
                Sample(U,&DT,&TimeAtU);
                U-=(TimeAtU-T)/DT;
            }
            return Sample(U);
        }
    };

    struct FUpper
    {
        V Arm[2],Forearm[2];
        double Shoulder=0,ShoulderRoll=0,Pelvis=0,PelvisRoll=0,Neck=0;
        static FUpper Mix(const FUpper& A,const FUpper& B,double Alpha)
        {
            FUpper C;
            for(int32 I=0;I<2;++I)
            {
                C.Arm[I]=FMath::Lerp(A.Arm[I],B.Arm[I],Alpha);
                C.Forearm[I]=FMath::Lerp(A.Forearm[I],B.Forearm[I],Alpha);
            }
            C.Shoulder=FMath::Lerp(A.Shoulder,B.Shoulder,Alpha);
            C.ShoulderRoll=FMath::Lerp(A.ShoulderRoll,B.ShoulderRoll,Alpha);
            C.Pelvis=FMath::Lerp(A.Pelvis,B.Pelvis,Alpha);
            C.PelvisRoll=FMath::Lerp(A.PelvisRoll,B.PelvisRoll,Alpha);
            C.Neck=FMath::Lerp(A.Neck,B.Neck,Alpha);
            return C;
        }
    };

    // Bake a small, rig-independent table from the installed UE template clips
    // at load. Work in direction space so lengths come from the new character.
    // Align cycles at left mid-support (not at the clip boundary) and crossfade
    // the wrap to remove the original advancing root and the different take ends.
    struct FClip
    {
        TArray<FUpper> Frames;
        double Duration=0;
        bool Load(const FString& Rel,double First,double Cycle,int32 Repeats)
        {
            FString Name;
            Rel.Split(TEXT("/"),nullptr,&Name,ESearchCase::CaseSensitive,ESearchDir::FromEnd);
            const FString Path=TEXT("/Game/Characters/Mannequins/Anims/Unarmed/")+Rel+TEXT(".")+(Name.IsEmpty()?Rel:Name);
            UAnimSequence* Src=LoadObject<UAnimSequence>(nullptr,*Path);
            if(!Src || !Src->GetSkeleton()) { UE_LOG(LogTemp,Error,TEXT("DUET missing %s"),*Path); return false; }
            const auto& Ref=Src->GetSkeleton()->GetReferenceSkeleton();
            TArray<int32> Ids;
            TSet<int32> Used;
            for(const TCHAR* N:{TEXT("upperarm_l"),TEXT("upperarm_r"),TEXT("lowerarm_l"),TEXT("lowerarm_r"),
                                TEXT("hand_l"),TEXT("hand_r"),TEXT("thigh_l"),TEXT("thigh_r"),TEXT("head"),TEXT("pelvis")})
            {
                int32 I=Ref.FindBoneIndex(N);
                if(I<0) return false;
                Ids.Add(I);
                while(I!=-1)
                {
                    Used.Add(I);
                    I=Ref.GetParentIndex(I);
                }
            }
            TArray<int32> Joints=Used.Array();
            Joints.Sort();
            TArray<FTransform> CS;
            CS.SetNum(Ref.GetNum());
            const FTransform Align(FRotator(0,-90,0));
            auto Extract=[&](double T)
            {
                FAnimExtractContext Context(FMath::Clamp(T,0.,Src->GetPlayLength()));
                for(int32 J:Joints)
                {
                    FTransform L=Ref.GetRefBonePose()[J];
                    Src->GetBoneTransform(L,FSkeletonPoseBoneIndex(J),Context,false);
                    int32 Parent=Ref.GetParentIndex(J);
                    CS[J]=L*(Parent<0?Align:CS[Parent]);
                }
                auto P=[&](int32 I) { return CS[Ids[I]].GetLocation(); };
                FUpper A;
                for(int32 I=0;I<2;++I)
                {
                    A.Arm[I]=(P(I+2)-P(I)).GetSafeNormal();
                    A.Forearm[I]=(P(I+4)-P(I+2)).GetSafeNormal();
                }
                const V Span=P(1)-P(0),Legs=P(7)-P(6),Spine=P(8)-P(9);
                A.Shoulder=FMath::Atan2(-Span.X,Span.Y)/Deg;
                A.ShoulderRoll=-Span.Rotation().Pitch;
                A.Pelvis=FMath::Atan2(-Legs.X,Legs.Y)/Deg;
                A.PelvisRoll=-Legs.Rotation().Pitch;
                A.Neck=FMath::Atan2(Spine.X,Spine.Z)/Deg;
                return A;
            };
            Duration=Src->GetPlayLength();
            const int32 N=Repeats==0?256:120;
            Frames.Reset(N);
            for(int32 I=0;I<N;++I)
            {
                double P=double(I)/N;
                if(!Repeats)
                {
                    Frames.Add(Extract(Duration*P));
                    continue;
                }
                FUpper A=Extract((First+Cycle*P)/60.);
                for(int32 J=1;J<Repeats;++J)
                {
                    FUpper B=Extract((First+Cycle*(P+J))/60.);
                    A=FUpper::Mix(A,B,1./(J+1));
                }
                if(P<.15)
                {
                    // Samples either side of the wrap share the same source loop.
                    FUpper B=Extract((First+Cycle*(P+1))/60.);
                    A=FUpper::Mix(B,A,Ease(.0,.15,P));
                }
                if(P>.85)
                {
                    FUpper B=Extract((First+Cycle*P)/60.);
                    A=FUpper::Mix(A,B,Ease(.85,1.,P));
                }
                Frames.Add(A);
            }
            return true;
        }
        FUpper At(double Phase) const
        {
            const double F=Wrap(Phase,1.)*Frames.Num();
            const int32 I=FMath::FloorToInt(F);
            return FUpper::Mix(Frames[I%Frames.Num()],Frames[(I+1)%Frames.Num()],F-I);
        }
    };

    struct FLibrary
    {
        FClip Rest,Walk,Run;
        bool Load()
        {
            return Rest.Load(TEXT("MM_Idle"),0,0,0)
                && Walk.Load(TEXT("Walk/MF_Unarmed_Walk_Fwd"),0,45,2)
                && Run.Load(TEXT("Jog/MF_Unarmed_Jog_Fwd"),1,35.1,2);
        }
    };

    struct FSole
    {
        // The lower hull was measured from the actual shoe vertices. Each
        // pair is (forward offset from ankle, height above the heel plane).
        double H;
        bool bAstra;
        double Ground(double Pitch) const
        {
            static const FVector2D Low[]={{-3.259,.002},{8.241,0.},{10.039,.010},{11.598,.057},
                {13.094,.148},{14.467,.258},{15.515,.392},{16.003,.477}};
            static const FVector2D High[]={{-2.515,.010},{-2.479,.009},{-2.387,.007},{9.642,0.},
                {10.014,.001},{11.296,.039},{13.114,.156},{14.879,.298},{15.074,.343}};
            const TConstArrayView<FVector2D> Hull=bAstra?MakeArrayView(High):MakeArrayView(Low);
            const double C=FMath::Cos(Pitch*Deg),S=FMath::Sin(Pitch*Deg);
            double ZMax=0;
            for(const FVector2D& D:Hull) ZMax=FMath::Max(ZMax,(H-D.Y)*C-D.X*S);
            return ZMax;
        }
        double RollX(double Pitch) const
        {
            // dX/dTheta is minus ankle height during no-slip rolling.
            // Integrate over the real rounded toe profile.
            return -Pitch*Deg/6.*(H+4.*Ground(.5*Pitch)+Ground(Pitch));
        }
    };

    struct FPlant
    {
        double S,Yaw,Out,Forward,Contact,Run,Move,Heel,Toe;
    };
    struct FFoot
    {
        V Target;
        double Heading,Pitch,Clearance;
        int32 Stance; // 0 swing, 1 heel / toe rolling, 2 planted
        int32 Step;
    };
    static FFoot Foot(const FRoute& Path,const FSole& Shoe,double U,int32 I)
    {
        const double Sign=I?1.:-1.;
        int Offset=(I+Path.K)%2;
        const int32 Center=2*FMath::FloorToInt((U-Offset)*.5)+Offset;
        auto Plant=[&](int32 Index)
        {
            FStride Mark=Path.Sample(Index);
            const double Stride=Path.Sample(Index+.5).Arc-Path.Sample(Index-.5).Arc;
            const double Run=Path.Gait(Mark.Speed);
            const double Support=FMath::Min(.548-.219*Run,(32.4-5.4*Run)/FMath::Max(Stride,1.));
            const double Move=Ease(0,97,Mark.Speed);
            const double Width=FMath::Lerp(Path.K?10.8:9.1,5.45-1.25*Run,Move);
            const double Fwd=FMath::Lerp((Path.K?-3.9:-5.8)+Sign*(Path.K?-3.4:3.5),-3.55-.8*Run,Move);
            const double Yaw=Sign*FMath::Lerp(8.,4.-2.4*Run,Move);
            return FPlant{Mark.Arc,Yaw,Sign*Width,Fwd,Support,Run,Move,
                (Path.K?7.5:10.)*(1.-.58*Run)*Move,(-17.5-4.8*Run)*Move};
        };
        FPlant A=Plant(Center),B=Plant(Center+2);
        const double From=U-Center;
        const double D=2.-A.Contact-B.Contact;
        const double Swing=Unit((From-A.Contact)/D);
        const double Blend=Ease(0.,1.,Swing);
        const double Run=FMath::Lerp(A.Run,B.Run,Blend);
        const double Forward=FMath::Lerp(A.Forward,B.Forward,Blend);
        const double AcrossOffset=FMath::Lerp(A.Out,B.Out,Blend);
        const double Activity=Ease(.05,76.,B.S-A.S);
        const bool bGround=Swing<=0. || Swing>=1.;
        const double Along=FMath::Lerp(A.S,B.S,Blend);
        FRoot Base=Path.Point(Along);
        const double Heading=Base.Yaw+FMath::Lerp(A.Yaw,B.Yaw,Blend);
        double Pitch,Roll,Lift=0;
        double Side=0;
        if(bGround)
        {
            // The world-space anchor is constant until toe-off.
            const bool bNext=Swing>=1.;
            Pitch=bNext ? B.Heel*Ease(.42*B.Contact,B.Contact,2.-From)
                        : A.Toe*Ease(.195*A.Contact,A.Contact,From);
            Roll=Shoe.RollX(Pitch);
        }
        else
        {
            // Dorsiflex before the next contact. Let the folded leg trail
            // behind the pelvis in flight, especially during the run.
            const double Curve=FMath::Sin(Pi*Swing);
            const double Crest=Curve*Curve;
            const double Low=-(29.+25*Run)*Activity;
            Pitch=FMath::Lerp(A.Toe,Low,Ease(0,.275,Swing));
            Pitch=FMath::Lerp(Pitch,B.Heel+2*Activity,Ease(.275,.86,Swing));
            Pitch=FMath::Lerp(Pitch,B.Heel,Ease(.86,1.,Swing));
            Roll=FMath::Lerp(Shoe.RollX(A.Toe),Shoe.RollX(B.Heel),Blend)
                -Crest*(2.3+5.4*Run)*Activity;
            // Carry the heel up early in the swing, then unfold the knee
            // without overreaching as the approaching foot decelerates.
            const double Early=FMath::Cos(Pi*Swing);
            Roll+=Activity*Early*Crest*(4.5+6.*Run);
            // Let the heel trail the hip during recovery before the shin
            // unfolds. No lateral or vertical offsets survive to contact.
            const double SpeedWeight=Path.Gait(Path.Sample(U).Speed);
            Roll-=(Path.K?15.6:14.6)*Ease(0.,.213,Swing)*(1.-Ease(.213,.615,Swing))*
                FMath::Pow(SpeedWeight,1.4);
            const double Finish=Ease(.62,.846,Swing)*(1.-Ease(.846,1.,Swing));
            Lift=Activity*Crest*(4.2+8.6*Run)*(1.+(.38+1.21*Run)*Early+.85*Run*Early*Early)
                +Activity*(.83+1.05*Run)*Finish;
            Side=Sign*(1.3+1.9*Run)*Crest*Activity;
        }
        V Ankle=Base.P+Ahead(Base.Yaw)*Forward+Across(Base.Yaw)*(AcrossOffset+Side)+Ahead(Heading)*Roll;
        Ankle.Z+=Shoe.Ground(Pitch)+Lift;
        const int32 State=bGround?(FMath::Abs(Pitch)<1.e-6?2:1):0;
        return {Ankle,Heading,Pitch,Lift,State,Center+(Swing>=1.?2:0)};
    }

    struct FLimb
    {
        int32 Arm,Elbow,Wrist,Hip,Knee,Foot,Ball,Eye;
        int32 Digit[5][3];
    };
    enum class ETrim : uint8 { Hair, Hem, Fin, Ribbon };
    struct FTrim
    {
        ETrim Type;
        int32 Index,Level,Column;
    };

    struct FBinding
    {
        TArray<FTransform> Rest;
        TArray<V> P;
        TArray<int32> Parent;
        TArray<FTrim> Trim;
        FLimb Limb[2];
        int32 Pelvis,Lower,Spine[3],Neck,Head;
        int32 K=0;
        FSole Sole;
        bool Init(UPoseableMeshComponent* Mesh,int32 Who)
        {
            K=Who;
            const auto& Ref=Mesh->GetSkinnedAsset()->GetRefSkeleton();
            Rest=Ref.GetRefBonePose();
            P.SetNum(Rest.Num());
            Parent.SetNum(Rest.Num());
            bool Valid=true;
            auto Id=[&](const FString& Name)
            {
                int32 J=Ref.FindBoneIndex(*Name);
                if(J<0) { UE_LOG(LogTemp,Error,TEXT("DUET missing bone %s"),*Name); Valid=false; }
                return J;
            };
            Pelvis=Id(TEXT("pelvis")); Lower=Id(TEXT("lower"));
            Spine[0]=Id(TEXT("spine_01")); Spine[1]=Id(TEXT("spine_02")); Spine[2]=Id(TEXT("spine_03"));
            Neck=Id(TEXT("neck_01")); Head=Id(TEXT("head"));
            for(int32 I=0;I<2;++I)
            {
                FLimb& L=Limb[I];
                const FString S=I?TEXT("_r"):TEXT("_l");
                L.Arm=Id(TEXT("upperarm")+S); L.Elbow=Id(TEXT("lowerarm")+S); L.Wrist=Id(TEXT("hand")+S);
                L.Hip=Id(TEXT("thigh")+S); L.Knee=Id(TEXT("calf")+S); L.Foot=Id(TEXT("foot")+S);
                L.Ball=Id(TEXT("ball")+S); L.Eye=Id(TEXT("eye")+S);
                int32 D=0;
                for(const TCHAR* Name:{TEXT("thumb"),TEXT("index"),TEXT("middle"),TEXT("ring"),TEXT("pinky")})
                {
                    for(int32 J=0;J<3;++J) L.Digit[D][J]=Id(FString::Printf(TEXT("%s_0%d%s"),Name,J+1,*S));
                    ++D;
                }
            }
            for(int32 I=0;I<Rest.Num();++I)
            {
                const FString Name=Ref.GetBoneName(I).ToString();
                Parent[I]=Ref.GetParentIndex(I);
                P[I]=Rest[I].GetLocation()+(Parent[I]==INDEX_NONE?V::ZeroVector:P[Parent[I]]);
                if(Name.StartsWith(TEXT("hem_")))
                {
                    int32 Row=0,Col=0;
                    FString Left,Right;
                    Name.Mid(4).Split(TEXT("_"),&Left,&Right);
                    Row=FCString::Atoi(*Left); Col=FCString::Atoi(*Right);
                    Trim.Add({ETrim::Hem,I,Row,Col});
                }
                else if(Name.StartsWith(TEXT("tail_")))
                {
                    Trim.Add({ETrim::Fin,I,FCString::Atoi(*Name.Mid(5)),0});
                }
                else if(Name.StartsWith(TEXT("locks_")) || Name.StartsWith(TEXT("cloth_")))
                {
                    const bool bHair=Name.StartsWith(TEXT("locks_"));
                    int32 Depth=0,J=Parent[I];
                    while(J>=0 && Ref.GetBoneName(J).ToString().StartsWith(bHair?TEXT("locks_"):TEXT("cloth_")))
                    { ++Depth; J=Parent[J]; }
                    Trim.Add({bHair?ETrim::Hair:ETrim::Ribbon,I,Depth,0});
                }
            }
            if(!Valid) return false;
            const double H=P[Limb[0].Foot].Z;
            Sole=FSole{H,K!=0};
            UE_LOG(LogTemp,Display,TEXT("DUET_BIND %s bones=%d secondary=%d heel=%.3f cm"),*Mesh->GetName(),Rest.Num(),Trim.Num(),H);
            return true;
        }
    };

    struct FMeasures
    {
        FStride Phase;
        FFoot Shoe[2];
        V Base,Pelvis,Skull,Knee[2],Sole[2],Wrist[2];
        double Yaw=0,Walk=0,Run=0,Blink=0;
    };
    static Q Align(const V& Source,const V& To,double Heading)
    {
        const Q A=YawQ(Heading);
        return Q::FindBetweenNormals(A.RotateVector(Source.GetSafeNormal()),To.GetSafeNormal())*A;
    }
    static double SmoothMinimum(double A,double B,double Width)
    {
        const double Gap=FMath::Max(Width-FMath::Abs(A-B),0.);
        return FMath::Min(A,B)-Gap*Gap/(4.*Width);
    }
    static double BlinkAt(double T,int K)
    {
        const double Clock=Wrap(T+(K?2.39:0.),11.28);
        double Blink=0;
        for(double Event:{.52,3.75,7.89,8.22,10.86})
        {
            double U=Clock-Event;
            Blink+=Ease(-.064,.0,U)*(1.-Ease(.014,.111,U));
        }
        return Unit(Blink);
    }

    // The base motion is captured on a tall mannequin. Scale the shoulder
    // arc in the runner's sagittal plane, preserve the phase of the elbow
    // and fit the forearm around the actual width of each outfit. Both links
    // are unit directions: the local bind offsets still supply both lengths.
    static void RelaxArms(int32 K, double Side, const V& Shoulder, double Upper, double Lower,
                          const V& BaseArm, const V& BaseFore, double Activity, double Run,
                          Q& ArmRotation, Q& ForeRotation)
    {
        const double Back=FMath::Atan2(-BaseArm.X,-BaseArm.Z)/Deg;
        const double Incline=FMath::Atan2(BaseFore.Z,BaseFore.X)/Deg;
        const double Sweep=FMath::Lerp(.93*Back+3.6+2.9*(1.-Activity),.627*Back+1.14,Run);
        const double Loose=Incline+(3.+6.*Ease(64.,114.,-Incline))*(1.-Run);
        const double Curl=FMath::Lerp(Loose,5.2-1.12*Sweep,.72*Run)+5.*Run;
        const double Socket=Side*Shoulder.Y;
        const double ElbowOut=(K?18.5:19.5)+.32*(Socket-10.)
            +.19*(Socket+Side*Upper*BaseArm.Y-21.)+Run*(.91-2.*Ease(-20.,19.,-Sweep));
        const double DY=FMath::Clamp((ElbowOut-Socket)/Upper,-.97,.97);
        const double Span=FMath::Sqrt(1.-DY*DY);
        const V Direction(-Span*FMath::Sin(Sweep*Deg),Side*DY,-Span*FMath::Cos(Sweep*Deg));

        // Blend the clearance over 30 cm of forward travel. Pull the hands
        // closer to the centre as they rise, without a snap at the waistband.
        const double Projected=Shoulder.X+Direction.X*Upper+.95*Lower*FMath::Cos(Curl*Deg);
        const double Forward=Ease(.5,31.,Projected);
        const double LooseWidth=(K?29.:32.)-5.9*Forward-(K?3.7:1.5)*Ease(11.,29.,-Projected);
        const double HandOut=FMath::Lerp(LooseWidth,27.6-14.*Forward,Run)
            +FMath::Square(FMath::Sin(Pi*Run))*(1.-Forward);
        const double FY=FMath::Clamp((HandOut-ElbowOut)/Lower,-.97,.97);
        const double Reach=FMath::Sqrt(1.-FY*FY);
        const V Forearm(Reach*FMath::Cos(Curl*Deg),Side*FY,Reach*FMath::Sin(Curl*Deg));
        ArmRotation=Q::FindBetweenNormals(BaseArm,Direction)*ArmRotation;
        ForeRotation=Q::FindBetweenNormals(BaseFore,Forearm)*ForeRotation;
    }

    struct FPerformer
    {
        FBinding B;
        FRoute Path;
        FMeasures Last;
        double KneeBend[2]={0.,0.};

        void Apply(const FLibrary& Library,UPoseableMeshComponent* Mesh,double Time,bool bAudit=false)
        {
            const int K=B.K;
            const double Sign=K?1.:-1.;
            const FStride Phase=Path.At(Time);
            const FRoot Root=Path.Point(Phase.Arc);
            const Q ToWorld=YawQ(Root.Yaw);
            Mesh->SetWorldLocationAndRotation(Root.P,ToWorld);
            TArray<FTransform>& Local=Mesh->BoneSpaceTransforms;
            Local=B.Rest;
            const TArray<V>& P=B.P;
            const double U=Phase.U;
            const double Swing=(U+K)*Pi;
            const double Cadence=FMath::Cos(2.*Swing);
            const double Pulse=FMath::Sin(Swing);
            const double Transfer=FMath::Cos(Swing);
            const double Activity=Ease(4,105,Phase.Speed);
            const double Run=Path.Gait(Phase.Speed);
            const double Effort=FMath::Lerp(.72,1.,Run);
            const double T=Time+(K?1.57:0.);
            const double Breath=FMath::Sin(T*(K?1.84:2.11));
            const double Slow=FMath::Sin(T*1.54+.9);
            const double Wind=FMath::Sin(T*3.33+1.7);
            const double After=Diff(Path.Point(Path.At(Time+.31).Arc).Yaw,Root.Yaw);
            const double AheadAngle=Diff(Path.Point(Path.At(Time+.6).Arc).Yaw,Root.Yaw);
            const double Before=Diff(Root.Yaw,Path.Point(Path.At(Time-.25).Arc).Yaw);
            const double Bending=FMath::Clamp((After+Before)/56.,-1.,1.);
            const double Bank=Bending*FMath::Clamp(Phase.Speed*.049,0.,8.);
            const double Drive=FMath::Clamp((Path.At(Time+.23).Speed-Path.At(Time-.23).Speed)/160.,-1.,1.);

            const FUpper Idle=Library.Rest.At(T/Library.Rest.Duration);
            const double Clock=(U+K)*.5+(K?.009:-.006);
            const FUpper Motion=FUpper::Mix(Library.Walk.At(Clock),Library.Run.At(Clock),Run);
            const double Twist=FMath::Lerp(Sign*(Idle.Pelvis*.2+.9*Slow),Motion.Pelvis*(.49+.05*Run),Activity)+After*.085;
            const double Tilt=FMath::Lerp(Sign*(1.1+Slow*.68),Motion.PelvisRoll*.39,Activity)+Bank*.49;
            const Q HipQ=Rot(-1.15-Run*2.6,Twist,Tilt);
            V H(0,0,P[B.Pelvis].Z);
            H.X=-.66*(1.-Activity)+.73*Activity*Pulse*Transfer+.4*Drive;
            H.Y=FMath::Lerp(Sign*(1.68+.88*Slow),(-2.85+1.56*Run)*Transfer,Activity)+Bank*.30;
            const double WalkH=3.93-1.57*Cadence;
            const double JogH=7.85+2.06*FMath::Cos(2.*Swing-.28);
            H.Z-=FMath::Lerp(1.37+.17*Breath,FMath::Lerp(WalkH,JogH,Run),Activity);

            // Each leg has its own true segment lengths. Lower the pelvis
            // before solving the knee so neither plant is displaced to make
            // the chain reach. A smooth minimum keeps the pole stable near
            // extension and avoids a locked-knee pop on heel strike.
            V Ankle[2],Upper[2];
            for(int I=0;I<2;++I)
            {
                FFoot& Shoe=Last.Shoe[I];
                Shoe=Foot(Path,B.Sole,U,I);
                const FLimb& L=B.Limb[I];
                Ankle[I]=ToWorld.UnrotateVector(Shoe.Target-Root.P);
                Upper[I]=HipQ.RotateVector(P[L.Hip]-P[B.Pelvis]);
                const double Max=V::Distance(P[L.Knee],P[L.Hip])+V::Distance(P[L.Knee],P[L.Foot])-.47;
                const double Planar=(Ankle[I]-H-Upper[I]).SizeSquared2D();
                const double Cap=Ankle[I].Z-Upper[I].Z+FMath::Sqrt(FMath::Max(Max*Max-Planar,1.));
                H.Z=SmoothMinimum(H.Z,Cap,2.65);
            }
            Local[B.Pelvis].SetTranslation(H);
            Local[B.Pelvis].SetRotation(HipQ);
            Last.Base=Root.P;
            Last.Pelvis=H;
            Last.Phase=Phase;
            Last.Yaw=Root.Yaw;
            Last.Walk=Activity; Last.Run=Run;
            for(int I=0;I<2;++I)
            {
                const FLimb& L=B.Limb[I];
                const FFoot& Shoe=Last.Shoe[I];
                const double Side=I?1.:-1.;
                const double ToeYaw=Diff(Shoe.Heading,Root.Yaw);
                const V Hip=H+Upper[I];
                const V Span=Ankle[I]-Hip;
                const double D=Span.Size();
                const double Thigh=V::Distance(P[L.Knee],P[L.Hip]);
                const double Shin=V::Distance(P[L.Foot],P[L.Knee]);
                const double Along=(Thigh*Thigh-Shin*Shin+D*D)/(2*D);
                const double Bend=FMath::Sqrt(FMath::Max(Thigh*Thigh-Along*Along,0.));
                const V Axis=Span/D;
                const V Pole=Ahead(.45*ToeYaw+Side*(3.5-Run*2.4));
                const V AcrossKnee=(Pole-Axis*(Pole|Axis)).GetSafeNormal();
                const V Knee=Hip+Axis*Along+AcrossKnee*Bend;
                const Q ThighQ=Align(P[L.Knee]-P[L.Hip],Knee-Hip,.33*ToeYaw);
                const Q CalfQ=Align(P[L.Foot]-P[L.Knee],Ankle[I]-Knee,.56*ToeYaw);
                Local[L.Hip].SetRotation(HipQ.Inverse()*ThighQ);
                Local[L.Knee].SetRotation(ThighQ.Inverse()*CalfQ);
                Local[L.Foot].SetRotation(CalfQ.Inverse()*Rot(Shoe.Pitch,ToeYaw));
                KneeBend[I]=FMath::Atan2(Knee.X-Hip.X,Hip.Z-Knee.Z)/Deg;
            }


            // Pelvis, rib cage and head do not face into the turn at once.
            // Lead with the gaze, counter-rotate the shoulders, then bank.
            const double Lift=FMath::Lerp(3.1+Breath*.66,8.6+.60*(Motion.Neck-8.),Activity)+Drive*3.2;
            const double TwistChest=FMath::Lerp(-Sign*(Idle.Shoulder*.10+.5*Slow),
                Motion.Shoulder*.50+Pulse*(3.2-Run),Activity)+After*.225;
            const double Rock=FMath::Lerp(Slow*.65,Motion.ShoulderRoll*.58,Activity)+Bank;
            const Q Torso=Rot(-Lift,TwistChest,Rock);
            const Q A=Q::Slerp(HipQ,Torso,.38),C=Q::Slerp(HipQ,Torso,.77);
            Local[B.Spine[0]].SetRotation(HipQ.Inverse()*A);
            Local[B.Spine[1]].SetRotation(A.Inverse()*C);
            Local[B.Spine[2]].SetRotation(C.Inverse()*Torso);
            const double Glance=(1.-Activity)*(K?14.:-17.)*(.86+.14*Slow);
            const double YawHead=Glance+TwistChest*.16+AheadAngle*.34+Slow*1.04;
            const double Nod=(K?.6:-1.75)+Breath*.85+Activity*(.66*FMath::Sin(2.*Swing-.7)-1.7*Run);
            const Q Head=Rot(Nod,YawHead,.29*Rock+.52*Wind+Sign*.8);
            const Q Neck=Q::Slerp(Torso,Head,.59);
            Local[B.Neck].SetRotation(Torso.Inverse()*Neck);
            Local[B.Head].SetRotation(Neck.Inverse()*Head);

            for(int I=0;I<2;++I)
            {
                const auto& L=B.Limb[I];
                const double Side=I?1.:-1.;
                const double Tone=K?.945:1.00;
                // Compress the large source shoulder and elbow sweeps to
                // match the two short, narrow, A-pose rigs and their sleeves.
                V Down=Idle.Arm[I];
                Down.X=Down.X*.26-.079+Slow*.038*Side;
                Down.Y=Side*(K?.296:.372);
                Down.Z=-.945;
                V RestFore=Idle.Forearm[I];
                RestFore.X=RestFore.X*.34+.112+Wind*.023;
                RestFore.Y=Side*(K?.142:.217);
                RestFore.Z=-.96;
                V Up=Motion.Arm[I];
                Up.X=Up.X*Tone*(.73+.10*Run)+.065*Run;
                Up.Y=Side*((K?.20:.243)+FMath::Abs(Up.Y)*.46-.053*Run);
                Up.Z=Up.Z*(.91-.035*Run)-.11;
                V Fore=Motion.Forearm[I];
                Fore.X=Fore.X*(.715+.235*Run)-.052+.103*Run;
                Fore.Y=FMath::Clamp(Fore.Y*Side*.48,-.30,.22)*Side+(.21-.30*Run)*Side;
                Fore.Z=Fore.Z*(.79+.1*Run)-.195+.195*Run;
                const Q Shift=Rot(-Drive*2.,After*.16,Bank*.65);
                const V UArm=Shift.RotateVector(FMath::Lerp(Down,Up,Activity).GetSafeNormal());
                const V FArm=Shift.RotateVector(FMath::Lerp(RestFore,Fore,Activity).GetSafeNormal());
                const Q ArmQ=Align(P[L.Elbow]-P[L.Arm],UArm,TwistChest*.48);
                const V ElbowAxis=ArmQ.RotateVector((P[L.Wrist]-P[L.Elbow]).GetSafeNormal());
                const Q ForeQ=Q::FindBetweenNormals(ElbowAxis,FArm)*ArmQ;
                const Q WristQ=Q(FArm,Side*Deg*(6.+Run*11.+Pulse*3.))*ForeQ*
                    Q(X,Side*Deg*(6.-9.*Run+2.*Slow));
                // Keep the relaxed wrist below the elbow in back swing.
                // The painted cuffs and the width of each garment require
                // clearance at the sides. Blend it away as the hand reaches
                // forward. Rotate the full chain from its shoulder socket.
                V Raised=FArm;
                Raised.X+=(.19+.18*(1.-FArm.X))*Run;
                Raised.Y+=(.066*Side-.32*FArm.Y)*Run;
                Raised.Z+=(.066+.36*FMath::Max(0.,-FArm.Z))*Run;
                Raised.Normalize();
                const V Shoulder=HipQ.RotateVector(P[B.Spine[0]]-P[B.Pelvis])+
                    A.RotateVector(P[B.Spine[1]]-P[B.Spine[0]])+
                    C.RotateVector(P[B.Spine[2]]-P[B.Spine[1]])+
                    Torso.RotateVector(P[L.Arm]-P[B.Spine[2]]);
                const V End=Shoulder+UArm*V::Distance(P[L.Arm],P[L.Elbow])+
                    Raised*V::Distance(P[L.Elbow],P[L.Wrist]);
                const double Reach=Ease(14.,34.,End.X);
                const double Middle=FMath::Square(FMath::Sin(Run*Pi));
                const double RestSpace=(K?10.3:10.5)-4.9*Ease(8.,27.,FMath::Abs(End.X));
                const double Widen=FMath::Lerp(RestSpace,11.8-12.8*Reach,Run)+4.66*Middle*(1.-Reach);
                const Q Space=Q(X,Side*Widen*Deg);
                const Q Raise=Q::FindBetweenNormals(FArm,Raised);
                Q UpperWorld=Space*ArmQ;
                Q LowerWorld=Space*Raise*ForeQ;
                RelaxArms(K,Side,Shoulder,V::Distance(P[L.Arm],P[L.Elbow]),V::Distance(P[L.Elbow],P[L.Wrist]),
                    Space.RotateVector(UArm),Space.RotateVector(Raised),Activity,Run,UpperWorld,LowerWorld);
                Local[L.Arm].SetRotation(Torso.Inverse()*UpperWorld);
                Local[L.Elbow].SetRotation(UpperWorld.Inverse()*LowerWorld);
                Local[L.Wrist].SetRotation(ForeQ.Inverse()*WristQ);
                for(int D=0;D<5;++D)
                {
                    const double Fold=Deg*(9.+1.5*D+Activity*6.+Run*15.+Slow*1.8);
                    if(!D)
                    {
                        Local[L.Digit[0][0]].SetRotation(Q(Y,-.48*Fold));
                        Local[L.Digit[0][1]].SetRotation(Q(X,-Side*.61*Fold));
                        continue;
                    }
                    Local[L.Digit[D][0]].SetRotation(Q(X,-Side*Fold));
                    Local[L.Digit[D][1]].SetRotation(Q(X,-Side*Fold*1.38));
                    Local[L.Digit[D][2]].SetRotation(Q(X,-Side*Fold*.75));
                }
                Local[L.Eye].SetRotation(Rot(-.28*Breath,.27*Glance+After*.086+Slow*.83));
            }
            // Bind chains remain attached to their animated parents. A short
            // travelling wave follows the support exchange. Phase is sampled,
            // not integrated per rendered frame, so scrub and replay agree.
            Q HemParents[16];
            for(const FTrim& Item:B.Trim)
            {
                const int32 J=Item.Index;
                const double Depth=Item.Level;
                const double Flutter=FMath::Sin(Swing*2.-Depth*.45-.3);
                Q R=Q::Identity;
                if(Item.Type==ETrim::Hem)
                {
                    const double Angle=Item.Column*(Tau/16.);
                    const double Front=FMath::Cos(Angle);
                    const double Left=.5+.5*FMath::Sin(Angle);
                    const double Peak=FMath::Max(KneeBend[0],KneeBend[1]);
                    const double Back=FMath::Min(KneeBend[0],KneeBend[1]);
                    const double Thigh=FMath::Lerp(KneeBend[1],KneeBend[0],Left);
                    const double Follow=Front>0 ?
                        FMath::Max(0.,FMath::Lerp(Thigh,Peak,.71)-4.) :
                        FMath::Min(0.,FMath::Lerp(Thigh,Back,.45)+3.);
                    const double Weight=Depth<2.5?0.:Depth<3.5?.79:Depth<4.5?.206:.008;
                    const double Bias=Activity*(Run*2.1+1.3)+.2*Slow;
                    const double Fan=Front*(Bias+.81*Activity*Flutter);
                    const double Flare=FMath::SmoothStep(.04,.70,FMath::Abs(Front));
                    const double TiltHem=Weight*(Flare*Follow*(Front>0?(K?1.08:.95):.74)+Fan-Bias*.28);
                    R=Rot(TiltHem,Weight*(.92*Wind+2.4*Activity*Pulse-Bending*3.),
                        Weight*(2.1*FMath::Sin(Angle)*Effort*Activity-Bank*.51));
                    // Preserve room for the forward thigh. Volume is measured
                    // on the two different outfits, then distributed over the
                    // chain, rather than accumulating at every child joint.
                    const double Side=-FMath::Sin(Angle);
                    const double Load=Ease(10.,43.,Thigh*.86+Peak*.14);
                    const double Delta=Ease(0.,3.4,Depth)-Ease(0.,3.4,Depth-1.);
                    V Displace=V((K?4.65:2.30)*Ease(-.06,.68,Front),
                        (K?3.:1.8)*Side*Ease(-.54,.65,Front),
                        (K?1.23:.88)*Ease(-.1,.73,Front))*(Load*Delta);
                    if(K)
                    {
                        // The front pearl trim spans both thighs on the high
                        // heel rig. Support only its lower three panels.
                        const double Edge=Ease(.60,.94,Front)*Ease(17.,42.,Thigh*.38+Peak*.62);
                        const double Fade=Ease(2.,4.6,Depth)-Ease(2.,4.6,Depth-1.);
                        Displace+=V(2.06,0,.88)*(Edge*Fade);
                    }
                    Q& Orientation=HemParents[Item.Column];
                    if(Item.Level==0) Orientation=HipQ;
                    Local[J].AddToTranslation(Orientation.UnrotateVector(Displace));
                    Orientation=Orientation*R;
                }
                else if(Item.Type==ETrim::Fin)
                {
                    const double Wave=FMath::Sin(T*2.53-Depth*.25);
                    const double Sweep=FMath::Sin(Swing-.39*Depth);
                    const double Sway=.86*Wave+1.5*Sweep*Activity-1.13*Bending;
                    const double Lag=Depth==1?-Twist*.59:0.;
                    R=Rot(.77*FMath::Cos(T*2.13-.34*Depth)-.41*Run+.76*Flutter*Activity,
                          Sway+Lag,.53*Wave);
                }
                else
                {
                    const double Chain=1./(1.+Depth*.65);
                    const double Aft=Activity*(.64+Run*.62);
                    const double SideWave=FMath::Sin(T*3.82-P[J].Y*.057-Depth*.55);
                    const bool bHair=Item.Type==ETrim::Hair;
                    double Drag=bHair?3.3:1.8;
                    if(bHair && P[J].X>-2.) Drag=.62;
                    R=Rot(Chain*(-Drag*Aft+Breath*.25+.87*Flutter*Activity),
                          Chain*(SideWave*.65+Pulse*Activity*.73-Bending*1.3),
                          Chain*(Wind*.53+Activity*SideWave*1.0-Bank*.37));
                }
                Local[J].SetRotation(R.GetNormalized());
            }
            Mesh->MarkRefreshTransformDirty();
            Mesh->RefreshBoneTransforms();
            const Q Look=ToWorld*Head;
            const double Blink=BlinkAt(Time,K);
            Last.Blink=Blink;
            if(!bAudit)
            {
                if(auto* Face=Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0)))
                {
                    Face->SetScalarParameterValue(TEXT("Blink"),float(Blink));
                    Face->SetScalarParameterValue(TEXT("Breath"),float(.36+.12*Breath+Run*(.38+.066*Wind)));
                    Face->SetVectorParameterValue(TEXT("HeadX"),FLinearColor(Look.GetAxisX()));
                    Face->SetVectorParameterValue(TEXT("HeadY"),FLinearColor(Look.GetAxisY()));
                    Face->SetVectorParameterValue(TEXT("HeadZ"),FLinearColor(Look.GetAxisZ()));
                }
            }
            else
            {
                auto World=[&](int32 J){return Mesh->GetBoneTransform(J).GetLocation();};
                Last.Skull=World(B.Head); Last.Pelvis=World(B.Pelvis);
                for(int I=0;I<2;++I)
                {
                    Last.Knee[I]=World(B.Limb[I].Knee);
                    Last.Sole[I]=World(B.Limb[I].Foot);
                    Last.Wrist[I]=World(B.Limb[I].Wrist);
                }
            }
        }
    };


    class FDirector final : public FDuetMotion
    {
    public:
        FLibrary Library;
        FPerformer Dancers[2];

        virtual void Reset(int32 Mode,int32 Test) override
        {
            for(int32 I=0;I<2;++I) Dancers[I].Path.Set(Mode,Test,I);
            UE_LOG(LogTemp,Display,TEXT("DUET_ROUTE mode=%d steps=%d lap=%.3f distance=%.2f"),
                Mode,Dancers[0].Path.Steps,Duration(),Dancers[0].Path.Distance);
        }
        virtual void Pose(UPoseableMeshComponent* Mesh,int32 K,double T) override
        {
            Dancers[K].Apply(Library,Mesh,T);
        }
        virtual V Position(int32 I,double Time) const override
        {
            const auto& Path=Dancers[I].Path;
            return Path.Point(Path.At(Time).Arc).P;
        }
        virtual double Heading(int32 I,double Time) const override
        {
            const auto& Path=Dancers[I].Path;
            return Path.Point(Path.At(Time).Arc).Yaw;
        }
        virtual double Speed(int32 I,double Time) const override
        {
            return Dancers[I].Path.At(Time).Speed;
        }
        virtual double Duration() const override { return Dancers[0].Path.Lap; }

        virtual bool Audit(const FString& Folder,UPoseableMeshComponent* First,UPoseableMeshComponent* Second,int32 Frequency) override
        {
            const int32 Rate=FMath::Clamp(Frequency,15,240);
            const int32 Samples=FMath::CeilToInt(Duration()*Rate)+Rate;
            const bool Dump=FParse::Param(FCommandLine::Get(),TEXT("DuetBones"));
            FString CSV=TEXT("frame,t,role,x,y,yaw,v,u,walk,jog,blink,hip_x,hip_y,hip_z,head_x,head_y,head_z");
            for(const TCHAR* S:{TEXT("l"),TEXT("r")})
            {
                for(const TCHAR* Key:{TEXT("foot_x"),TEXT("foot_y"),TEXT("foot_z"),TEXT("pitch"),TEXT("yaw"),TEXT("gap"),TEXT("contact"),TEXT("step"),TEXT("err"),TEXT("knee_x"),TEXT("knee_y"),TEXT("knee_z"),TEXT("hand_x"),TEXT("hand_y"),TEXT("hand_z")})
                    CSV.Appendf(TEXT(",%s_%s"),Key,S);
            }
            CSV+=TEXT("\n");
            IFileManager::Get().MakeDirectory(*Folder,true);
            TUniquePtr<FArchive> Data(Dump? IFileManager::Get().CreateFileWriter(*(Folder/TEXT("DuetBones.bin"))):nullptr);
            if(Dump && !Data) return false;
            double MaxError=0;
            for(int J=0;J<Samples;++J)
            for(int K=0;K<2;++K)
            {
                const double Time=double(J)/Rate;
                auto* Mesh=K?Second:First;
                auto& D=Dancers[K];
                D.Apply(Library,Mesh,Time,true);
                auto& A=D.Last;
                CSV.Appendf(TEXT("%d,%.8f,%d,%.5f,%.5f,%.5f,%.5f,%.6f,%.5f,%.5f,%.4f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f"),
                    J,Time,K,A.Base.X,A.Base.Y,A.Yaw,A.Phase.Speed,A.Phase.U,A.Walk,A.Run,A.Blink,
                    A.Pelvis.X,A.Pelvis.Y,A.Pelvis.Z,A.Skull.X,A.Skull.Y,A.Skull.Z);
                for(int I=0;I<2;++I)
                {
                    const auto& S=A.Shoe[I];
                    const V& F=A.Sole[I];
                    const double Error=V::Distance(F,S.Target);
                    MaxError=FMath::Max(Error,MaxError);
                    if(F.ContainsNaN() || A.Skull.ContainsNaN() || A.Wrist[I].ContainsNaN()) return false;
                    CSV.Appendf(TEXT(",%.6f,%.6f,%.6f,%.5f,%.5f,%.5f,%d,%d,%.8f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f"),
                        F.X,F.Y,F.Z,S.Pitch,S.Heading,S.Clearance,S.Stance,S.Step,Error,
                        A.Knee[I].X,A.Knee[I].Y,A.Knee[I].Z,A.Wrist[I].X,A.Wrist[I].Y,A.Wrist[I].Z);
                }
                CSV+=TEXT("\n");
                if(Data)
                {
                    for(const FTransform& M:Mesh->GetComponentSpaceTransforms())
                    {
                        const V Pos=M.GetLocation();
                        const Q R=M.GetRotation();
                        float Values[]={float(Pos.X),float(Pos.Y),float(Pos.Z),float(R.X),float(R.Y),float(R.Z),float(R.W)};
                        Data->Serialize(Values,sizeof(Values));
                    }
                }
            }
            UE_LOG(LogTemp,Display,TEXT("DUET_AUDIT %d Hz samples=%d max ankle error=%.7f cm"),Rate,Samples,MaxError);
            return FFileHelper::SaveStringToFile(CSV,*(Folder/TEXT("Duet.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && MaxError<.05;
        }
    };
}

TSharedPtr<FDuetMotion> FDuetMotion::Create(UPoseableMeshComponent* A,UPoseableMeshComponent* B)
{
    TSharedPtr<Duet::FDirector> Director=MakeShared<Duet::FDirector>();
    if(!Director->Library.Load() || !Director->Dancers[0].B.Init(A,0) || !Director->Dancers[1].B.Init(B,1)) return nullptr;
    return Director;
}
