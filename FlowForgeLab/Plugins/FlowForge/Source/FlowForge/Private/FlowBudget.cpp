#include "FlowBudget.h"
#include "SceneView.h"

namespace Portrait
{
    static float Illuminance(const FLamp& Light)
    {
        return (Light.Flux.X*.2126f+Light.Flux.Y*.7152f+Light.Flux.Z*.0722f)*Light.Flux.W;
    }

    static float AtPoint(const FLamp& L,const FVector3f P)
    {
        const FVector3f D=P-FVector3f(L.Position);
        const float InvLength=FMath::InvSqrt(FMath::Max(.0001f,D.SizeSquared()));
        const float F=FMath::Clamp(1.f-D.SizeSquared()/FMath::Square(L.Position.W),0.f,1.f);
        const float K=FMath::Clamp(((D|FVector3f(L.Forward))*InvLength-L.Forward.W)*L.Up.W,0.f,1.f);
        return Illuminance(L)*K*K*(3.f-2.f*K)*F*F*(65636.f/(D.SizeSquared()+3136.f));
    }

    // Approximate the illuminated disk at waist height, clipped to the view.
    // This is a ranking heuristic only. It never prunes a light or a caster.
    static float ScreenScore(const FLamp& L,const FSceneViewFamily& Family)
    {
        const double T=FMath::Clamp((L.Position.Z-70.)/FMath::Max(.2,-double(L.Forward.Z)),20.,double(L.Position.W)*.85);
        const FVector Axis(L.Forward.X,L.Forward.Y,L.Forward.Z);
        const FVector Focus=FVector(L.Position.X,L.Position.Y,L.Position.Z)+Axis*T;
        const double R=T/L.Right.W;
        double MaxArea=0.;
        for(const FSceneView* V:Family.Views)
        {
            const FVector4 H=V->ViewMatrices.GetViewProjectionMatrix().TransformPosition(Focus);
            if(H.W<=-R) continue;
            const FMatrix& M=V->ViewMatrices.GetProjectionMatrix();
            const double Z=FMath::Max(H.W,1.);
            auto Length=[&](double A,double S)
            {
                return FMath::Clamp((A+S)/Z,-1.,1.)-FMath::Clamp((A-S)/Z,-1.,1.);
            };
            const double Area=Length(H.X,R*FMath::Abs(M.M[0][0]))*Length(H.Y,R*FMath::Abs(M.M[1][1]))*.25;
            MaxArea=FMath::Max(MaxArea,Area);
        }
        return float(.025+MaxArea)*AtPoint(L,FVector3f(Focus));
    }

    static float Protection(const FLamp& L,const FPacket& Packet)
    {
        float Priority=0;
        for(int32 I=0;I<Capacity;++I)
        {
            const auto& P=Packet.Pose[I];
            if(!P.Active()) continue;
            const FVector3f O(P.Origin);
            const float Height=1.f/FMath::Max(P.Origin.W,.0001f);
            FVector3f Eye(P.EyeId);
            const FVector3f Top=O+FVector3f(0,0,.58f*Height);
            if((Eye-O).SizeSquared()>FMath::Square(Height)) Eye=Top;
            // Protect both performers even if the projected center is outside
            // the frame. The first subject gets a modest tie-break.
            const float Score=AtPoint(L,Eye)*.59f+AtPoint(L,O)*.31f+
                AtPoint(L,O-FVector3f(0,0,Height*.67f))*.1f;
            Priority+=Score*(I==0?1.18f:1.f);
        }
        return Priority;
    }

