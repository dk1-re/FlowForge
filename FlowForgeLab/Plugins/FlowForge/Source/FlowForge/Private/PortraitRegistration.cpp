#include "FlowPortrait.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "FlowPortraitCaster.h"
#include "PortraitInternal.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "StaticMeshResources.h"

namespace Portrait
{
    using FGeometryPtr=TSharedPtr<FCaster,ESPMode::ThreadSafe>;
    struct FOriginal
    {
        TWeakObjectPtr<UMeshComponent> Mesh;
        int32 ID=0;
        ERendererStencilMask Mask=ERendererStencilMask::ERSM_Default;
        bool bRender=false;
    };
    struct FBinding
    {
        TSharedPtr<const FCaster,ESPMode::ThreadSafe> Geometry;
        FFlowPortraitStyle Style;
        TArray<FOriginal> Parts;
        TWeakObjectPtr<UObject> Source;
        bool bCheckSource=false;

        void Restore()
        {
            for(const FOriginal& Old:Parts)
                if(auto* M=Old.Mesh.Get())
                {
                    M->SetCustomDepthStencilValue(Old.ID);
                    M->SetCustomDepthStencilWriteMask(Old.Mask);
                    M->SetRenderCustomDepth(Old.bRender);
                }
            *this=FBinding();
        }
        bool StillValid() const
        {
            for(const FOriginal& It:Parts) if(!It.Mesh.IsValid()) return false;
            if(!bCheckSource) return true;
            if(!Source.IsValid()) return false;
            if(auto* K=Cast<USkinnedMeshComponent>(Parts[0].Mesh.Get())) return K->GetSkinnedAsset()==Source.Get();
            if(auto* M=Cast<UStaticMeshComponent>(Parts[0].Mesh.Get())) return M->GetStaticMesh()==Source.Get();
            return false;
        }
    };

    static void PackPoint(FCaster& C,const FVector3f& V,const uint32* Bones,const uint32* Weights)
    {
        uint32 Words[8];
        FMemory::Memcpy(Words,&V,3*sizeof(float));
        Words[3]=Bones[0]|(Bones[1]<<16);
        Words[4]=Bones[2]|(Bones[3]<<16);
        Words[5]=Weights[0]|(Weights[1]<<16);
        Words[6]=Weights[2]|(Weights[3]<<16);
        Words[7]=0;
        C.Points.Append(Words,8);
    }
    static void RigidPoint(FCaster& C,const FVector3f& V,uint32 Joint)
    {
        uint32 Bones[]={Joint,0,0,0},Weights[]={65535,0,0,0};
        PackPoint(C,V,Bones,Weights);
    }

    // Validate the stream before it can be used as a GPU address. Every
    // positive influence includes its bind position in that bone's box.
    // Skinning with positive normalized weights stays inside the convex hull.
    static bool Validate(FCaster& C,int32 Joints)
    {
        if(Joints<=0 || Joints>65535 || C.Points.Num()<24 || C.Points.Num()%8 ||
            C.Indices.Num()<3 || C.Indices.Num()%3) return false;
        const uint32 Count=C.Points.Num()/8;
        for(const uint32 I:C.Indices) if(I>=Count) return false;
        C.Influence.Init(FBox3f(ForceInit),Joints);
        for(int32 Base=0;Base<C.Points.Num();Base+=8)
        {
            const uint32* Data=&C.Points[Base];
            FVector3f V;
            FMemory::Memcpy(&V,Data,3*sizeof(float));
            if(V.ContainsNaN()) return false;
            bool bWeighted=false;
            for(int32 K=0;K<4;++K)
            {
                const uint32 Joint=(Data[3+K/2]>>(16*(K%2)))&65535u;
                const uint32 W=(Data[5+K/2]>>(16*(K%2)))&65535u;
                if(Joint>=uint32(Joints)) return false;
                if(W) { C.Influence[Joint]+=V; bWeighted=true; }
            }
            if(!bWeighted) return false;
        }
        return true;
    }

