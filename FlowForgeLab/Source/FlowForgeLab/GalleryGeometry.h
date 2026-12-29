#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "FlowForgeComponent.h"

namespace ForgeSet
{
    using V = FVector;
    using C = FColor;
    constexpr double Tau = 6.2831853071795864769;

    inline C Paint(uint32 Hex)
    {
        return C(uint8(Hex >> 16), uint8(Hex >> 8), uint8(Hex), 255);
    }
    inline C Tint(C Ink, double Scale)
    {
        auto Tone = [Scale](uint8 A) { return uint8(FMath::Clamp(int(A * Scale + 0.5),0,255)); };
        return C(Tone(Ink.R),Tone(Ink.G),Tone(Ink.B),255);
    }
    inline C Mix(C A, C B, double P)
    {
        auto Blend = [P](uint8 a, uint8 b) { return uint8(FMath::Lerp(double(a),double(b),FMath::Clamp(P,0.,1.))); };
        return C(Blend(A.R,B.R),Blend(A.G,B.G),Blend(A.B,B.B),255);
    }
    inline V XY(double A)
    {
        return V(FMath::Cos(A),FMath::Sin(A),0);
    }
    inline V Up(double Height)
    {
        return V(0,0,Height);
    }

    // Author faces with an outward normal. Reverse the winding for UE's
    // procedural vertex factory. Every face has a flat normal and a tangent.
    struct FMesh
    {
        TArray<V> Points, Normals;
        TArray<int32> Indices;
        TArray<C> Colors;
        TArray<FProcMeshTangent> Tangents;

        void Reset()
        {
            Points.Reset();
            Normals.Reset();
            Indices.Reset();
            Colors.Reset();
            Tangents.Reset();
        }

        void Tri(V A, V B, V D, C Color)
        {
            const V Edge = B-A;
            const V N = (Edge ^ (D-A)).GetSafeNormal();
            if (N.IsNearlyZero()) return;
            const int32 I = Points.Num();
            const FProcMeshTangent U(Edge.GetSafeNormal(),false);
            Points.Add(A); Points.Add(B); Points.Add(D);
            Indices.Add(I); Indices.Add(I+2); Indices.Add(I+1);
            for (int32 J=0;J<3;J++)
            {
                Normals.Add(N);
                Colors.Add(Color);
                Tangents.Add(U);
            }
        }
        void Quad(V A, V B, V D, V E, C Color)
        {
            const V Edge = B-A;
            const V N = (Edge ^ (D-A)).GetSafeNormal();
            if (N.IsNearlyZero()) { Tri(A,D,E,Color); return; }
            const int32 I = Points.Num();
            const FProcMeshTangent U(Edge.GetSafeNormal(),false);
            Points.Add(A); Points.Add(B); Points.Add(D); Points.Add(E);
            Indices.Add(I); Indices.Add(I+2); Indices.Add(I+1);
            Indices.Add(I); Indices.Add(I+3); Indices.Add(I+2);
            for (int32 J=0;J<4;J++)
            {
                Normals.Add(N);
                Colors.Add(Color);
                Tangents.Add(U);
            }
        }
        void Rect(V O, V U, V W, C Color)
        {
            Quad(O-U-W,O+U-W,O+U+W,O-U+W,Color);
        }
        void Frame(V O, V X, V Y, V Z, C Color)
        {
            Rect(O+X,Y,Z,Color);  Rect(O-X,-Y,Z,Color);
            Rect(O+Y,-X,Z,Color); Rect(O-Y,X,Z,Color);
            Rect(O+Z,X,Y,Color);  Rect(O-Z,-X,Y,Color);
        }
        void Box(V O,V Size,C Color, double Yaw=0)
        {
            const V X=XY(Yaw), Y=V::UpVector ^ X;
            Frame(O,X*(Size.X*0.5),Y*(Size.Y*0.5),Up(Size.Z*0.5),Color);
        }
        void Beam(V A,V B,double Width,double Height,C Color)
        {
            const V X=(B-A).GetSafeNormal();
            const V Y=((FMath::Abs(X.Z)<0.98 ? V::UpVector : V::ForwardVector) ^ X).GetSafeNormal();
            Frame((A+B)*0.5,(B-A)*0.5,Y*(0.5*Width),(X^Y)*(0.5*Height),Color);
        }
        void Tube(V A,V B,double R1,double R2,C Color,int32 Sides=8,bool bCaps=true,double Phase=0)
        {
            const V Axis=(B-A).GetSafeNormal();
            if (Axis.IsNearlyZero()) return;
            V U=FMath::Abs(Axis.Z)>0.98 ? V::ForwardVector : V::UpVector;
            U=(U-Axis*(Axis|U)).GetSafeNormal();
            const V W=Axis^U;
            auto Radial=[&](int32 I)
            {
                const double Angle=Phase + Tau*(I%Sides)/Sides;
                return U*FMath::Cos(Angle)+W*FMath::Sin(Angle);
            };
            for(int32 I=0;I<Sides;I++)
            {
                const V P=Radial(I), Q=Radial(I+1);
                V A0=A+P*R1, A1=A+Q*R1, B0=B+P*R2, B1=B+Q*R2;
                if(R2<=0) Tri(A0,A1,B,Color);
                else if(R1<=0) Tri(A,B1,B0,Color);
                else Quad(A0,A1,B1,B0,Color);
                if(bCaps)
                {
                    if(R1>0) Tri(A,A1,A0,Color);
                    if(R2>0) Tri(B,B0,B1,Color);
                }
            }
        }
        void Pillar(V Base,double Height,double R1,double R2,C Ink,int32 N=12,bool bCaps=true)
        {
            Tube(Base,Base+Up(Height),R1,R2,Ink,N,bCaps);
        }

        // Annular sector in an arbitrary plane. U and W are orthonormal columns.
        void Arc(V O,V U,V W,double R,double D,C Color,int N=72,double Start=0,double Range=Tau)
        {
            for(int I=0; I<N; ++I)
            {
                const double A=Start+Range*I/N, B=Start+Range*(I+1)/N;
                V X=U*FMath::Cos(A)+W*FMath::Sin(A), Y=U*FMath::Cos(B)+W*FMath::Sin(B);
                Quad(O+X*R,O+X*(R+D),O+Y*(R+D),O+Y*R,Color);
            }
        }

        void Upload(UProceduralMeshComponent& Mesh) const
        {
            check(Points.Num()==Normals.Num() && Points.Num()==Colors.Num() && Points.Num()==Tangents.Num());
            const TArray<FVector2D> UV;
            Mesh.CreateMeshSection(0,Points,Indices,Normals,UV,Colors,Tangents,false);
        }
    };

    struct FGallery
    {
        FMesh Stone,Brass,Glow,Sky,Wall,WallTrim,Spots;
        TArray<FFlowForgeObstacle> Blocks;
        FRandomStream RNG{2718};
        FLOWFORGELAB_API void Build();
        static void MakeScreen(FMesh& Rail,FMesh& Panel,int32 Mode);
        void Floor();
        void Colonnade();
        void Capitals(V O);
        void SunDial(V O,double Sign);
        void Outside();
    };
}