    FDecision FShadowPlanner::Choose(const FPacket& Packet,const FSceneViewFamily& Family,bool bInvalidate)
    {
        const auto& Rig=Packet.Lights;
        const int32 N=Rig.Lamps.Num();
        const int32 Policy=Rig.Policy;
        const bool bLayout=LastTile!=Rig.Tile || LastColumns!=Rig.Columns || LastKeySize!=int32(Rig.Plate.X);
        const bool bFlush=bInvalidate || bLayout || Revision!=Packet.Revision || !Packet.bCache;
        if(LastSerial==Rig.Serial && !bFlush) return Last;
        Revision=Packet.Revision;
        LastSerial=Rig.Serial;
        LastTile=Rig.Tile; LastColumns=Rig.Columns; LastKeySize=int32(Rig.Plate.X);
        FDecision Out;
        uint32 Moving=0;
        for(int32 I=0;I<Capacity;++I)
        {
            auto& Prev=LastPose[I];
            const auto& P=Packet.Pose[I];
            if(P.Mesh!=Prev.Mesh || P.Rows.Num()!=Prev.Rows.Num() ||
                (P.Rows.Num()>0 && FMemory::Memcmp(P.Rows.GetData(),Prev.Rows.GetData(),P.Rows.Num()*sizeof(FVector4f))))
            {
                Moving|=1u<<I;
                Prev.Mesh=P.Mesh;
                Prev.Rows=P.Rows;
            }
        }
        float Score[MaxLamps]={};
        uint32 ID[MaxLamps]={};
        float Top=-1.f;
        uint32 NeedsFull=0,MustRepair=0;
        const uint32 Offset=(Sequence++*uint32(Rig.Limit))%uint32(FMath::Max(1,N));
        for(int32 I=0;I<MaxLamps;++I)
        {
            auto& S=History[I];
            const uint32 Bit=1u<<I;
            if(I>=N || !(Rig.EnabledMask&Bit) || !Rig.Lamps[I].bCasts)
            {
                S.bReady=false;
                continue;
            }
            const auto& L=Rig.Lamps[I];
            Out.Active|=Bit;
            for(int32 C=0;C<Capacity;++C)
                if(Packet.Pose[C].Active() && Packet.Pose[C].bCastSpots && (Packet.Pose[C].CandidateMask&Bit)) ID[I]|=1u<<C;
            if(ID[I]) Out.Caster|=Bit;
            const bool bGeom=bFlush || !S.bReady || S.Position!=L.Position || S.Forward!=L.Forward || S.Right!=L.Right;
            const bool bActor=S.Actors!=ID[I] || (Moving&ID[I]);
            if(bGeom || bActor) Out.Dirty|=Bit;
            if(bGeom || !S.bLow) MustRepair|=Bit;
            // A rigid, unobstructed light only needs a refresh when its
            // geometry changes or a character that used to be there leaves.
            if(Policy==0 || !ID[I])
            {
                if(Policy==0 || bGeom || bActor || S.bLow) Out.Draw|=Bit;
                if(ID[I]) Out.Hero|=Bit;
                continue;
            }
            if(!bGeom && !bActor && !S.bLow)
            {
                Out.Keep|=Bit;
                continue;
            }
            NeedsFull|=Bit;
            if(Policy==1) Score[I]=float(N-int32((uint32(I)+uint32(N)-Offset)%uint32(N)));
            else
            {
                Score[I]=ScreenScore(L,Family);
                if(Policy==3) Score[I]=(.1f+Score[I]+3.2f*Protection(L,Packet))*
                    ((Last.Keep&Bit)?1.f+Rig.Hysteresis:1.f);
            }
            if(Score[I]>Top) { Top=Score[I]; Out.Primary=I; }
        }
        for(int32 K=0;K<Rig.Limit && NeedsFull!=0;++K)
        {
            int32 Best=-1;
            for(int32 I=0;I<N;++I)
                if((NeedsFull&(1u<<I)) && (Best<0 || Score[I]>Score[Best])) Best=I;
            if(Best<0) break;
            const uint32 Bit=1u<<Best;
            Out.Hero|=Bit;
            Out.Draw|=Bit;
            NeedsFull&=~Bit;
        }
        Out.Keep|=Out.Hero;
        Out.Low=NeedsFull;
        Out.Repair=MustRepair&Out.Low;
        Out.Draw|=Out.Repair;
        Out.Reuse=Out.Active&~Out.Draw;
        for(int32 I=0;I<N;++I)
        {
            const uint32 Bit=1u<<I;
            if(!(Out.Active&Bit)) continue;
            auto& S=History[I]; const auto& L=Rig.Lamps[I];
            S.Position=L.Position; S.Forward=L.Forward; S.Right=L.Right;
            S.Actors=ID[I]; S.bReady=true; S.bLow=(Out.Low&Bit)!=0;
        }
        Last=Out;
        return Out;
    }
}