    static bool LoadSkinned(USkinnedMeshComponent* Body,USkeletalMesh* Asset,FCaster& C)
    {
        const int32 Joints=Body->GetNumBones();
        if(auto* Data=Cast<UFlowPortraitCaster>(Asset->GetAssetUserDataOfClass(UFlowPortraitCaster::StaticClass())))
        {
            if(Data->BindPositions.Num()!=Joints) return false;
            C.Points=Data->Vertices;
            C.Indices=Data->Triangles;
            C.Bind=Data->BindPositions;
            return Validate(C,Joints);
        }
        // Generic LOD 0 import. Do this once, never lock a GPU resource or
        // require an editor-only mesh description in a cooked application.
        auto* RD=Asset->GetResourceForRendering();
        if(!RD || RD->LODRenderData.IsEmpty() || Asset->GetRefBasesInvMatrix().Num()!=Joints) return false;
        const auto& LOD=RD->LODRenderData[0];
        const auto& Positions=LOD.StaticVertexBuffers.PositionVertexBuffer;
        const auto* Skin=LOD.GetSkinWeightVertexBuffer();
        const auto* Index=LOD.MultiSizeIndexContainer.GetIndexBuffer();
        if(!Positions.GetAllowCPUAccess() || !Positions.GetVertexData() || !Index || !Index->GetNeedsCPUAccess() ||
            !Skin || !Skin->GetNeedsCPUAccess() || Skin->GetNumVertices()!=Positions.GetNumVertices()) return false;
        C.InverseRef=Asset->GetRefBasesInvMatrix();
        LOD.MultiSizeIndexContainer.GetIndexBuffer(C.Indices);
        C.Points.Reserve(Positions.GetNumVertices()*8);
        for(const auto& Section:LOD.RenderSections)
        {
            if(Section.BaseVertexIndex!=uint32(C.Points.Num()/8) ||
                Section.BaseVertexIndex+uint32(Section.NumVertices)>Positions.GetNumVertices()) return false;
            for(uint32 I=Section.BaseVertexIndex;I<Section.BaseVertexIndex+uint32(Section.NumVertices);++I)
            {
                uint32 Bones[4]={},Weights[4]={},Offset=0,Count=0;
                Skin->GetVertexInfluenceOffsetCount(I,Offset,Count);
                for(uint32 K=0;K<Count;++K)
                {
                    uint32 W=Skin->GetBoneWeight(I,K);
                    if(!W) continue;
                    const uint32 Local=Skin->GetBoneIndex(I,K);
                    if(!Section.BoneMap.IsValidIndex(Local)) return false;
                    uint32 B=Section.BoneMap[Local];
                    for(int32 J=0;J<4;++J)
                        if(W>Weights[J]) { Swap(W,Weights[J]); Swap(B,Bones[J]); }
                }
                // The compute shader renormalizes the retained four weights.
                PackPoint(C,Positions.VertexPosition(I),Bones,Weights);
            }
        }
        return Validate(C,Joints);
    }

    static bool LoadStatic(UStaticMesh* Asset,FCaster& C)
    {
        auto* RD=Asset->GetRenderData();
        if(!RD || RD->LODResources.IsEmpty()) return false;
        const auto& LOD=RD->LODResources[0];
        const auto& Positions=LOD.VertexBuffers.PositionVertexBuffer;
        if(!Positions.GetAllowCPUAccess() || !Positions.GetVertexData() || !LOD.IndexBuffer.GetAllowCPUAccess()) return false;
        LOD.IndexBuffer.GetCopy(C.Indices);
        C.Points.Reserve(Positions.GetNumVertices()*8);
        for(uint32 I=0;I<Positions.GetNumVertices();++I) RigidPoint(C,Positions.VertexPosition(I),0);
        C.bRigid=true;
        return Validate(C,1);
    }

    static void Palette(FPose& P,int32 J,const FMatrix& M)
    {
        for(int32 K=0;K<3;++K)
            P.Rows[3*J+K]=FVector4f(float(M.M[0][K]),float(M.M[1][K]),float(M.M[2][K]),float(M.M[3][K]));
    }

    static bool Gather(const FBinding& B,FPose& P)
    {
        const auto& C=*B.Geometry;
        if(C.bRigid)
        {
            P.Rows.SetNumUninitialized(B.Parts.Num()*3);
            for(int32 J=0;J<B.Parts.Num();++J)
            {
                const auto* Part=B.Parts[J].Mesh.Get();
                if(!Part->IsVisible() || !Part->IsRegistered() || Part->bHiddenInGame) return false;
                Palette(P,J,Part->GetComponentTransform().ToMatrixWithScale());
            }
        }
        else
        {
            const auto* Body=CastChecked<USkinnedMeshComponent>(B.Parts[0].Mesh.Get());
            const auto& CS=Body->GetComponentSpaceTransforms();
            if(CS.Num()!=C.Influence.Num()) return false;
            const auto& LocalToWorld=Body->GetComponentTransform();
            P.Rows.SetNumUninitialized(CS.Num()*3);
            for(int32 J=0;J<CS.Num();++J)
            {
                FTransform Bone=CS[J]*LocalToWorld;
                if(C.InverseRef.IsEmpty())
                {
                    Bone.SetTranslation(Bone.TransformPosition(-FVector(C.Bind[J])));
                    Palette(P,J,Bone.ToMatrixWithScale());
                }
                else Palette(P,J,FMatrix(C.InverseRef[J])*Bone.ToMatrixWithScale());
            }
        }
        P.Mesh=B.Geometry;
        return true;
    }

