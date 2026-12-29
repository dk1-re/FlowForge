// Local, editor-only import. No PMX reader, file IO or dynamic mesh work at play time.
#include "Animation/Skeleton.h"
#include "AssetCompilingManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "BoneWeights.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "FlowPortraitCaster.h"
#include "ImageCore.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "ImageUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPixelNormalWS.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ReferenceSkeleton.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "SkeletalMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace LocalCast
{
    static FString StageDir() { return FPaths::ProjectSavedDir() / TEXT("Cast"); }
    template <class T>
    static T* Begin(const FString& Name)
    {
        UPackage* Pkg=CreatePackage(*(TEXT("/Game/Duet/")+Name));
        Pkg->FullyLoad();
        T* Asset=NewObject<T>(Pkg,*Name,RF_Public|RF_Standalone|RF_Transactional);
        Asset->PreEditChange(nullptr);
        return Asset;
    }
    static bool Write(UObject* Asset)
    {
        UPackage* Pkg=Asset->GetOutermost();
        FAssetRegistryModule::AssetCreated(Asset);
        Pkg->MarkPackageDirty();
        const FString File=FPackageName::LongPackageNameToFilename(Pkg->GetName(),FPackageName::GetAssetPackageExtension());
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(File),true);
        FSavePackageArgs Settings;
        Settings.TopLevelFlags=RF_Public|RF_Standalone;
        if(!UPackage::SavePackage(Pkg,Asset,*File,Settings))
        {
            UE_LOG(LogTemp,Error,TEXT("CAST save failed: %s"),*File);
            return false;
        }
        return true;
    }
    template <class T>
    static T* Expr(UMaterial* M,int X,int Y)
    {
        T* E=NewObject<T>(M, NAME_None, RF_Transactional);
        E->Material=M;
        E->MaterialExpressionEditorX=X;
        E->MaterialExpressionEditorY=Y;
        M->GetExpressionCollection().AddExpression(E);
        return E;
    }
    static void Pin(UMaterialExpressionCustom* Node,FName Name,UMaterialExpression* E)
    {
        auto& Socket=Node->Inputs.AddDefaulted_GetRef();
        Socket.InputName=Name;
        Socket.Input.Connect(0,E);
    }
    static UMaterialExpressionCustom* Function(UMaterial* M,const TCHAR* Label,const FString& Code,int Y)
    {
        auto* Node=Expr<UMaterialExpressionCustom>(M,-450,Y);
        Node->Description=Label;
        Node->Code=Code;
        Node->OutputType=CMOT_Float3;
        Node->Inputs.Reset();
        return Node;
    }
    // In head space, origin at the midpoint of the eye joints. Each column
    // describes a key light azimuth from frontal to back in steps of pi/7.
    // The contour is a boundary between shadow (-) and light (+), in cm.
    // Keep the tip of the nose lit a little longer than the philtrum.
    static UTexture2D* FaceAtlas(const FString& Who)
    {
        constexpr int32 Side=192;
        constexpr int32 Width=Side*4, Height=Side*2;
        constexpr float Level[]={-10,-7.1f,-5.6f,-4,-3.2f,-2.45f,-1.7f,-.4f,1,2.25f,4.35f,10};
        constexpr float Line[][8]={
            {-12,-7.1f,-3.2f, .3f,3.3f,6.3f,9.3f,12},
            {-12,-6.6f,-3.5f,-.7f,2.0f,5.9f,8.7f,12},
            {-12,-6.2f,-4.3f,-1.6f,1.7f,5.2f,8.4f,12},
            {-12,-6.5f,-4.6f,-1.7f,1.3f,4.5f,7.6f,12},
            {-12,-6.9f,-4.2f,-.7f,1.6f,4.9f,8.3f,12},
            {-12,-7.4f,-5.5f,-2.5f,-.6f,3.4f,7.2f,12},
            {-12,-7.2f,-5.1f,-1.7f, .3f,4.0f,7.4f,12},
            {-12,-6.9f,-4.6f,-1.0f, .9f,4.6f,7.8f,12},
            {-12,-6.7f,-4.9f,-1.2f, .7f,4.7f,7.7f,12},
            {-12,-7.4f,-5.8f,-2.3f, .6f,4.0f,7.3f,12},
            {-12,-7.7f,-5.6f,-2.1f, .9f,4.2f,7.6f,12},
            {-12,-7.8f,-5.4f,-1.6f,1.2f,4.9f,7.8f,12}
        };
        const bool bAstra=Who==TEXT("Astra");
        TArray<uint8> Gray;
        Gray.SetNumUninitialized(Width*Height);
        for(int A=0;A<8;++A)
        {
            FVector2f Knots[UE_ARRAY_COUNT(Level)];
            for(int I=0;I<int(UE_ARRAY_COUNT(Level));++I)
            {
                float Y=Level[I];
                if(bAstra && I>1 && I<7) Y-=.24f;
                Knots[I]=FVector2f(Line[I][A]*(bAstra?.932f:1.f),Y);
            }
            for(int Row=0;Row<Side;++Row) for(int X=0;X<Side;++X)
            {
                FVector2f P((X+.5f)*(20.f/Side)-10.f,(Row+.5f)*(20.f/Side)-10.f);
                float MinD2=1e8f,Edge=0;
                for(int I=1;I<int(UE_ARRAY_COUNT(Level));++I)
                {
                    const FVector2f U=Knots[I-1],D=Knots[I]-U;
                    const float T=FMath::Clamp(((P-U)|D)/D.SizeSquared(),0.f,1.f);
                    MinD2=FMath::Min(MinD2,(P-U-T*D).SizeSquared());
                    if(P.Y>=U.Y && P.Y<=Knots[I].Y) Edge=U.X+(P.Y-U.Y)*D.X/D.Y;
                }
                const float Signed=FMath::Sqrt(MinD2)*(P.X<Edge?-1.f:1.f);
                Gray[(A/4*Side+Row)*Width+A%4*Side+X]=uint8(FMath::Clamp(FMath::RoundToInt(128.f+Signed*21.f),0,255));
            }
        }
        UTexture2D* T=Begin<UTexture2D>(TEXT("T_")+Who+TEXT("_FaceSDF"));
        T->Source.Init(Width,Height,1,1,TSF_G8,Gray.GetData());
        T->SRGB=false;
        T->CompressionSettings=TC_Grayscale;
        T->NeverStream=true;
        T->Filter=TF_Bilinear;
        T->AddressX=TA_Clamp;
        T->AddressY=TA_Clamp;
        T->MipGenSettings=TMGS_NoMipmaps;
        T->PostEditChange();
        return Write(T)?T:nullptr;
    }

    static UMaterial* Outfit(const FString& Name,int Slot,UTexture2D* Tex,UTexture2D* Field,UTexture2D* Underlay,const FString& Shader)
    {
        UMaterial* M=Begin<UMaterial>(Name);
        M->SetShadingModel(MSM_Unlit);
        M->TwoSided=true;
        M->bUsedWithSkeletalMesh=true;
        const FString Body=FString::Printf(TEXT("const int Region=%d;\n#define DUET_SLOT %d\n#define DUET_ASTRA %d\n"),
            Slot,Slot,int(Name.StartsWith(TEXT("M_Astra"))))+Shader+TEXT("\n#undef DUET_SLOT\n#undef DUET_ASTRA\n");
        auto* Fn=Function(M,TEXT("Duet 3.0  •  sunlight, fill and brass lamps"),Body,-820);
        Fn->IncludeFilePaths.Add(TEXT("/Plugin/FlowForge/Public/FlowSolar.ush"));
        auto* Sample=Expr<UMaterialExpressionTextureSample>(M,-1280,-1280);
        Sample->Texture=Tex;
        Sample->SamplerType=SAMPLERTYPE_Color;
        if(Underlay)
        {
            // The source uses a color layer with alpha over exactly the
            // same vertex triples. Blend in linear RGB, output opaque, and
            // keep only one writer for the depth and shadow maps.
            auto* BaseSample=Expr<UMaterialExpressionTextureSample>(M,-1710,-1650);
            BaseSample->Texture=Underlay;
            BaseSample->SamplerType=SAMPLERTYPE_Color;
            Sample->MaterialExpressionEditorX=-1710;
            auto* Color=Expr<UMaterialExpressionLinearInterpolate>(M,-1290,-1370);
            Color->A.Connect(0,BaseSample);
            Color->B.Connect(0,Sample);
            Color->Alpha.Connect(4,Sample);
            Pin(Fn,TEXT("Albedo"),Color);
        }
        else Pin(Fn,TEXT("Albedo"),Sample);
        Pin(Fn,TEXT("N"),Expr<UMaterialExpressionPixelNormalWS>(M,-1280,-970));
        Pin(Fn,TEXT("ToViewer"),Expr<UMaterialExpressionCameraVectorWS>(M,-1280,-860));
        auto Vector=[&](const TCHAR* Key,int Y,FLinearColor Default)
        {
            auto* V=Expr<UMaterialExpressionVectorParameter>(M,-1280,Y);
            V->ParameterName=Key;
            V->DefaultValue=Default;
            V->UpdateParameterGuid(true,true);
            Pin(Fn,Key,V);
            return V;
        };
        Vector(TEXT("SunDir"),-740,FLinearColor(.51f,-.80f,.31f));
        Vector(TEXT("Radiance"),-540,FLinearColor(1.f,.78f,.55f));
        auto* State=Expr<UMaterialExpressionScalarParameter>(M,-1280,-350);
        State->ParameterName=TEXT("InkStage");
        State->DefaultValue=20.f;
        State->UpdateParameterGuid(true,true);
        Pin(Fn,TEXT("InkStage"),State);
        auto* Data=M->GetEditorOnlyData();
        Data->EmissiveColor.Connect(0,Fn);
        if(Slot==0 || Slot==2)
            Pin(Fn,TEXT("Feature"),Expr<UMaterialExpressionVertexColor>(M,-1280,-195));
        Pin(Fn,TEXT("PixelWS"),Expr<UMaterialExpressionWorldPosition>(M,-1280,-50));
        Fn->IncludeFilePaths.Add(TEXT("/Plugin/FlowForge/Public/FlowLantern.ush"));
        auto TextureInput=[&](const TCHAR* Key,int Y)
        {
            auto* T=Expr<UMaterialExpressionTextureObjectParameter>(M,-1280,Y);
            T->ParameterName=Key;
            T->Texture=LoadObject<UTexture2D>(nullptr,TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
            T->SamplerType=T->Texture && !T->Texture->SRGB?SAMPLERTYPE_LinearColor:SAMPLERTYPE_Color;
            T->UpdateParameterGuid(true,true);
            Pin(Fn,Key,T);
        };
        TextureInput(TEXT("FFAtlas"),4400);
        TextureInput(TEXT("FFTable"),5160);
        Vector(TEXT("FFEmit"),5460,FLinearColor::Black);
        Vector(TEXT("FFAim"),4700,FLinearColor::Black);
        Vector(TEXT("FFPlate"),4900,FLinearColor::Black);
        Vector(TEXT("InkDomain"),1730,FLinearColor::Black);
        for(int32 Block=0;Block<6;++Block)
        {
            Vector(*FString::Printf(TEXT("InkZone%d"),Block),1940+400*Block,FLinearColor::Black);
            Vector(*FString::Printf(TEXT("InkTop%d"),Block),2140+400*Block,FLinearColor::Black);
        }
        if(Slot==1)
        {
            Vector(TEXT("HeadZ"),130,FLinearColor(0,0,1));
            Pin(Fn,TEXT("CombUV"),Expr<UMaterialExpressionTextureCoordinate>(M,-1280,330));
        }
        if(Slot==0)
        {
            auto* Object=Expr<UMaterialExpressionTextureObject>(M,-1280,140);
            Object->Texture=Field;
            Object->SamplerType=SAMPLERTYPE_LinearGrayscale;
            Pin(Fn,TEXT("FaceField"),Object);
            Vector(TEXT("EyeOrigin"),355,FLinearColor(0,0,147));
            // Three spare UVs carry the original blink and mouth shapes.
            auto* WPO=Function(M,TEXT("Eyelids and lips"),
                TEXT("float3 p = float3(Lids,Pair.x)*Blink + float3(Pair.y,Lips)*Breath;\n")
                TEXT("return HeadX*p.x+HeadY*p.y+HeadZ*p.z;"),880);
            const FLinearColor Axes[]={FLinearColor(1,0,0),FLinearColor(0,1,0),FLinearColor(0,0,1)};
            int I=0;
            for(const TCHAR* Key:{TEXT("HeadX"),TEXT("HeadY"),TEXT("HeadZ")})
            {
                Pin(WPO,Key,Vector(Key,560+200*I,Axes[I]));
                ++I;
            }
            I=0;
            for(const TCHAR* Key:{TEXT("Lids"),TEXT("Pair"),TEXT("Lips")})
            {
                auto* UV=Expr<UMaterialExpressionTextureCoordinate>(M,-1280,1200+150*I);
                UV->CoordinateIndex=++I;
                Pin(WPO,Key,UV);
            }
            for(const TCHAR* Key:{TEXT("Blink"),TEXT("Breath")})
            {
                auto* Value=Expr<UMaterialExpressionScalarParameter>(M,-1280,1200+150*I++);
                Value->ParameterName=Key;
                Value->UpdateParameterGuid(true,true);
                Pin(WPO,Key,Value);
            }
            Data->WorldPositionOffset.Connect(0,WPO);
        }
        M->PostEditChange();
        return Write(M)?M:nullptr;
    }

    struct FRigJoint
    {
        ANSICHAR Name[32];
        int32 Parent;
        FVector3f Position;
    };
    struct FPoint
    {
        FVector3f Position;
        FVector3f Normal;
        FVector2f UV[4];
        int32 Joint[4];
        float Weight[4];
    };
    static_assert(sizeof(FRigJoint)==48 && sizeof(FPoint)==88);
    struct FPart
    {
        int32 Map;
        TArray<int32> Indices;
    };
    struct FSource
    {
        int32 Maps=0;
        TArray<FRigJoint> Rig;
        TArray<FPoint> Points;
        TArray<FPart> Parts;
        TArray<uint8> Tags;
        bool Open(const FString& Who)
        {
            TArray<uint8> Bin;
            if(!FFileHelper::LoadFileToArray(Bin,*(StageDir()/(Who+TEXT(".cast"))))) return false;
            int32 Cursor=0;
            auto Pull=[&](void* Ptr,int32 Bytes)
            {
                if(Bytes < 0 || Bytes > Bin.Num()-Cursor) return false;
                FMemory::Memcpy(Ptr,Bin.GetData()+Cursor,Bytes);
                Cursor+=Bytes;
                return true;
            };
            int32 Header[5];
            if(!Pull(Header,sizeof(Header)) || Header[0]!=0x32434646 ||
                !FMath::IsWithinInclusive(Header[1],1,1024) || !FMath::IsWithinInclusive(Header[2],1,250000) ||
                !FMath::IsWithinInclusive(Header[3],1,7) || !FMath::IsWithinInclusive(Header[4],1,5)) return false;
            Rig.SetNum(Header[1]); Points.SetNum(Header[2]); Parts.SetNum(Header[3]); Maps=Header[4];
            if(!Pull(Rig.GetData(),sizeof(FRigJoint)*Rig.Num()) || !Pull(Points.GetData(),sizeof(FPoint)*Points.Num())) return false;
            TSet<FName> Seen;
            for(int32 I=0;I<Rig.Num();++I)
            {
                const auto& B=Rig[I];
                if(!B.Name[0] || B.Name[31] || (I==0 ? B.Parent!=-1 : B.Parent<0 || B.Parent>=I) || B.Position.ContainsNaN()) return false;
                Seen.Add(FName(ANSI_TO_TCHAR(B.Name)));
            }
            if(Seen.Num()!=Rig.Num()) return false;
            for(auto& V:Points)
            {
                if(V.Position.ContainsNaN() || V.Normal.ContainsNaN()) return false;
                float Sum=0;
                for(int32 I=0;I<4;++I)
                {
                    if(!FMath::IsWithinInclusive(V.Weight[I],0.f,1.f) || !Rig.IsValidIndex(V.Joint[I]) || V.UV[I].ContainsNaN()) return false;
                    Sum+=V.Weight[I];
                }
                if(!FMath::IsNearlyEqual(Sum,1.f,.001f)) return false;
            }
            for(auto& Part:Parts)
            {
                int32 Count;
                if(!Pull(&Part.Map,4) || !Pull(&Count,4) || !FMath::IsWithinInclusive(Count,1,450000) ||
                   Part.Map<0 || Part.Map>=Maps) return false;
                Part.Indices.SetNum(Count*3);
                if(!Pull(Part.Indices.GetData(),Part.Indices.Num()*4)) return false;
                for(int32 Id:Part.Indices) if(!Points.IsValidIndex(Id)) return false;
            }
            if(!FFileHelper::LoadFileToArray(Tags,*(StageDir()/(Who+TEXT(".detail"))))) return false;
            int32 Total=0;
            for(const auto& Part:Parts) Total+=Part.Indices.Num()/3;
            for(uint8 Tag:Tags) if(Tag>5) return false;
            return Cursor==Bin.Num() && Total==Tags.Num();
        }
    };

    static void AttachCaster(USkeletalMesh* Mesh,const FSource& Src)
    {
        UFlowPortraitCaster* Caster=NewObject<UFlowPortraitCaster>(Mesh);
        auto Pair=[](uint32 A,uint32 B){return A | (B<<16);};
        auto Weight=[](float W){return uint32(FMath::RoundToInt(W*65535.f));};
        for(const auto& B:Src.Rig) Caster->BindPositions.Add(B.Position);
        Caster->Vertices.Reserve(Src.Points.Num()*8);
        for(const auto& V:Src.Points)
        {
            uint32 Words[8]={};
            FMemory::Memcpy(Words,&V.Position,12);
            Words[3]=Pair(V.Joint[0],V.Joint[1]);
            Words[4]=Pair(V.Joint[2],V.Joint[3]);
            Words[5]=Pair(Weight(V.Weight[0]),Weight(V.Weight[1]));
            Words[6]=Pair(Weight(V.Weight[2]),Weight(V.Weight[3]));
            Caster->Vertices.Append(Words,8);
        }
        for(const auto& Part:Src.Parts)
            for(int32 Id:Part.Indices) Caster->Triangles.Add(uint32(Id));
        Mesh->AddAssetUserData(Caster);
    }

    static bool Build(const FString& Who)
    {
        FString Shader,Legacy;
        FSource Src;
        if(!Src.Open(Who) || !FFileHelper::LoadFileToString(Legacy,*(FPaths::ProjectDir()/TEXT("Art/DuetLegacy.hlsl"))) || !FFileHelper::LoadFileToString(Shader,*(FPaths::ProjectDir()/TEXT("Art/Duet.hlsl"))))
        {
            UE_LOG(LogTemp,Error,TEXT("CAST invalid or missing data for %s. Run Tools/Cast.py first."),*Who);
            return false;
        }
        Shader=TEXT("if (InkStage<16.5)\n{\n")+Legacy+TEXT("\n}\n")+Shader;
        UTexture2D* Field=FaceAtlas(Who);
        if(!Field) return false;
        TArray<UTexture2D*> Maps;
        for(int I=0;I<Src.Maps;++I)
        {
            const FString Key=Who+TEXT("_")+FString::FromInt(I);
            FImage Pixels;
            if(!FImageUtils::LoadImage(*(StageDir()/(Key+TEXT(".png"))),Pixels)) return false;
            auto* T=Begin<UTexture2D>(TEXT("T_")+Key);
            T->Source.Init(Pixels);
            T->SRGB=true;
            T->NeverStream=true;
            T->LODGroup=TEXTUREGROUP_Character;
            T->CompressionSettings=TC_Default;
            T->PostEditChange();
            Maps.Add(T);
            if(!Write(T)) return false;
        }
        TArray<FSkeletalMaterial> Materials;
        const TCHAR* Names[]={TEXT("Face"),TEXT("Hair"),TEXT("Dress"),TEXT("Skin"),TEXT("Trim"),TEXT("Pearl"),TEXT("Lining")};
        for(int32 I=0;I<Src.Parts.Num();++I)
        {
            UTexture2D* BaseColor=(I==6 && Who==TEXT("Astra") && Maps.IsValidIndex(2))?Maps[2]:nullptr;
            UMaterial* M=Outfit(TEXT("M_")+Who+TEXT("_")+Names[I],I,Maps[Src.Parts[I].Map],Field,BaseColor,Shader);
            if(!M) return false;
            FSkeletalMaterial& Slot=Materials.AddDefaulted_GetRef();
            Slot.MaterialSlotName=Slot.ImportedMaterialSlotName=Names[I];
            Slot.MaterialInterface=M;
            Slot.UVChannelData=FMeshUVChannelInfo(1.f);
        }
        USkeleton* Rig=Begin<USkeleton>(TEXT("Rig_")+Who);
        USkeletalMesh* Mesh=Begin<USkeletalMesh>(TEXT("SK_")+Who);
        FReferenceSkeleton Ref;
        {
            FReferenceSkeletonModifier Mod(Ref,nullptr);
            for(const auto& B:Src.Rig)
            {
                const FName Name(ANSI_TO_TCHAR(B.Name));
                FVector Offset(B.Position);
                if(B.Parent>=0) Offset-=FVector(Src.Rig[B.Parent].Position);
                Mod.Add(FMeshBoneInfo(Name,Name.ToString(),B.Parent),FTransform(Offset));
            }
        }
        Mesh->SetRefSkeleton(Ref);
        Mesh->SetSkeleton(Rig);
        Mesh->CalculateInvRefMatrices();
        if(!Rig->MergeAllBonesToBoneTree(Mesh)) return false;
        Mesh->SetMaterials(Materials);
        Mesh->SetHasVertexColors(true);
        AttachCaster(Mesh,Src);
        auto& Info=Mesh->AddLODInfo();
        Mesh->GetImportedModel()->LODModels.Add(new FSkeletalMeshLODModel());
        Info.BuildSettings.bRecomputeNormals=false;
        Info.BuildSettings.bRecomputeTangents=true;
        Info.BuildSettings.bUseFullPrecisionUVs=true;
        Info.BuildSettings.bRemoveDegenerates=true;
        Info.ReductionSettings.NumOfTrianglesPercentage=1;
        Info.ReductionSettings.NumOfVertPercentage=1;
        Info.ReductionSettings.BaseLOD=0;
        Info.ScreenSize=1.f;
        FMeshDescription* D=Mesh->CreateMeshDescription(0);
        if(!D) return false;
        FSkeletalMeshAttributes Attr(*D);
        Attr.Register();
        for(int32 I=0;I<Src.Rig.Num();++I)
        {
            FBoneID B=Attr.CreateBone();
            Attr.GetBoneNames().Set(B,Ref.GetBoneName(I));
            Attr.GetBonePoses().Set(B,Ref.GetRawRefBonePose()[I]);
            Attr.GetBoneParentIndices().Set(B,Ref.GetRawParentIndex(I));
        }
        TArray<FVertexID> Vertices;
        D->ReserveNewVertices(Src.Points.Num());
        auto Skin=Attr.GetVertexSkinWeights();
        auto Pos=Attr.GetVertexPositions();
        FBox Bounds(ForceInit);
        for(const auto& V:Src.Points)
        {
            FVertexID Id=D->CreateVertex();
            Vertices.Add(Id);
            Pos.Set(Id,V.Position);
            Bounds+=FVector(V.Position);
            TArray<UE::AnimationCore::FBoneWeight,TInlineAllocator<4>> Weights;
            for(int32 K=0;K<4;++K)
                if(V.Weight[K]>.00001f) Weights.Emplace(V.Joint[K],V.Weight[K]);
            Skin.Set(Id,MakeArrayView(Weights));
        }
        auto UV=Attr.GetVertexInstanceUVs();
        UV.SetNumChannels(4);
        auto Norm=Attr.GetVertexInstanceNormals();
        auto Flags=Attr.GetVertexInstanceColors();
        int32 Faces=0;
        for(int32 I=0;I<Src.Parts.Num();++I)
        {
            auto Group=D->CreatePolygonGroup();
            Attr.GetPolygonGroupMaterialSlotNames().Set(Group,Materials[I].ImportedMaterialSlotName);
            const TArray<int32>& Indices=Src.Parts[I].Indices;
            D->ReserveNewVertexInstances(Indices.Num());
            D->ReserveNewTriangles(Indices.Num()/3);
            for(int J=0;J<Indices.Num();J+=3)
            {
                FVertexInstanceID Corners[3];
                for(int K=0;K<3;++K)
                {
                    const int32 Index=Indices[J+K];
                    const auto& V=Src.Points[Index];
                    FVertexInstanceID VI=D->CreateVertexInstance(Vertices[Index]);
                    Norm.Set(VI,V.Normal.GetSafeNormal());
                    const uint8 Code=Src.Tags[Faces];
                    Flags.Set(VI,FVector4f((Code&1)?1:0,(Code&2)?1:0,(Code&4)?1:0,1));
                    for(int32 C=0;C<4;++C) UV.Set(VI,C,V.UV[C]);
                    Corners[K]=VI;
                }
                D->CreateTriangle(Group,MakeArrayView(Corners));
                ++Faces;
            }
        }
        Mesh->CommitMeshDescription(0);
        Mesh->SetImportedBounds(FBoxSphereBounds(Bounds));
        Mesh->CalculateExtendedBounds();
        Mesh->InvalidateDeriveDataCacheGUID();
        Rig->PostEditChange();
        Mesh->PostEditChange();
        FAssetCompilingManager::Get().FinishAllCompilation();
        if(!Write(Rig) || !Write(Mesh)) return false;
        UE_LOG(LogTemp,Display,TEXT("CAST_BUILT %s • %d joints • %d vertices • %d triangles • %d sections"),
            *Who,Src.Rig.Num(),Src.Points.Num(),Faces,Mesh->GetImportedModel()->LODModels[0].Sections.Num());
        return true;
    }
}

bool BuildLocalCast(const FString& Params)
{
    if(FParse::Param(*Params,TEXT("Ellen"))) return LocalCast::Build(TEXT("Ellen"));
    if(FParse::Param(*Params,TEXT("Astra"))) return LocalCast::Build(TEXT("Astra"));
    return LocalCast::Build(TEXT("Ellen")) && LocalCast::Build(TEXT("Astra"));
}
