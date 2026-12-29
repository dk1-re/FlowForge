#pragma once

#include "CoreMinimal.h"
#include "Engine/AssetUserData.h"
#include "FlowPortraitCaster.generated.h"

/**
 * Compact bind-pose input for the portrait light pass. Kept on the skeletal
 * mesh so that the cooked game never reads a source file or CPU-skinned LOD.
 * One vertex is two uint4s: position XYZ, bone 01, bone 23, weight 01,
 * weight 23 and a reserved word. Each pair is two unsigned 16-bit values.
 */
UCLASS()
class FLOWFORGE_API UFlowPortraitCaster final : public UAssetUserData
{
    GENERATED_BODY()
public:
    UPROPERTY() TArray<uint32> Vertices;
    UPROPERTY() TArray<uint32> Triangles;
    UPROPERTY() TArray<FVector3f> BindPositions;
};