    static FLamp BakeLamp(const FFlowLamp& Input)
    {
        FLamp Out;
        const float Angle=FMath::Clamp(Input.OuterDegrees,3.f,78.f);
        const float Outer=FMath::DegreesToRadians(Angle);
        const float Inner=FMath::DegreesToRadians(FMath::Clamp(Input.InnerDegrees,0.f,Angle-.25f));
        const FVector3f Z=FVector3f(Input.Direction.GetSafeNormal(1.e-6,-FVector::UpVector));
        const FVector3f Seed=FMath::Abs(Z.Z)>.99f?FVector3f(0,1,0):FVector3f(0,0,1);
        const FVector3f X=(Seed^Z).GetSafeNormal();
        Out.Position=FVector4f(FVector3f(Input.Position),FMath::Clamp(Input.Range,12.f,8192.f));
        Out.Forward=FVector4f(Z,FMath::Cos(Outer));
        Out.Right=FVector4f(X,1.f/FMath::Tan(Outer));
        Out.Up=FVector4f(Z^X,1.f/(FMath::Cos(Inner)-Out.Forward.W));
        const FLinearColor Power=Input.Radiance.GetClamped(0.f,128.f);
        Out.Flux=FVector4f(Power.R,Power.G,Power.B,FMath::Clamp(Input.Importance,0.f,10.f));
        Out.bCasts=Input.bShadows;
        return Out;
    }

    // Every skinned vertex is a convex combination of transformed bind
    // vertices. The union AABB of all influencing joints therefore covers
    // the final blend. A missing bound must retain all lights.
    static void ChooseLamps(FPose& Subject,const FLighting& Lights,bool bCull)
    {
        if(!Subject.Active()) return;
        Subject.CandidateMask=Lights.EnabledMask;
        FBox3f Bounds(ForceInit);
        const auto& Boxes=Subject.Mesh->Influence;
        if(Boxes.Num()*3!=Subject.Rows.Num()) return;
        for(int32 I=0;I<Boxes.Num();++I)
        {
            if(!Boxes[I].IsValid) continue;
            FVector3f Min,Max;
            const FVector3f E=Boxes[I].GetExtent(),C=Boxes[I].GetCenter();
            for(int32 K=0;K<3;++K)
            {
                const auto& R=Subject.Rows[I*3+K];
                const float M=R.X*C.X+R.Y*C.Y+R.Z*C.Z+R.W;
                const float S=FMath::Abs(R.X)*E.X+FMath::Abs(R.Y)*E.Y+FMath::Abs(R.Z)*E.Z;
                Min[K]=M-S; Max[K]=M+S;
            }
            Bounds+=Min; Bounds+=Max;
        }
        if(!Bounds.IsValid) return;
        Subject.BoundingBall=FVector4f(Bounds.GetCenter(),Bounds.GetExtent().Size()+Subject.Pad+1.f);
        if(bCull)
            for(int32 J=0;J<Lights.Lamps.Num();++J)
                if(!Lights.Lamps[J].Hits(Subject.BoundingBall)) Subject.CandidateMask&=~(1u<<J);
    }

    // Keep only nearby upstream obstacles intersecting the extruded
    // bounding sphere. Store heights relative to the registered floor.
    static int32 SelectSolids(const UFlowPortraitComponent& Manager,FPose& P,const FVector& Sun,float Span)
    {
        const FVector2D H(Sun.X,Sun.Y);
        const double Rho=H.Size();
        const FVector2D D=Rho>.00001?H/Rho:FVector2D(1,0);
        const FVector2D Center(P.Origin.X,P.Origin.Y);
        double Score[MaxSolids]={};
        int32 Count=0;
        for(const auto& O:Manager.Occluders)
        {
            const bool bRound=O.Shape==EFlowForgeShape::Cylinder;
            const double Radius=bRound?O.HalfSize.X:O.HalfSize.Size();
            if(O.Height<=0 || O.HalfSize.X<=0 || (!bRound && O.HalfSize.Y<=0)) continue;
            const FVector2D Delta=O.Center-Center;
            const double Range=Radius+Span+25.;
            const double T=Delta|D;
            const double Near=FMath::Max(0.,T-Range);
            if(T < -Range || FMath::Abs(Delta^D)>Range ||
                (Rho<=.00001 && Delta.Size()>Range) ||
                (P.Origin.Z-Manager.FloorZ-Span-25.-O.Height)*Rho+Near*Sun.Z>0.) continue;
            const double Order=FMath::Max(0.,T-Radius);
            int32 J=0;
            while(J<Count && Score[J]<=Order) ++J;
            if(J>=MaxSolids) continue;
            Count=FMath::Min(Count+1,MaxSolids);
            for(int32 K=Count-1;K>J;--K)
            {
                Score[K]=Score[K-1];
                P.Foot[K]=P.Foot[K-1];
                P.Cap[K]=P.Cap[K-1];
            }
            Score[J]=Order;
            P.Foot[J]=FVector4f(O.Center.X,O.Center.Y,bRound?O.HalfSize.X:-O.HalfSize.X,0);
            P.Cap[J]=FVector4f(O.HalfSize.Y,O.Height,FMath::DegreesToRadians(O.Yaw),0);
        }
        return Count;
    }

