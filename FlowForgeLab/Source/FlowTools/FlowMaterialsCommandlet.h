#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "FlowMaterialsCommandlet.generated.h"

/** Regenerate the sample's editable materials and map from the Art folder. */
UCLASS()
class UFlowMaterialsCommandlet final : public UCommandlet
{
    GENERATED_BODY()

public:
    UFlowMaterialsCommandlet();
    virtual int32 Main(const FString& Params) override;
};
