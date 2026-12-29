#include "FlowCastCommandlet.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

bool BuildLocalCast(const FString& Params);

UFlowCastCommandlet::UFlowCastCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
    ShowErrorCount = true;
}

namespace MotionStudy
{
    static bool ExportClip(const FString& Path)
    {
        UAnimSequence* Src = LoadObject<UAnimSequence>(nullptr,*Path);
        if (!Src || !Src->GetSkeleton()) { UE_LOG(LogTemp,Error,TEXT("Missing source %s"),*Path); return false; }
        const FReferenceSkeleton& Skeleton = Src->GetSkeleton()->GetReferenceSkeleton();
        const int32 N = Skeleton.GetRawBoneNum();
        const double Duration = Src->GetPlayLength();
        TArray<FTransform> CS;
        CS.SetNum(N);
        FString Data = TEXT("frame,t,bone,parent,x,y,z,qx,qy,qz,qw\n");
        const int32 Samples = FMath::RoundToInt(Duration * 60);
        const FTransform Orient(FRotator(0,-90,0));
        for (int32 Frame=-1;Frame<=Samples;++Frame)
        {
            const double At = Frame*Duration/Samples;
            const FAnimExtractContext Sample(FMath::Max(At,0.));
            for (int32 Bone = 0;Bone<N;++Bone)
            {
                FTransform T=Skeleton.GetRawRefBonePose()[Bone];
                if(Frame>=0) Src->GetBoneTransform(T,FSkeletonPoseBoneIndex(Bone),Sample,true);
                const int32 Parent=Skeleton.GetRawParentIndex(Bone);
                CS[Bone]=T * (Parent==INDEX_NONE ? Orient : CS[Parent]);
                const FVector P=CS[Bone].GetLocation();
                const FQuat Q=CS[Bone].GetRotation();
                Data.Appendf(TEXT("%d,%.7f,%s,%d,%.6f,%.6f,%.6f,%.7f,%.7f,%.7f,%.7f\n"),Frame,At,*Skeleton.GetBoneName(Bone).ToString(),Parent,P.X,P.Y,P.Z,Q.X,Q.Y,Q.Z,Q.W);
            }
        }
        const FString Dir=FPaths::ProjectSavedDir()/TEXT("Motion");
        IFileManager::Get().MakeDirectory(*Dir,true);
        UE_LOG(LogTemp,Display,TEXT("CAST_SAMPLE %s %.6f sec bones=%d frames=%d"),*Src->GetName(),Duration,N,Samples);
        return FFileHelper::SaveStringToFile(Data,*(Dir/(Src->GetName()+TEXT(".csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }
}

int32 UFlowCastCommandlet::Main(const FString& Params)
{
    if(FParse::Param(*Params,TEXT("MeasureGait")))
    {
        const FString Base=TEXT("/Game/Characters/Mannequins/Anims/Unarmed/");
        bool bOk=true;
        for(const TCHAR* Clip:{TEXT("MM_Idle"),TEXT("Jog/MF_Unarmed_Jog_Fwd"),TEXT("Walk/MF_Unarmed_Walk_Fwd"),TEXT("Jog/MF_Unarmed_Jog_Fwd_Right")})
            bOk &= MotionStudy::ExportClip(Base+Clip);
        return bOk ? 0 : 1;
    }
    if(FParse::Param(*Params,TEXT("BuildCast"))) return BuildLocalCast(Params)? 0 : 1;
    return 1;
}
