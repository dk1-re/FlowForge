#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "FlowForgeComponent.generated.h"

class FFlowForgeView;
class USkeletalMeshComponent;
class USkinnedMeshComponent;
class ADirectionalLight;

UENUM(BlueprintType)
enum class EFlowForgeQuality : uint8
{
    Economy, Balanced, High, Reference
};

UENUM(BlueprintType)
enum class EFlowForgeDisplay : uint8
{
    Composite, Density, Velocity, Solids, Lighting, Shadow, Transmission, History, Rejection, Occupancy, DyeAtlas, VelocityAtlas, PressureAtlas, ShadowAtlas
};

UENUM(BlueprintType)
enum class EFlowForgeReconstruction : uint8
{
    Spatial, History, Reject, Clamp, Adaptive
};

UENUM(BlueprintType)
enum class EFlowForgeShape : uint8
{
    Box, Cylinder
};

/** Local XY coordinates in cm relative to the region centre. Height is measured from its floor. */
USTRUCT(BlueprintType)
struct FLOWFORGE_API FFlowForgeObstacle
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shape")
    EFlowForgeShape Shape = EFlowForgeShape::Box;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shape")
    FVector2D Center = FVector2D::ZeroVector;

    /** Cylinder radius uses X. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shape")
    FVector2D HalfSize = FVector2D(50,50);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shape", meta=(ClampMin="0"))
    float Height = 450.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shape")
    float Yaw = 0;
};

/** Absolute world coordinates. An impulse is the entire amount. A source supplies an amount per second. */
USTRUCT(BlueprintType)
struct FLOWFORGE_API FFlowForgeSource
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Source")
    FVector Position = FVector::ZeroVector;

    /** XY kick in cm/s, or acceleration for continuous emission. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Source")
    FVector2D Velocity = FVector2D::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Source", meta=(ClampMin="1.0"))
    float Radius = 50;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Source")
    float Spin = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Source")
    float Expansion = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Source")
    float Density = 1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Source")
    FLinearColor Color = FLinearColor(.58f,.83f,1.f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Source")
    int32 Seed = 0;
};

USTRUCT(BlueprintType)
struct FLOWFORGE_API FFlowForgeLook
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transport", meta=(ClampMin="0", ClampMax="5"))
    float InitialMist = .55f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transport")
    FLinearColor MistTint = FLinearColor(.37f,.62f,.89f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transport")
    FVector2D Wind = FVector2D(32,15);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transport", meta=(ClampMin="0", ClampMax="1000"))
    float Turbulence = 67;

    /** Per-second continuous decay rate. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transport", meta=(ClampMin="0"))
    float DensityDecay = .155f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transport", meta=(ClampMin="0"))
    float VelocityDecay = .72f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transport", meta=(ClampMin="0",ClampMax="20"))
    float Recovery = .078f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lighting", meta=(ClampMin="0", ClampMax=".1"))
    float Extinction = .0034f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lighting", meta=(ClampMin=".05", ClampMax="8"))
    float HeightFalloff = 2.90f;

    /** Fraction of sub-cell optical breakup. Independent of the transport state. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lighting", meta=(ClampMin="0",ClampMax="1"))
    float Detail = .78f;

    /** Optional curl confinement for thin wakes. In 1/s. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transport", meta=(ClampMin="0",ClampMax="12"))
    float Vorticity = 2.f;

    /** UE rotator pointing from the fog toward the sun. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lighting")
    FRotator Sun = FRotator(18,-58,0);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lighting")
    FLinearColor Irradiance = FLinearColor(2.6f,1.61f,.83f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lighting")
    FLinearColor Ambient = FLinearColor(.059f,.133f,.238f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lighting", meta=(ClampMin="-.8",ClampMax=".8"))
    float Anisotropy = .14f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lighting")
    bool bLighting = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lighting")
    bool bShadows = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lighting")
    bool bSelfShadow = true;

    /** Scales extinction along the light ray only. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lighting", meta=(ClampMin="0",ClampMax="4"))
    float SelfShadowStrength = .55f;

    /** Optional second medium. Positive dye enters the 3D plume, while
        negative inputs still displace the ambient mist on the MAC grid. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Volumetric wake")
    bool bVolumeWake = false;

    /** Half extents XY, height Z in local centimetres. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Volumetric wake")
    FVector WakeBounds = FVector(1152,456,168);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Volumetric wake", meta=(ClampMin="0",ClampMax="8"))
    float WakeGain = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Volumetric wake", meta=(ClampMin="0",ClampMax="4"))
    float WakeOpacity = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Volumetric wake", meta=(ClampMin=".1",ClampMax="6"))
    float WakeDecay = 1.45f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Volumetric wake", meta=(ClampMin="0",ClampMax="3"))
    float WakeLift = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Volumetric wake", meta=(ClampMin="0",ClampMax="3"))
    float WakeCurl = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Volumetric wake", meta=(ClampMin="0",ClampMax="4"))
    float WakeDetail = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Volumetric wake", meta=(ClampMin="0",ClampMax="8"))
    float ShaftGain = 1.f;

    /** Linear palette at high concentration. The two tracers travel independently. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Volumetric wake")
    FLinearColor ColdWake = FLinearColor(.012f,.74f,1.9f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Volumetric wake")
    FLinearColor WarmWake = FLinearColor(2.f,.109f,.045f);
};

USTRUCT(BlueprintType)
struct FLOWFORGE_API FFlowForgePerformance
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Simulation", meta=(ClampMin="64", ClampMax="1024"))
    int32 Width = 320;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Simulation", meta=(ClampMin="1", ClampMax="64"))
    int32 PressureIterations = 12;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Simulation")
    bool bTiledPressure = true;

    /** Compare 8x8 and 16x16 tiled pressure kernels. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Simulation", meta=(EditCondition="bTiledPressure"))
    bool bWideTile = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Simulation")
    bool bMacCormack = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rendering", meta=(ClampMin="1",ClampMax="4"))
    int32 Downsample = 2;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rendering", meta=(ClampMin="2",ClampMax="96"))
    int32 Samples = 16;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rendering", meta=(ClampMin="4",ClampMax="128"))
    int32 LightSteps = 40;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rendering")
    bool bCacheLighting = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rendering")
    bool bCrop = true;

    /** Spatial scattering schedule. 0 reference, 1 crop, 2 specialized march, 3 empty block mask,
     *  4 fixed 16, 5 fast march + fast resolve, 6 resolve alone, 7 fixed march alone,
     *  8 uniform march, 9 automatic. Incompatible views revert to the general kernel. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rendering", meta=(ClampMin="0",ClampMax="9"))
    int32 ScatterMode = 9;
    /** Diagnostic only. On a spatial readback replaces depth-guide YZW with sample statistics. */
    bool bMeasureSpatial = false;


    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Reconstruction")
    EFlowForgeReconstruction Reconstruction = EFlowForgeReconstruction::Spatial;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Reconstruction", meta=(ClampMin="0", ClampMax=".98"))
    float HistoryWeight = .86f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Reconstruction")
    bool bBlueNoise = true;
};

