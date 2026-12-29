#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FlowForgeComponent.h"
#include "FlowPortrait.generated.h"

class UMeshComponent;
class ADirectionalLight;
class UTextureRenderTarget2D;
struct FFlowPortraitRuntime;

USTRUCT(BlueprintType)
struct FLOWFORGE_API FFlowPortraitStyle
{
    GENERATED_BODY()

    /** Unique among actors participating in this world. 0 automatically allocates 1..255. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Identity",meta=(ClampMin="0",ClampMax="255"))
    int32 Stencil=0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Identity")
    FName LeftEye=TEXT("eye_l");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Identity")
    FName RightEye=TEXT("eye_r");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Identity")
    FName HeadBone=TEXT("head");
    /** Offset in world cm relative to the first mesh pivot. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Projection")
    FVector AnchorOffset=FVector(0.,0.,85.);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Projection",meta=(ClampMin="8",ClampMax="1200"))
    float HalfSpan=112.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Projection",meta=(ClampMin="0",ClampMax="100"))
    float ExtraBounds=2.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ink")
    FLinearColor LineColor=FLinearColor(.013f,.006f,.023f);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ink",meta=(ClampMin="0",ClampMax="2"))
    float LineWeight=1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shadows",meta=(ClampMin="0",ClampMax="2"))
    float ShadowWeight=1.f;
    /** Cast into the local spot projections. Does not affect illumination,
     * visibility on camera, casting into the key or the fluid simulation. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Shadows")
    bool bCastSpotShadows=true;
    /** Send SunDir/Radiance and optional face parameters to dynamic material instances. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material")
    bool bDriveMaterial=false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material")
    FName DirectionParameter=TEXT("SunDir");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material")
    FName EnergyParameter=TEXT("Radiance");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material")
    FName EyeParameter=TEXT("EyeOrigin");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material")
    FName HeadParameter=TEXT("HeadZ");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material")
    int32 EyeSlot=0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material")
    int32 HeadSlot=1;
    /** Set only on materials that implement FlowSolar.ush. Other meshes receive the effect in the post pass. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material")
    bool bSolarMaterial=false;
    /** Disable post-pass environment shading on meshes already lit by the engine's shadows. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material")
    bool bReceiveEnvironment=true;
};

/** Local-space triangles belonging to one movable mesh. Several parts share one stencil
 * and shadow map. Data is copied on registration, only transforms change each tick. */
USTRUCT(BlueprintType)
struct FLOWFORGE_API FFlowPortraitPart
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry")
    TObjectPtr<UMeshComponent> Mesh=nullptr;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry")
    TArray<FVector> Positions;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry")
    TArray<int32> Indices;
};

USTRUCT(BlueprintType)
struct FLOWFORGE_API FFlowPortraitCounter
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="GPU")
    TArray<float> SkinMS;
    UPROPERTY(BlueprintReadOnly, Category="GPU")
    TArray<float> RasterMS;
    UPROPERTY(BlueprintReadOnly, Category="GPU")
    float FilterMS=0;
    UPROPERTY(BlueprintReadOnly, Category="GPU")
    float CompositeMS=0;
    UPROPERTY(BlueprintReadOnly, Category="GPU")
    float ScreenFraction=0;
    UPROPERTY(BlueprintReadOnly, Category="GPU")
    int32 Rectangles=0;
    UPROPERTY(BlueprintReadOnly, Category="GPU")
    int32 SampleCount=0;
    UPROPERTY(BlueprintReadOnly,Category="GPU")
    float KeyMS=0;
    UPROPERTY(BlueprintReadOnly,Category="GPU")
    float SpotShadowMS=0;
    UPROPERTY(BlueprintReadOnly,Category="GPU")
    float ListMS=0;
    UPROPERTY(BlueprintReadOnly,Category="GPU")
    float DirectMS=0;
    UPROPERTY(BlueprintReadOnly,Category="GPU")
    int32 ActiveLights=0;
    UPROPERTY(BlueprintReadOnly,Category="GPU")
    int32 AnimatedUpdates=0;
    UPROPERTY(BlueprintReadOnly,Category="GPU")
    int32 ApproximateLights=0;
    UPROPERTY(BlueprintReadOnly,Category="GPU")
    int32 ReusedLights=0;
    UPROPERTY(BlueprintReadOnly,Category="GPU")
    int32 DrawnLights=0;
    UPROPERTY(BlueprintReadOnly,Category="GPU")
    int32 ListMode=0;
};

