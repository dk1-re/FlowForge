#pragma once

#include "CoreMinimal.h"

class UPoseableMeshComponent;

// The host owns the mesh components. The director keeps only animation samples
// and per-character measurements and can seek to any time deterministically.
class FDuetMotion
{
public:
    static TSharedPtr<FDuetMotion> Create(UPoseableMeshComponent* A,UPoseableMeshComponent* B);
    virtual ~FDuetMotion()=default;
    virtual void Reset(int32 Mode,int32 Test)=0;
    virtual void Pose(UPoseableMeshComponent* Mesh,int32 Performer,double Seconds)=0;
    virtual FVector Position(int32 Performer,double Seconds) const=0;
    virtual double Heading(int32 Performer,double Seconds) const=0;
    virtual double Speed(int32 Performer,double Seconds) const=0;
    virtual double Duration() const=0;
    virtual bool Audit(const FString& Folder,UPoseableMeshComponent* A,UPoseableMeshComponent* B,int32 Frequency)=0;
};