/**
 * A horizontal 2.5D volume. Set its box dimensions in cm. Yaw is supported, pitch and roll are ignored.
 * The solver and time accumulator belong to this component. Each view owns independent reconstruction history.
 */
UCLASS(ClassGroup=Rendering, BlueprintType, meta=(BlueprintSpawnableComponent), HideCategories=(Collision,Physics,Navigation,ComponentTick))
class FLOWFORGE_API UFlowForgeComponent : public UBoxComponent
{
    GENERATED_BODY()

public:
    UFlowForgeComponent();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    bool bEnabled = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    bool bAutomaticStep = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    bool bPaused = false;

    /** Optional directional light. Its direction, colour and intensity modulate Look.Irradiance. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    TObjectPtr<ADirectionalLight> KeyLight;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge", meta=(ClampMin=".001"))
    float KeyLightReferenceLux = 5.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    FFlowForgeLook Look;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    FFlowForgePerformance Performance;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    EFlowForgeDisplay Display = EFlowForgeDisplay::Composite;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    TArray<FFlowForgeObstacle> Obstacles;

    /** Optional continuous emitters in world space. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    TArray<FFlowForgeSource> Emitters;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge|Diagnostics")
    bool bProfile = false;

    /** When positive, switch the lighting resolution with a filtered GPU cost and hysteresis. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge|Budget", meta=(ClampMin="0",ClampMax="100"))
    float AdaptiveBudgetMs = 0.f;

    UPROPERTY(BlueprintReadOnly, Category="FlowForge|Diagnostics")
    int32 SimulationStep = 0;

    UPROPERTY(BlueprintReadOnly, Category="FlowForge|Diagnostics")
    float DroppedSeconds = 0.f;

    UPROPERTY(BlueprintReadOnly, Category="FlowForge|Diagnostics")
    int32 DroppedSources = 0;

    UPROPERTY(BlueprintReadOnly, Category="FlowForge|Diagnostics")
    int32 ActiveDownsample = 2;

    UPROPERTY(BlueprintReadOnly, Category="FlowForge|Diagnostics")
    float LastGpuMs = 0.f;

    UPROPERTY(BlueprintReadOnly, Category="FlowForge|Diagnostics")
    TArray<float> PassGpuMs;

    UFUNCTION(BlueprintCallable, Category="FlowForge")
    void ApplyQuality(EFlowForgeQuality Quality);

    /** Consume exactly once on the next simulation tick, even if a render frame has zero or multiple ticks. */
    UFUNCTION(BlueprintCallable, Category="FlowForge")
    void Burst(const FFlowForgeSource& Source);