    static void UpdateMaterials(UMeshComponent* M,const FFlowPortraitStyle& S,const FPose& P,
        const FPacket& Frame,UTextureRenderTarget2D* Atlas,UTextureRenderTarget2D* Table,const FVector& Sun,const FLinearColor& Radiance,const FVector& Eye,const FVector& Up)
    {
        static const FName Feet[]={TEXT("InkZone0"),TEXT("InkZone1"),TEXT("InkZone2"),TEXT("InkZone3"),TEXT("InkZone4"),TEXT("InkZone5")};
        static const FName Caps[]={TEXT("InkTop0"),TEXT("InkTop1"),TEXT("InkTop2"),TEXT("InkTop3"),TEXT("InkTop4"),TEXT("InkTop5")};
        for(int32 I=0;I<M->GetNumMaterials();++I)
        {
            auto* MID=Cast<UMaterialInstanceDynamic>(M->GetMaterial(I));
            if(!MID) continue;
            if(!S.DirectionParameter.IsNone()) MID->SetVectorParameterValue(S.DirectionParameter,FLinearColor(Sun));
            if(!S.EnergyParameter.IsNone()) MID->SetVectorParameterValue(S.EnergyParameter,Radiance);
            MID->SetScalarParameterValue(TEXT("InkStage"),float(Frame.Stage));
            if(I==S.EyeSlot && !S.EyeParameter.IsNone()) MID->SetVectorParameterValue(S.EyeParameter,FLinearColor(Eye));
            if(I==S.HeadSlot && !S.HeadParameter.IsNone()) MID->SetVectorParameterValue(S.HeadParameter,FLinearColor(Up));
            if(!S.bSolarMaterial) continue;
            const auto& Light=Frame.Lights;
            // Clear the enable scalar even when the optional maps no longer exist.
            MID->SetVectorParameterValue(TEXT("FFPlate"),FLinearColor(Light.Plate.X,Light.Plate.Y,Light.Plate.Z));
            MID->SetVectorParameterValue(TEXT("FFEmit"),FLinearColor(
                Light.bOnPeople?float(P.CandidateMask):0.f,Light.Night,Light.Plate.Z));
            if(Light.Header) MID->SetTextureParameterValue(TEXT("FFTable"),Table);
            if(Light.Enabled())
            {
                MID->SetVectorParameterValue(TEXT("FFAim"),FLinearColor(Light.Center.X,Light.Center.Y,Light.Center.Z));
                MID->SetTextureParameterValue(TEXT("FFAtlas"),Atlas);
            }
            MID->SetVectorParameterValue(TEXT("InkDomain"),FLinearColor(P.Params.Y,Frame.Softness,Frame.FloorZ));
            for(int32 J=0;J<int32(P.Params.Y);++J)
            {
                const auto& A=P.Foot[J]; const auto& B=P.Cap[J];
                MID->SetVectorParameterValue(Feet[J],FLinearColor(A.X,A.Y,A.Z));
                MID->SetVectorParameterValue(Caps[J],FLinearColor(B.X,B.Y,B.Z));
            }
        }
    }
}

struct FFlowPortraitRuntime
{
    struct FEntry
    {
        TWeakObjectPtr<UMeshComponent> Owner;
        Portrait::FBlock Block;
    };
    TMap<int32,FEntry> Blocks;
    Portrait::FBinding Bindings[Portrait::Capacity];
    TSharedPtr<Portrait::FGauge,ESPMode::ThreadSafe> Gauge=MakeShared<Portrait::FGauge,ESPMode::ThreadSafe>();
    TSharedPtr<Portrait::ISink> Sink;
    uint32 Revision=1,FrameNumber=0;
    bool bLive=false;

    Portrait::FBinding* Find(int32 ID)
    {
        if(ID<1 || ID>255) return nullptr;
        for(auto& B:Bindings) if(B.Geometry && B.Style.Stencil==ID) return &B;
        return nullptr;
    }
    int32 Install(const FFlowPortraitStyle& Style,const Portrait::FGeometryPtr& Geometry,
        const TArray<UMeshComponent*>& Meshes,UObject* Asset=nullptr)
    {
        int32 ID=Style.Stencil;
        if(ID==0) { ID=1; while(ID<=255 && Find(ID)) ++ID; }
        if(ID<1 || ID>255 || Find(ID) || Meshes.IsEmpty()) return 0;
        Portrait::FBinding* Free=nullptr;
        for(auto& Existing:Bindings)
        {
            if(!Existing.Geometry && !Free) Free=&Existing;
            for(const auto& Old:Existing.Parts) if(Meshes.Contains(Old.Mesh.Get())) return 0;
        }
        if(!Free) return 0;
        Free->Geometry=Geometry;
        Free->Source=Asset;
        Free->bCheckSource=Asset!=nullptr;
        Free->Style=Style;
        Free->Style.Stencil=ID;
        for(auto* M:Meshes)
        {
            auto& Old=Free->Parts.AddDefaulted_GetRef();
            Old.Mesh=M;
            Old.ID=M->CustomDepthStencilValue;
            Old.Mask=M->CustomDepthStencilWriteMask;
            Old.bRender=M->bRenderCustomDepth;
            M->SetCustomDepthStencilValue(ID);
            M->SetCustomDepthStencilWriteMask(ERendererStencilMask::ERSM_Default);
            M->SetRenderCustomDepth(true);
        }
        ++Revision;
        UE_LOG(LogTemp,Display,TEXT("PORTRAIT register id=%d parts=%d joints=%d vertices=%d tris=%d"),
            ID,Meshes.Num(),Geometry->Influence.Num(),Geometry->Points.Num()/8,Geometry->Indices.Num()/3);
        return ID;
    }
    void Stop()
    {
        if(bLive && Sink) Sink->Send(Portrait::FPacket());
        bLive=false;
    }
};

