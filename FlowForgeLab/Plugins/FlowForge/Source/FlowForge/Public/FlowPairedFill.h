#pragma once
#include "CoreMinimal.h"

class ADirectionalLight;

// Optional optimization for a known opaque, unoccluded two-fill rig.
// The application owns the native fixtures and their fallback path.
// Release the handle before restoring their visibility. One handle per world.
class FLOWFORGE_API IFlowPairedFill
{
public:
    virtual ~IFlowPairedFill()=default;
    static TSharedPtr<IFlowPairedFill> TryCreate(UWorld* World,
        const ADirectionalLight* First,const ADirectionalLight* Second,bool bProfile);
    virtual uint32 Microseconds() const=0;
    virtual void SetProfile(bool Enable)=0;
    virtual void SetGain(float Scale)=0;
};
