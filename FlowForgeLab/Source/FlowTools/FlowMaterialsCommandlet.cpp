#include "FlowMaterialsCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/World.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "../FlowForgeLab/GalleryGeometry.h"
#include "Engine/Level.h"
#include "Camera/CameraActor.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionPixelNormalWS.h"
#include "FlowForgeComponent.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

UFlowMaterialsCommandlet::UFlowMaterialsCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
    ShowErrorCount = true;
}

namespace FlowAssets
{
    template<class T>
    T* Node(UMaterial* M, int32 X, int32 Y)
    {
        T* Expr = NewObject<T>(M, NAME_None, RF_Transactional);
        Expr->Material = M;
        Expr->MaterialExpressionEditorX = X;
        Expr->MaterialExpressionEditorY = Y;
        M->GetExpressionCollection().AddExpression(Expr);
        return Expr;
    }

    UMaterialExpressionCustom* Custom(UMaterial* M, const FString& Name, const FString& Code, int32 Y)
    {
        auto* N = Node<UMaterialExpressionCustom>(M, -405, Y);
        N->Description = Name;
        N->Code = Code;
        N->OutputType = CMOT_Float3;
        N->Inputs.Reset();
        return N;
    }

    void Connect(UMaterialExpressionCustom* Expr, FName Name, UMaterialExpression* Source)
    {
        auto& In = Expr->Inputs.AddDefaulted_GetRef();
        In.InputName = Name;
        In.Input.Connect(0, Source);
    }