UFlowPortraitComponent::UFlowPortraitComponent()
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.TickGroup=TG_PostUpdateWork;
}

int32 UFlowPortraitComponent::AddSubject(UMeshComponent* Mesh,const FFlowPortraitStyle& Style)
{
    check(IsInGameThread());
    if(!IsValid(Mesh) || Mesh->GetWorld()!=GetWorld()) return 0;
    auto C=MakeShared<Portrait::FCaster,ESPMode::ThreadSafe>();
    UObject* Source=nullptr;
    if(auto* Body=Cast<USkinnedMeshComponent>(Mesh))
    {
        auto* Asset=Cast<USkeletalMesh>(Body->GetSkinnedAsset());
        if(Asset && Portrait::LoadSkinned(Body,Asset,*C)) Source=Asset;
    }
    else if(auto* Static=Cast<UStaticMeshComponent>(Mesh))
    {
        UStaticMesh* Asset=Static->GetStaticMesh();
        if(Asset && Portrait::LoadStatic(Asset,*C)) Source=Asset;
    }
    if(!Source)
    {
        UE_LOG(LogTemp,Warning,TEXT("PORTRAIT %s needs valid baked caster data or CPU-readable LOD 0"),*Mesh->GetName());
        return 0;
    }
    if(!Data) Data=MakeShared<FFlowPortraitRuntime>();
    return Data->Install(Style,C,{Mesh},Source);
}

int32 UFlowPortraitComponent::AddRigidParts(const TArray<FFlowPortraitPart>& Parts,const FFlowPortraitStyle& Style)
{
    check(IsInGameThread());
    if(Parts.IsEmpty() || Parts.Num()>65535) return 0;
    TArray<UMeshComponent*> Meshes;
    auto C=MakeShared<Portrait::FCaster,ESPMode::ThreadSafe>();
    C->bRigid=true;
    for(const auto& Part:Parts)
    {
        if(!IsValid(Part.Mesh) || Part.Mesh->GetWorld()!=GetWorld() || Meshes.Contains(Part.Mesh.Get()) ||
            Part.Positions.Num()<3 || Part.Indices.Num()<3 || Part.Indices.Num()%3) return 0;
        const int32 Joint=Meshes.Add(Part.Mesh.Get());
        const uint32 Base=C->Points.Num()/8;
        for(const auto& V:Part.Positions) Portrait::RigidPoint(*C,FVector3f(V),Joint);
        for(int32 I:Part.Indices)
        {
            if(!Part.Positions.IsValidIndex(I)) return 0;
            C->Indices.Add(Base+uint32(I));
        }
    }
    if(!Portrait::Validate(*C,Parts.Num())) return 0;
    if(!Data) Data=MakeShared<FFlowPortraitRuntime>();
    return Data->Install(Style,C,Meshes);
}

bool UFlowPortraitComponent::RemoveSubject(int32 Stencil)
{
    if(!Data) return false;
    auto* B=Data->Find(Stencil);
    if(!B) return false;
    B->Restore();
    CutHistory();
    if(!SubjectCount()) Data->Stop();
    return true;
}

bool UFlowPortraitComponent::SetSubjectStyle(int32 Stencil,const FFlowPortraitStyle& Style)
{
    if(!Data) return false;
    auto* B=Data->Find(Stencil);
    if(!B || (Style.Stencil && Style.Stencil!=Stencil)) return false;
    B->Style=Style;
    B->Style.Stencil=Stencil;
    CutHistory();
    return true;
}

void UFlowPortraitComponent::ClearSubjects()
{
    if(!Data) return;
    Data->Stop();
    for(auto& B:Data->Bindings) B.Restore();
    CutHistory();
}

void UFlowPortraitComponent::CutHistory()
{
    if(Data) ++Data->Revision;
}

int32 UFlowPortraitComponent::SubjectCount() const
{
    int32 Count=0;
    if(Data) for(const auto& B:Data->Bindings) if(B.Geometry) ++Count;
    return Count;
}

