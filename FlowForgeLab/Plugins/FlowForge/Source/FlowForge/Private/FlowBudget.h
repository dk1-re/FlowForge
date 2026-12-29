#pragma once
#include "PortraitInternal.h"

class FSceneViewFamily;

namespace Portrait
{
    struct FDecision
    {
        uint32 Active=0;  // casting and powered
        uint32 Draw=0;    // all refreshed tiles including repairs
        uint32 Hero=0;    // full animated projections refreshed now
        uint32 Repair=0;  // environment-only, explicitly invalidated tile
        uint32 Reuse=0;   // shadow is current
        uint32 Low=0;     // approximate environment-only map, smaller viewport
        uint32 Caster=0;  // at least one submitted actor intersects cone
        uint32 Dirty=0;   // changed pose, lamp or geometry
        uint32 Keep=0;    // accurate dynamic result, drawn or reused
        int32 Primary=-1;
    };

    struct FShadowPlanner
    {
        // At most one prior pose palette per subject, not one per light.
        struct FOldPose
        {
            TSharedPtr<const FCaster,ESPMode::ThreadSafe> Mesh;
            TArray<FVector4f> Rows;
        };
        struct FSlot
        {
            FVector4f Position=FVector4f(0,0,0,0),Forward=FVector4f(0,0,0,0),Right=FVector4f(0,0,0,0);
            uint32 Actors=0;
            bool bReady=false,bLow=false;
        };
        FOldPose LastPose[Capacity];
        FSlot History[MaxLamps];
        uint32 Sequence=0,Revision=0,LastSerial=0;
        int32 LastTile=0,LastColumns=0,LastKeySize=0;
        FDecision Last;
        FDecision Choose(const FPacket& Packet,const FSceneViewFamily& Family,bool bInvalidate);
    };
}