/** A finite perspective spotlight. Radiance is linear scene RGB at 250 cm.
 * Use the same array slot for a fixture while its pose or flux animates. */
USTRUCT(BlueprintType)
struct FLOWFORGE_API FFlowLamp
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Lamp")
    FVector Position=FVector(0,0,300);
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Lamp")
    FVector Direction=FVector(0,0,-1);
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Lamp")
    FLinearColor Radiance=FLinearColor(1.f,.57f,.22f);
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Lamp",meta=(ClampMin="12",ClampMax="8192"))
    float Range=660.f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Lamp",meta=(ClampMin="0",ClampMax="77"))
    float InnerDegrees=17.f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Lamp",meta=(ClampMin="3",ClampMax="78"))
    float OuterDegrees=31.f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Lamp",meta=(ClampMin="0",ClampMax="10"))
    float Importance=1.f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Lamp")
    bool bShadows=true;
};

/** One manager per view family. Supports dynamic registration of up to four independent
 * subjects. Require Custom Depth with Stencil enabled. World-space inputs in centimeters. */
UCLASS(ClassGroup=(Rendering),meta=(BlueprintSpawnableComponent))
class FLOWFORGE_API UFlowPortraitComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    UFlowPortraitComponent();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portrait")
    bool bEnabled=true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portrait")
    bool bAutomaticSubmit=true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portrait")
    TObjectPtr<ADirectionalLight> KeyLight=nullptr;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portrait")
    FVector FallbackSunDirection=FVector(.36,-.89,.28);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portrait")
    FLinearColor FallbackRadiance=FLinearColor(1,.78f,.55f);
    /** Obstacle centers in world XY. Tops measured above FloorZ. Up to six per receiver along the light ray. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portrait")
    TArray<FFlowForgeObstacle> Occluders;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portrait")
    float FloorZ=0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portrait",meta=(ClampMin="0",ClampMax="3"))
    float Softness=1.f;
    /** 0..3 = 512, 768, 1024 or 1280 texels per side. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portrait",meta=(ClampMin="0",ClampMax="3"))
    int32 Quality=1;
    /** 0 final, 1 self, 2 outlines, 3 IDs, 4 environment, 5 cast, 6 combined,
     * 7 temporal confidence, 8 raw samples, 9 motion validity, 10 filtered self. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug",meta=(ClampMin="0",ClampMax="10"))
    int32 DebugMode=0;
    /** 20 reference, 21 cropped, 22 mutual, 23 temporal, 24 shared key,
     * 27 registered geometry, 28 local lights, 29 tile lists, 30 shadow budget. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug",meta=(ClampMin="16",ClampMax="30"))
    int32 Stage=30;
    /** Register triangles independently of the planar fluid collision field.
     * The key projects onto a fixed square in the plane orthogonal to the light.
     * Empty or disabled collections do not allocate any texture. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Local lights")
    bool bLocalKey=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Local lights")
    FVector KeyCenter=FVector(0,0,120);
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Local lights",meta=(ClampMin="64",ClampMax="3000"))
    float KeyHalfWidth=864.f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Local lights")
    bool bHighResolutionKey=false;
    /** 0 lit, 1 key, 2 atlas, 3 unoccluded key, 4 local lights, 5 unblocked
     * local lights, 6 surface list, 7 inside cones, 8 air list, 9 HUD. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Local lights")
    int32 LightingDebug=0;
    UFUNCTION(BlueprintCallable,Category="FlowForge|Light")
    bool SetOccluder(int32 Handle,const FFlowPortraitPart& Part,bool CastKey=true,bool CastSpots=true);
    UFUNCTION(BlueprintCallable,Category="FlowForge|Light")
    void RemoveOccluder(int32 Handle);
    UFUNCTION(BlueprintCallable,Category="FlowForge|Light")
    void ClearOccluders();
    /** 0 redraw all, 1 round robin, 2 screen score, 3 actors with hysteresis.
     * The budget counts full character projections. Geometry-only repairs are
     * tracked separately. Never retain a stale character silhouette. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Shadow budget",meta=(ClampMin="0",ClampMax="3"))
    int32 ShadowPolicy=0;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Shadow budget",meta=(ClampMin="1",ClampMax="16"))
    int32 ShadowLimit=2;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Shadow budget",meta=(ClampMin="0",ClampMax="1"))
    float ShadowHysteresis=.26f;
    /** 0 exhaustive, 1 CPU projected rectangles, 2 compute 8, 3 compute 16, 4 automatic, 5 surface only (16). */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Light lists",meta=(ClampMin="0",ClampMax="5"))
    int32 LampLists=4;
    /** Lower capacities are a correctness stress test. A full list always falls back to iteration. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Light lists",meta=(ClampMin="1",ClampMax="16"))
    int32 ListCapacity=16;
    /** 0 integrate at each step. 1/2 bake spots into a per-view 3D field at
     * two resolutions. 3/4 additionally filter the registered key there. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Local lights",meta=(ClampMin="0",ClampMax="4"))
    int32 LampMedium=0;
    /** Up to sixteen lamps. Zero radiance retains slot identity. No native UE spotlight is added. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Local lights")
    TArray<FFlowLamp> Lamps;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Local lights",meta=(ClampMin="128",ClampMax="1024"))
    int32 SpotSize=384;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Local lights",meta=(ClampMin="0",ClampMax="1"))
    float NightBlend=0.f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Local lights")
    bool bLitFog=true;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Local lights")
    bool bLitGround=true;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Local lights")
    bool bLitPeople=true;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Local lights")
    bool bActorCulling=true;
    /** Optional clock supplied by a host for matching measurements to simulation updates. */
    int32 LightingStep=-1;
    /** Prefix for the compact receiver/medium comparison. No readback in normal rendering. */
    FString AuditFile;
    /** Optional prefix for a synchronous dump of the light data. Empty for normal rendering. */
    FString LightProbeFile;
    /** 0 whole view, 1 union of all bounds, 2 merge only overlapping bounds. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Performance",meta=(ClampMin="0",ClampMax="2"))
    int32 CropMode=2;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Performance")
    bool bCacheDepth=true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Performance")
    bool bIndexed=true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Performance")
    bool bProfile=false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portrait")
    bool bCastAcross=true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portrait")
    bool bEnvironment=true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portrait")
    bool bVariableFilter=true;
    /** 0 spatial, 1 fixed sparse, 2 blue noise, 3 reproject, 4 reject, 5 clamp, 6 adaptive, 7 high sample. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="History",meta=(ClampMin="0",ClampMax="7"))
    int32 HistoryMode=0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="History",meta=(ClampMin="0",ClampMax="0.96"))
    float HistoryWeight=.81f;

    /** Returns assigned stencil, or 0 on failure. Cooked meshes need UFlowPortraitCaster or CPU access to LOD 0. */
    UFUNCTION(BlueprintCallable,Category="FlowForge|Portrait")
    int32 AddSubject(UMeshComponent* Mesh,const FFlowPortraitStyle& Style);
    UFUNCTION(BlueprintCallable,Category="FlowForge|Portrait")
    int32 AddRigidParts(const TArray<FFlowPortraitPart>& Parts,const FFlowPortraitStyle& Style);
    UFUNCTION(BlueprintCallable,Category="FlowForge|Portrait")
    bool RemoveSubject(int32 Stencil);
    UFUNCTION(BlueprintCallable,Category="FlowForge|Portrait")
    bool SetSubjectStyle(int32 Stencil,const FFlowPortraitStyle& Style);
    UFUNCTION(BlueprintCallable,Category="FlowForge|Portrait")
    void ClearSubjects();
    UFUNCTION(BlueprintPure,Category="FlowForge|Portrait")
    int32 SubjectCount() const;
    UFUNCTION(BlueprintCallable,Category="FlowForge|Portrait")
    void CutHistory();
    UFUNCTION(BlueprintCallable,Category="FlowForge|Portrait")
    void Submit();
    /** Log RHI and texture counters after a test. Not a process-wide VRAM measurement. */
    static void ReportDevice();
    UFUNCTION(BlueprintCallable,Category="FlowForge|Portrait")
    void Disable();
    UFUNCTION(BlueprintCallable,Category="FlowForge|Portrait")
    void Enable();
    UFUNCTION(BlueprintPure,Category="FlowForge|Portrait")
    FFlowPortraitCounter GetPortraitStats() const;
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* Tick) override;
    virtual void OnUnregister() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> LightAtlas;
    UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> LightTable;
    TSharedPtr<FFlowPortraitRuntime> Data;
    void Release();
public:
    /** Optional, synchronous test-only readback of a single view. Empty in normal use. */
    FString ProbeFile;
};