bool UFlowPortraitComponent::SetOccluder(int32 Handle,const FFlowPortraitPart& Part,bool CastKey,bool CastSpots)
{
    check(IsInGameThread());
    if(!IsValid(Part.Mesh) || Part.Mesh->GetWorld()!=GetWorld() || (!CastKey && !CastSpots) ||
        Part.Indices.IsEmpty() || Part.Indices.Num()%3 || Part.Positions.Num()<3) return false;
    if(!Data) Data=MakeShared<FFlowPortraitRuntime>();
    for(const auto& Other:Data->Blocks)
        if(Other.Key!=Handle && Other.Value.Owner.Get()==Part.Mesh.Get()) return false;
    auto Shape=MakeShared<Portrait::FFixedMesh,ESPMode::ThreadSafe>();
    Shape->Vertices.Reserve(Part.Positions.Num());
    for(const FVector& P:Part.Positions)
    {
        if(P.ContainsNaN()) return false;
        Shape->Vertices.Emplace(FVector3f(P),1.f);
    }
    Shape->Indices.Reserve(Part.Indices.Num());
    for(int32 I:Part.Indices)
    {
        if(!Part.Positions.IsValidIndex(I)) return false;
        Shape->Indices.Add(uint32(I));
    }
    auto& Entry=Data->Blocks.FindOrAdd(Handle);
    Entry.Owner=Part.Mesh;
    Entry.Block.Source=MoveTemp(Shape);
    Entry.Block.bKey=CastKey;
    Entry.Block.bSpots=CastSpots;
    return true;
}

void UFlowPortraitComponent::RemoveOccluder(int32 Handle) { if(Data) Data->Blocks.Remove(Handle); }
void UFlowPortraitComponent::ClearOccluders() { if(Data) Data->Blocks.Reset(); }

static UTextureRenderTarget2D* FlowLightTarget(UObject* Owner,UTextureRenderTarget2D* Old,FIntPoint Extent,EPixelFormat Format)
{
    if(Old && Old->SizeX==Extent.X && Old->SizeY==Extent.Y && Old->GetFormat()==Format) return Old;
    auto* Map=NewObject<UTextureRenderTarget2D>(Owner,NAME_None,RF_Transient);
    Map->ClearColor=FLinearColor::Transparent;
    Map->Filter=TF_Nearest;
    Map->AddressX=TA_Clamp; Map->AddressY=TA_Clamp;
    Map->InitCustomFormat(Extent.X,Extent.Y,Format,true);
    Map->UpdateResourceImmediate(true);
    return Map;
}