    bool Make(const FString& Name, bool bReplace)
    {
        const FString AssetName = TEXT("M_Flow") + Name;
        const FString PackageName = TEXT("/Game/Forge/") + AssetName;
        const FString File = FPackageName::LongPackageNameToFilename(PackageName,
            FPackageName::GetAssetPackageExtension());
        if (FPaths::FileExists(File) && !bReplace)
        {
            UE_LOG(LogTemp, Display, TEXT("FF_MATERIAL kept %s (use -ReplaceGenerated to regenerate)"), *AssetName);
            return true;
        }
        FString Shader;
        const FString SourcePath = FPaths::Combine(FPaths::ProjectDir(), TEXT("Art"), Name + TEXT(".hlsl"));
        if (!FFileHelper::LoadFileToString(Shader, *SourcePath))
        {
            UE_LOG(LogTemp, Error, TEXT("Cannot read %s"), *SourcePath);
            return false;
        }
        UPackage* Pkg = CreatePackage(*PackageName);
        Pkg->FullyLoad();
        UMaterial* M = NewObject<UMaterial>(Pkg, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
        M->PreEditChange(nullptr);
        const bool bRunner = Name == TEXT("Runner");
        const bool bLit = Name == TEXT("Stone") || Name == TEXT("Brass") || bRunner;
        const bool bSky = Name == TEXT("Sky");
        M->SetShadingModel(bLit ? MSM_DefaultLit : MSM_Unlit);
        M->TwoSided = !bRunner;
        M->bUsedWithSkeletalMesh = bRunner;
        auto* Data = M->GetEditorOnlyData();
        auto* Fn = Custom(M, Name, Shader, bLit ? -190 : 110);
        auto NightInput=[&](UMaterialExpressionCustom* Target)
        {
            auto* Opacity=Node<UMaterialExpressionScalarParameter>(M,-850,2300);
            Opacity->ParameterName=TEXT("Nightfall");
            Opacity->DefaultValue=0.f;
            Opacity->UpdateParameterGuid(true,true);
            Connect(Target,TEXT("Nightfall"),Opacity);
        };
        if(bSky) NightInput(Fn);
        if (bSky || bRunner) Connect(Fn, TEXT("TowardEye"), Node<UMaterialExpressionCameraVectorWS>(M,-830,-335));
        if (bRunner)
        {
            auto* Color = Node<UMaterialExpressionVectorParameter>(M,-825,0);
            Color->ParameterName = TEXT("PaintColor");
            Color->DefaultValue = FLinearColor(.8f,.21f,.05f);
            Color->UpdateParameterGuid(true,true);
            Connect(Fn,TEXT("Paint"),Color);
            Connect(Fn,TEXT("Surface"),Node<UMaterialExpressionPixelNormalWS>(M,-815,480));
        }
        if (!bSky && !bRunner) Connect(Fn,TEXT("Paint"),Node<UMaterialExpressionVertexColor>(M,-820,0));
        if (bLit && !bRunner) Connect(Fn, TEXT("At"), Node<UMaterialExpressionWorldPosition>(M,-820,260));
        UMaterialExpression* Albedo=Fn;
        if(bLit && !bRunner)
        {
            FString Ground;
            if(!FFileHelper::LoadFileToString(Ground,*(FPaths::ProjectDir()/TEXT("Art/Ground.hlsl")))) return false;
            auto* Shade=Custom(M,TEXT("Sole contact"),Ground,-182);
            Shade->MaterialExpressionEditorX=-298;
            Fn->MaterialExpressionEditorX=-670;
            Connect(Shade,TEXT("Pigment"),Fn);
            Connect(Shade,TEXT("At"),Node<UMaterialExpressionWorldPosition>(M,-817,496));
            int32 I=0;
            for(const TCHAR* Key:{TEXT("HeelAL"),TEXT("HeelAR"),TEXT("HeelBL"),TEXT("HeelBR"),
                                  TEXT("ToeAL"),TEXT("ToeAR"),TEXT("ToeBL"),TEXT("ToeBR")})
            {
                auto* Param=Node<UMaterialExpressionVectorParameter>(M,-836,650+I++*180);
                Param->ParameterName=Key;
                Param->DefaultValue=FLinearColor(0,0,10000,0);
                Param->UpdateParameterGuid(true,true);
                Connect(Shade,Key,Param);
            }
            Albedo=Shade;
        }
        if (bLit)
        {
            Data->BaseColor.Connect(0, Albedo);
            const bool bBrass = Name == TEXT("Brass");
            Data->Roughness.UseConstant = true;
            Data->Roughness.Constant = bRunner ? .33f : bBrass ? .39f : .72f;
            Data->Specular.UseConstant = true;
            Data->Specular.Constant = bRunner ? .56f : bBrass ? .44f : .23f;
            Data->Metallic.UseConstant = true;
            Data->Metallic.Constant = bRunner ? .30f : bBrass ? .54f : .02f;
            auto* Fill = Custom(M, TEXT("Diffuse return"),
                bRunner ? TEXT("return Pigment * float3(.26,.27,.32);") :
                bBrass ? TEXT("return Pigment * lerp(float3(.21,.137,.083),float3(.114,.077,.058),Nightfall);") :
                TEXT("return Pigment * lerp(float3(.102,.173,.27),float3(.022,.045,.115),Nightfall)+float3(.001,.002,.004);"), 215);
            if(!bRunner) NightInput(Fill);
            Connect(Fill, TEXT("Pigment"), Albedo);
            Data->EmissiveColor.Connect(0, Fill);
        }
        else Data->EmissiveColor.Connect(0, Fn);
        M->PostEditChange();
        FAssetRegistryModule::AssetCreated(M);
        Pkg->MarkPackageDirty();
        FSavePackageArgs Save;
        Save.TopLevelFlags = RF_Public | RF_Standalone;
        Save.SaveFlags = SAVE_NoError;
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
        if (!UPackage::SavePackage(Pkg, M, *File, Save))
        {
            UE_LOG(LogTemp, Error, TEXT("Failed to save %s"), *File);
            return false;
        }
        UE_LOG(LogTemp, Display, TEXT("FF_MATERIAL wrote %s"), *AssetName);
        return true;
    }
}

static bool PopulatePreview(UWorld* World,AFlowForgeVolume* Region)
{
    // Editor-only instances let the level open on the set before Play. PIE hides this group,
    // and cooking strips it. The host recreates the same mesh topology from C++.
    ForgeSet::FGallery Model;
    Model.Build();
    Region->SetActorLocation(FVector(0,0,115));
    Region->Region->Obstacles=Model.Blocks;
    auto* Gallery=World->SpawnActor<AActor>();
    if(!Gallery) return false;
    Gallery->bIsEditorOnlyActor=true;
    Gallery->SetActorHiddenInGame(true);
    Gallery->SetActorLabel(TEXT("Meridian gallery | editor preview"));
    auto* Root=NewObject<USceneComponent>(Gallery,TEXT("Gallery"),RF_Transactional);
    Gallery->AddInstanceComponent(Root);
    Gallery->SetRootComponent(Root);
    Root->RegisterComponent();
    auto Layer=[&](const TCHAR* Name,const ForgeSet::FMesh& Mesh,bool Shadow)
    {
        const FString Path=FString::Printf(TEXT("/Game/Forge/M_Flow%s.M_Flow%s"),Name,Name);
        UMaterialInterface* Mat=LoadObject<UMaterialInterface>(nullptr,*Path);
        if(!Mat) return false;
        auto* Part=NewObject<UProceduralMeshComponent>(Gallery,FName(Name),RF_Transactional);
        Part->SetupAttachment(Root);
        Gallery->AddInstanceComponent(Part);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCastShadow(Shadow);
        Part->SetMaterial(0,Mat);
        Mesh.Upload(*Part);
        Part->RegisterComponent();
        return true;
    };
    if(!Layer(TEXT("Stone"),Model.Stone,true) || !Layer(TEXT("Brass"),Model.Brass,false) ||
        !Layer(TEXT("Glow"),Model.Glow,false) || !Layer(TEXT("Sky"),Model.Sky,false)) return false;
    for(int32 I=0;I<2;++I)
    {
        auto* Lamp=World->SpawnActor<ADirectionalLight>();
        Lamp->bIsEditorOnlyActor=true;
        Lamp->SetActorHiddenInGame(true);
        Lamp->SetActorLabel(I==0?TEXT("Preview | sunlight"):TEXT("Preview | fill"));
        auto* B=Lamp->GetLightComponent();
        B->SetMobility(EComponentMobility::Movable);
        B->SetIntensity(I==0 ? 5.f : 1.1f);
        B->SetLightColor(I==0 ? FLinearColor(1,.78f,.55f) : FLinearColor(.48f,.69f,1));
        B->SetCastShadows(I==0);
        Lamp->SetActorLocationAndRotation(FVector(0,0,480),I==0 ? FRotator(-18,119,0) : FRotator(-33,-35,0));
    }
    if (World->EditorViews.IsValidIndex(int32(ELevelViewportType::LVT_Perspective)))
        World->EditorViews[int32(ELevelViewportType::LVT_Perspective)]=FLevelViewportInfo(
            FVector(-1180,-169,187),FRotator(-4,8,0),10000.f);
    return true;
}

// A real UE level with an editable, registered fog region and a camera bookmark.
// The sample host builds the animated gallery from code during Play.
static bool WriteGallery(bool bReplace)
{
    const FString PackageName(TEXT("/Game/Forge/FlowGallery"));
    const FString File=FPackageName::LongPackageNameToFilename(PackageName,FPackageName::GetMapPackageExtension());
    if (FPaths::FileExists(File) && !bReplace) return true;
    UPackage* Pkg=CreatePackage(*PackageName);
    // This commandlet is constructing the entire level from scratch, including on regeneration.
    // Only the explicit -ReplaceGenerated path is allowed to replace an existing package.
    Pkg->MarkAsFullyLoaded();
    Pkg->SetPackageFlags(PKG_ContainsMap);
    UWorld* World=UWorld::CreateWorld(EWorldType::Inactive,false,TEXT("FlowGallery"),Pkg,false);
    if(!World) return false;
    World->SetFlags(RF_Public|RF_Standalone);
    auto* Region=World->SpawnActor<AFlowForgeVolume>();
    if(!Region) return false;
    Region->SetActorLabel(TEXT("FlowForge | Fog region"));
    if(!PopulatePreview(World,Region)) return false;
    auto* Preview=World->SpawnActor<ACameraActor>();
    Preview->SetActorLocationAndRotation(FVector(-1200,-285,179),FRotator(-6,14,0));
    Preview->SetActorLabel(TEXT("FlowForge | Entrance"));
    FAssetRegistryModule::AssetCreated(World);
    World->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags=RF_Public|RF_Standalone;
    Args.SaveFlags=SAVE_None;
    bool bOK=UPackage::SavePackage(Pkg,World,*File,Args);
    UE_LOG(LogTemp,Display,TEXT("FF_MAP %s %d"),*File,int32(bOK));
    World->DestroyWorld(false);
    return bOK;
}

int32 UFlowMaterialsCommandlet::Main(const FString& Params)
{
    const bool bReplace = FParse::Param(*Params, TEXT("ReplaceGenerated"));
    bool Ok = true;
    for (const TCHAR* Name : { TEXT("Stone"), TEXT("Brass"), TEXT("Glow"), TEXT("Sky"), TEXT("Runner") })
    {
        Ok &= FlowAssets::Make(Name, bReplace);
    }
    return (Ok && WriteGallery(bReplace)) ? 0 : 1;
}
