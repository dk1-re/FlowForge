#pragma once

#include "CoreMinimal.h"

class FTextureRenderTargetResource;

// Game thread and renderer exchange plain, immutable geometry, palettes in
// world space, and counters. Never follow a component pointer from the RT.
namespace Portrait
{
    inline constexpr int32 Capacity=4;
    inline constexpr int32 MaxSolids=6;
    struct FCaster
    {
        TArray<uint32> Points,Indices;
        TArray<FVector3f> Bind;
        TArray<FMatrix44f> InverseRef;
        TArray<FBox3f> Influence;
        bool bRigid=false;
    };
    struct FPose
    {
        TSharedPtr<const FCaster,ESPMode::ThreadSafe> Mesh;
        TArray<FVector4f> Rows;
        FVector4f Origin=FVector4f(0,0,0,0);
        FVector4f EyeId=FVector4f(0,0,0,0);
        FVector4f Line=FVector4f(0,0,0,0);
        FVector4f Params=FVector4f(0,0,0,0); // shadow weight, count, post environment, range in cm
        FVector4f Foot[MaxSolids],Cap[MaxSolids];
        FPose()
        {
            for(int32 K=0;K<MaxSolids;++K) Foot[K]=Cap[K]=FVector4f(0,0,0,0);
        }
        uint32 CandidateMask=0;
        bool bCastSpots=true;
        FVector4f BoundingBall=FVector4f(0,0,0,0);
        float Pad=0.f;
        bool Active() const { return Mesh.IsValid() && !Rows.IsEmpty(); }
    };
    struct FFixedMesh
    {
        TArray<FVector4f> Vertices;
        TArray<uint32> Indices;
    };
    struct FBlock
    {
        TSharedPtr<const FFixedMesh,ESPMode::ThreadSafe> Source;
        FMatrix44f LocalToWorld=FMatrix44f::Identity;
        bool bKey=false,bSpots=false;
    };
    constexpr int32 MaxLamps=16;
    constexpr int32 LampWidth=6;
    struct FLamp
    {
        FVector4f Position,Forward,Right,Up,Flux;
        bool bCasts=true;
        bool Hits(FVector4f Ball) const
        {
            // Intersection with the spherical range and the cone's supporting
            // planes. A rejection is conservative even for a sphere at the apex.
            const FVector3f D=FVector3f(Ball)-FVector3f(Position);
            const float Z=D|FVector3f(Forward);
            if(Z< -Ball.W || D.SizeSquared()>FMath::Square(Position.W+Ball.W)) return false;
            const float R=FMath::Sqrt(FMath::Max(0.f,D.SizeSquared()-Z*Z));
            return Forward.W*(R-Z/Right.W)<=Ball.W;
        }
    };
    struct FLighting
    {
        TArray<FBlock> Geometry;
        FVector3f Center=FVector3f::ZeroVector;
        FVector3f Plate=FVector3f::ZeroVector; // key size, half width in cm, diagnostic
        FTextureRenderTargetResource* Atlas=nullptr; // enqueued before any ReleaseResource
        FTextureRenderTargetResource* Header=nullptr;
        TArray<FLamp> Lamps;
        uint32 EnabledMask=0;
        int32 Tile=0,Columns=0,Lists=0,MaxList=MaxLamps,Medium=0;
        int32 Policy=0,Limit=MaxLamps;
        float Hysteresis=.26f;
        uint32 Serial=0;
        int32 Step=-1;
        FString Audit;
        float Night=0.f;
        bool bOnFog=true,bOnGround=true,bOnPeople=true;
        bool bPrimeFog=false; // Allow a private warm-up dispatch only.
        FString Dump;
        bool Enabled() const { return Atlas!=nullptr; }
    };
    struct FPacket
    {
        FString ProbeFile;
        FLighting Lights;
        FPose Pose[Capacity];
        FVector3f L=FVector3f(1,0,0);
        float Strength=1.f,Softness=1.f,FloorZ=0.f,Weight=.81f;
        int32 Quality=1,Debug=0,Stage=24,Crop=2,Study=0;
        uint32 Revision=0;
        bool bCache=true,bIndexed=true,bProfile=false,bMutual=true,bVariable=true;
        bool IsActive() const
        {
            for(const FPose& P : Pose) if(P.Active()) return true;
            return false;
        }
    };
    struct FGauge
    {
        // Single-writer sequence counter protects a whole timing sample.
        TAtomic<uint32> Sequence{0};
        // One coherent scheduling snapshot, independent of delayed GPU queries.
        TAtomic<uint32> Stamp{0},Active{0},Draw{0},Full{0},Low{0},Reuse{0},ListMode{0};
        TAtomic<uint32> KeyUS{0},ProjectUS{0},ListUS{0},DirectUS{0};
        TAtomic<uint32> Micros[10];
        TAtomic<uint32> Pixels{0},Area{0},Rects{0};
        FGauge() { for(auto& X:Micros) X=0; }
    };
    class ISink
    {
    public:
        virtual ~ISink()=default;
        virtual void Send(FPacket&& Data)=0;
    };
    TSharedPtr<ISink> CreateSink(UWorld* World,TSharedPtr<FGauge,ESPMode::ThreadSafe> Gauge);
}