void UFlowPortraitComponent::Submit()
{
    check(IsInGameThread());
    if(!Data) return;
    if(!bEnabled || !IsRegistered() || !GetWorld()) { Data->Stop(); return; }
    FVector Sun=FallbackSunDirection.GetSafeNormal(1.e-6,FVector::UpVector);
    FLinearColor Energy=FallbackRadiance;
    if(IsValid(KeyLight))
    {
        Sun=-KeyLight->GetActorForwardVector();
        if(const auto* Beam=Cast<UDirectionalLightComponent>(KeyLight->GetLightComponent()))
            Energy=Beam->GetLightColor()*FMath::Max(0.f,Beam->Intensity*.2f);
    }
    Portrait::FPacket Frame;
    Frame.ProbeFile=ProbeFile;
    Frame.L=FVector3f(Sun);
    Frame.Strength=FMath::Max3(Energy.R,Energy.G,Energy.B);
    Frame.Stage=FMath::Clamp(Stage,16,30);
    Frame.Quality=FMath::Clamp(Quality,0,3);
    Frame.Debug=FMath::Clamp(DebugMode,0,10);
    Frame.Crop=Stage>=21?FMath::Clamp(CropMode,0,2):0;
    Frame.bIndexed=bIndexed && Stage>=21;
    Frame.bCache=bCacheDepth && Stage>=21;
    Frame.bMutual=bCastAcross && Stage>=22;
    Frame.bVariable=bVariableFilter;
    Frame.bProfile=bProfile;
    Frame.Weight=FMath::Clamp(HistoryWeight,0.f,.96f);
    Frame.Study=Stage>=23?FMath::Clamp(HistoryMode,0,7):0;
    Frame.Softness=FMath::Clamp(Softness,0.f,3.f);
    Frame.FloorZ=FloorZ;
    auto& Rig=Frame.Lights;
    const bool bKey=Stage>=27 && bLocalKey && bEnvironment && Sun.Z>.001;
    Rig.Serial=Data->FrameNumber++;
    Rig.Step=LightingStep;
    Rig.Audit=AuditFile;
    Rig.Policy=Stage>=30?FMath::Clamp(ShadowPolicy,0,3):0;
    Rig.Limit=FMath::Clamp(ShadowLimit,1,Portrait::MaxLamps);
    Rig.Hysteresis=FMath::Clamp(ShadowHysteresis,0.f,1.f);
    Rig.Lists=Stage>=29?FMath::Clamp(LampLists,0,5):0;
    Rig.Medium=Stage>=29?FMath::Clamp(LampMedium,0,4):0;
    Rig.MaxList=FMath::Clamp(ListCapacity,1,Portrait::MaxLamps);
    Rig.Night=Stage>=28 ? FMath::Clamp(NightBlend,0.f,1.f) : 0.f;
    Rig.bOnFog=bLitFog; Rig.bOnGround=bLitGround; Rig.bOnPeople=bLitPeople;
    const int32 Count=Stage>=28?FMath::Min(Lamps.Num(),Portrait::MaxLamps):0;
    if(Count>0)
    {
        for(int32 J=0;J<Count;++J)
        {
            auto L=Portrait::BakeLamp(Lamps[J]);
            if(FMath::Max3(L.Flux.X,L.Flux.Y,L.Flux.Z)>0.f) Rig.EnabledMask|=1u<<J;
            Rig.Lamps.Add(L);
        }
        // The fixed sunset rig stays completely dark during setup. Submit the
        // four-light projection, list and surface passes with zero flux.
        // Avoid the local medium path while priming. Its cached sun visibility
        // changes the fog even when all four spotlights are completely dark.
        if(Rig.Step>=0 && Rig.Step<=1 && Rig.Night==0.f && Rig.EnabledMask==0 && Count==4 &&
           Frame.Stage==30 && Rig.Policy==0 && Rig.Medium==3 && Rig.Lists==4)
        {
            int32 ExcludeInt=0; float ExcludeFloat=0.f;
            const TCHAR* Cmd=FCommandLine::Get();
            if(FParse::Param(Cmd,TEXT("ForgePrelight")) &&
               (FParse::Param(Cmd,TEXT("DuskDemo")) || FParse::Param(Cmd,TEXT("Sunset"))) &&
               !FParse::Param(Cmd,TEXT("LampNoShadow")) &&
               !FParse::Value(Cmd,TEXT("LampMask="),ExcludeInt) &&
               !FParse::Value(Cmd,TEXT("LampOff="),ExcludeInt) &&
               !FParse::Value(Cmd,TEXT("LampPower="),ExcludeFloat))
            {
                Rig.EnabledMask=(1u<<Count)-1;
                Rig.bPrimeFog=Rig.bOnFog;
                Rig.bOnFog=false;
                UE_LOG(LogTemp,Display,TEXT("FF_PRIME step=%d serial=%u mask=%u flux=0"),
                    Rig.Step,uint32(Rig.Serial),Rig.EnabledMask);
            }
        }
        Rig.Columns=FMath::Min(4,Count);
        Rig.Tile=FMath::Clamp(SpotSize,128,1024);
        LightTable=FlowLightTarget(this,LightTable,FIntPoint(Portrait::LampWidth,Portrait::MaxLamps),PF_A32B32G32R32F);
        Rig.Header=LightTable->GameThread_GetRenderTargetResource();
    }
    if(bKey || Count>0)
    {
        bool bHasKey=false;
        for(const auto& Item:Data->Blocks)
        {
            auto* Owner=Item.Value.Owner.Get();
            const auto& Block=Item.Value.Block;
            if(((!Block.bKey || !bKey) && (!Count || !Block.bSpots)) || !Owner || !Owner->IsRegistered() || !Owner->IsVisible() || Owner->bHiddenInGame ||
                (Owner->GetOwner() && Owner->GetOwner()->IsHidden())) continue;
            auto Copy=Block;
            Copy.bKey=Copy.bKey && bKey;
            bHasKey|=Copy.bKey;
            Copy.LocalToWorld=FMatrix44f(Owner->GetComponentTransform().ToMatrixWithScale());
            Rig.Geometry.Add(MoveTemp(Copy));
        }
        if(bHasKey || Count>0)
        {
            const int32 Size=bHasKey?(bHighResolutionKey?1024:512):0;
            const int32 Rows=Count?FMath::DivideAndRoundUp(Count,Rig.Columns):0;
            const FIntPoint Extent(FMath::Max(Size,Rig.Columns*Rig.Tile),Size+Rows*Rig.Tile);
            LightAtlas=FlowLightTarget(this,LightAtlas,Extent,PF_R32_FLOAT);
            Rig.Atlas=LightAtlas->GameThread_GetRenderTargetResource();
            Rig.Center=FVector3f(KeyCenter);
            Rig.Plate=FVector3f(float(Size),FMath::Clamp(KeyHalfWidth,64.f,3000.f),float(LightingDebug));
            Rig.Dump=LightProbeFile;
        }
    }
    for(int32 I=0;I<Portrait::Capacity;++I)
    {
        auto& B=Data->Bindings[I];
        if(!B.Geometry) continue;
        if(!B.StillValid()) { B.Restore(); CutHistory(); continue; }
        auto* Primary=B.Parts[0].Mesh.Get();
        if(!Primary->IsRegistered() || !Primary->IsVisible() || Primary->bHiddenInGame ||
            (Primary->GetOwner() && Primary->GetOwner()->IsHidden())) continue;
        const auto& S=B.Style;
        auto& P=Frame.Pose[I];
        const FVector Center=Primary->GetComponentLocation()+S.AnchorOffset;
        const float Span=FMath::Clamp(S.HalfSpan,8.f,1200.f);
        P.Origin=FVector4f(FVector3f(Center),1.f/Span);
        const bool bEyes=!S.LeftEye.IsNone() && !S.RightEye.IsNone() &&
            Primary->DoesSocketExist(S.LeftEye) && Primary->DoesSocketExist(S.RightEye);
        const FVector Eyes=bEyes?(Primary->GetSocketLocation(S.LeftEye)+Primary->GetSocketLocation(S.RightEye))*.5:
            Center+FVector(0,0,Span+100.);
        const FVector Up=(!S.HeadBone.IsNone() && Primary->DoesSocketExist(S.HeadBone))?
            Primary->GetSocketTransform(S.HeadBone).GetUnitAxis(EAxis::Z):FVector::UpVector;
        P.EyeId=FVector4f(FVector3f(Eyes),S.Stencil);
        P.Line=FVector4f(S.LineColor.R,S.LineColor.G,S.LineColor.B,FMath::Clamp(S.LineWeight,0.f,2.f));
        P.bCastSpots=S.bCastSpotShadows;
        P.Pad=FMath::Clamp(S.ExtraBounds,0.f,100.f);
        const int32 N=Stage>=22 && bEnvironment && S.bReceiveEnvironment && Sun.Z>0.?
            Portrait::SelectSolids(*this,P,Sun,Span):0;
        P.Params=FVector4f(FMath::Clamp(S.ShadowWeight,0.f,2.f),N,S.bDriveMaterial && S.bSolarMaterial?0.f:1.f,
            FMath::Max(320.f,Span*2.6f));
        const bool bReady=Stage>=20 && Portrait::Gather(B,P);
        if(bReady && Rig.EnabledMask) Portrait::ChooseLamps(P,Rig,bActorCulling);
        if(S.bDriveMaterial)
            for(const auto& Part:B.Parts)
                Portrait::UpdateMaterials(Part.Mesh.Get(),S,P,Frame,LightAtlas,LightTable,Sun,Energy,Eyes,Up);
        if(!bReady) P=Portrait::FPose();
    }
    if(!Frame.IsActive() && !Frame.Lights.Enabled()) { Data->Stop(); return; }
    Frame.Revision=Data->Revision;
    if(!Data->Sink) Data->Sink=Portrait::CreateSink(GetWorld(),Data->Gauge);
    Data->bLive=true;
    Data->Sink->Send(MoveTemp(Frame));
}