    /** Call once per frame. A per-second rate integrated over the next Advance. */
    UFUNCTION(BlueprintCallable, Category="FlowForge")
    void Emit(const FFlowForgeSource& Source);

    /** With Automatic Step disabled call once after adding all inputs for this frame. */
    UFUNCTION(BlueprintCallable, Category="FlowForge")
    void Advance(float DeltaSeconds);

    UFUNCTION(BlueprintCallable, Category="FlowForge")
    void ResetFlow();

    UFUNCTION(BlueprintCallable, Category="FlowForge")
    void CutHistory();

    /** Record and replay the fixed-step source stream on the same static region and preset. */
    UFUNCTION(BlueprintCallable, Category="FlowForge|Replay")
    void StartRecording();

    UFUNCTION(BlueprintCallable, Category="FlowForge|Replay")
    FString EndRecording();

    UFUNCTION(BlueprintCallable, Category="FlowForge|Replay")
    bool PlayRecording(const FString& Stream);

    // Diagnostic readback, deliberately off the performance path. File stem must be an absolute path.
    void ReadBackNextStep(const FString& Stem);

    virtual void OnRegister() override;
    virtual void OnUnregister() override;
    virtual void TickComponent(float DeltaSeconds,ELevelTick TickType,FActorComponentTickFunction* TickFunction) override;

private:
    TSharedPtr<FFlowForgeView, ESPMode::ThreadSafe> Extension;
    TArray<FFlowForgeSource> Pending, Rates, Integral;
    TMap<int32, TArray<FFlowForgeSource>> Replay;
    bool bRecording = false;
    bool bReplaying = false;
    FString Tape, Readback;
    double Remainder = 0.;
    uint32 Revision = 1, HistoryId = 1;
    int32 BudgetFrames = 0;
    float FilteredCost = 0;
};

UCLASS(BlueprintType, Blueprintable)
class FLOWFORGE_API AFlowForgeVolume : public AActor
{
    GENERATED_BODY()
public:
    AFlowForgeVolume();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="FlowForge")
    TObjectPtr<UFlowForgeComponent> Region;
};

/** Optional actor driver. Assign a volume and the owner's first skeletal mesh supplies the foot sockets. */
UCLASS(ClassGroup=Rendering, BlueprintType, meta=(BlueprintSpawnableComponent))
class FLOWFORGE_API UFlowForgeInteractor : public UActorComponent
{
    GENERATED_BODY()
public:
    UFlowForgeInteractor();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    TObjectPtr<AFlowForgeVolume> Volume;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    FName LeftFoot = TEXT("foot_l");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    FName RightFoot = TEXT("foot_r");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge", meta=(ClampMin="1"))
    float CapsuleRadius = 45;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    FLinearColor Tint = FLinearColor(.54f,.76f,1.f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    bool bStir = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    bool bDye = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FlowForge")
    bool bAutomaticTrack = true;

    UFUNCTION(BlueprintCallable, Category="FlowForge")
    void Track(USkeletalMeshComponent* Mesh, float DeltaSeconds);
    void TrackSkinned(USkinnedMeshComponent* Mesh, float DeltaSeconds);

    UFUNCTION(BlueprintCallable, Category="FlowForge")
    void ResetTrack() { bValid = false; }

    virtual void TickComponent(float DeltaSeconds,ELevelTick TickType,FActorComponentTickFunction* TickFunction) override;
private:
    FVector Previous[3] = {};
    bool bValid = false;
};
