#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "FlowCastCommandlet.generated.h"

/** Prepare the user's local cast. -MeasureGait writes source animation sample coordinates for tuning. */
UCLASS()
class UFlowCastCommandlet final : public UCommandlet
{
    GENERATED_BODY()
public:
    UFlowCastCommandlet();
    virtual int32 Main(const FString& Params) override;
};