void UFlowPortraitComponent::Enable() { bEnabled=true; CutHistory(); Submit(); }
void UFlowPortraitComponent::Disable() { bEnabled=false; if(Data) Data->Stop(); }
void UFlowPortraitComponent::TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* Tick)
{
    Super::TickComponent(DeltaTime,TickType,Tick);
    if(bAutomaticSubmit) Submit();
}
void UFlowPortraitComponent::Release() { ClearSubjects(); Data.Reset(); LightAtlas=nullptr; LightTable=nullptr; }
void UFlowPortraitComponent::EndPlay(const EEndPlayReason::Type Reason) { Release(); Super::EndPlay(Reason); }
void UFlowPortraitComponent::OnUnregister() { Release(); Super::OnUnregister(); }

FFlowPortraitCounter UFlowPortraitComponent::GetPortraitStats() const
{
    FFlowPortraitCounter Out;
    if(!Data || !Data->bLive) return Out;
    auto& G=*Data->Gauge;
    for(int32 Try=0;Try<3;++Try)
    {
        const uint32 Seq=G.Sequence.Load();
        if(Seq&1u) continue;
        Out.SkinMS.Reset(); Out.RasterMS.Reset();
        for(int32 I=0;I<Portrait::Capacity;++I)
        {
            Out.SkinMS.Add(G.Micros[2*I].Load()*.001f);
            Out.RasterMS.Add(G.Micros[2*I+1].Load()*.001f);
        }
        Out.FilterMS=G.Micros[8].Load()*.001f;
        Out.CompositeMS=G.Micros[9].Load()*.001f;
        Out.ScreenFraction=float(G.Pixels.Load())/FMath::Max(1u,G.Area.Load());
        Out.Rectangles=G.Rects.Load();
        Out.SampleCount=int32(Seq/2);
        const uint32 S=G.Stamp.Load();
        if(S&1u) continue;
        Out.KeyMS=.001f*G.KeyUS.Load();
        Out.SpotShadowMS=.001f*G.ProjectUS.Load();
        Out.ListMS=.001f*G.ListUS.Load();
        Out.DirectMS=.001f*G.DirectUS.Load();
        Out.ActiveLights=G.Active.Load();
        Out.AnimatedUpdates=G.Full.Load();
        Out.ApproximateLights=G.Low.Load();
        Out.ReusedLights=G.Reuse.Load();
        Out.DrawnLights=G.Draw.Load();
        Out.ListMode=G.ListMode.Load();
        if(G.Stamp.Load()!=S) continue;
        if(G.Sequence.Load()==Seq) return Out;
    }
    return FFlowPortraitCounter();
}
