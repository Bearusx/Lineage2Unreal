#include "L2ClipsCommandlet.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Engine/SkeletalMesh.h"
#include "UObject/SavePackage.h"
#include "AssetRegistry/AssetRegistryModule.h"

UL2ClipsCommandlet::UL2ClipsCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UL2ClipsCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    const FString Root = FPaths::ProjectSavedDir() / TEXT("Players");
    TArray<FString> Rows;
    if (!FFileHelper::LoadFileToStringArray(Rows, *(Root / TEXT("clips.tsv"))))
        return 1;
    TArray<uint8> Bytes;
    TArray<FString> Bones;
    FString Current;
    USkeletalMesh* Mesh = nullptr;
    int32 Done = 0;
    for (const FString& Row : Rows)
    {
        TArray<FString> V;
        Row.ParseIntoArray(V, TEXT("\t"), false);
        if (V.Num() != 8)
            return 2;
        const FString PackageName = TEXT("/Game/L2/Characters/Players/Animations/") + V[0];
        const FString File =
            FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
        if (FPaths::FileExists(File) &&
            !(FParse::Param(*Params, TEXT("RecoverMovement")) &&
              (V[0] == TEXT("MFighter/sm_move_low") || V[0] == TEXT("MFighter/sm_move_mid"))))
            continue;
        if (Current != V[1])
        {
            Current = V[1];
            if (!FFileHelper::LoadFileToArray(Bytes, *(Root / Current)))
                return 3;
            Mesh = LoadObject<USkeletalMesh>(nullptr, *V[2]);
            if (!Mesh)
                return 4;
            V[3].ParseIntoArray(Bones, TEXT("|"), false);
        }
        const int64 Offset = FCString::Atoi64(*V[4]);
        const int32 Count = FCString::Atoi(*V[5]);
        const float Rate = FCString::Atof(*V[6]);
        if (Offset < 0 || Count < 1 || Rate <= 0 || Offset + 32LL * Count * Bones.Num() > Bytes.Num())
            return 5;
        UPackage* P = CreatePackage(*PackageName);
        UAnimSequence* Anim =
            NewObject<UAnimSequence>(P, *FPackageName::GetShortName(PackageName), RF_Public | RF_Standalone);
        Anim->SetSkeleton(Mesh->GetSkeleton());
        IAnimationDataController& C = Anim->GetController();
        C.InitializeModel();
        C.OpenBracket(FText::FromString(V[0]), false);
        C.SetFrameRate(FFrameRate(FMath::RoundToInt(Rate * 1000), 1000), false);
        C.SetNumberOfFrames(FFrameNumber(FMath::Max(1, Count - 1)), false);
        int32 Matched = 0;
        for (int32 B = 0; B < Bones.Num(); ++B)
        {
            const FName Bone(*Bones[B]);
            if (Mesh->GetRefSkeleton().FindBoneIndex(Bone) == INDEX_NONE)
                continue;
            TArray<FVector3f> Positions, Scales;
            TArray<FQuat4f> Rotations;
            for (int32 I = 0; I < FMath::Max(2, Count); ++I)
            {
                float K[8];
                FMemory::Memcpy(K, Bytes.GetData() + Offset + 32LL * (FMath::Min(I, Count - 1) * Bones.Num() + B), 32);
                // UEViewer PSA to glTF, then Interchange Y-up to Z-up.
                Positions.Emplace(K[0], -K[1], K[2]);
                FQuat4f Q(-K[3], K[4], -K[5], B == 0 ? K[6] : -K[6]);
                Q.Normalize();
                Rotations.Add(Q);
                Scales.Add(FVector3f::OneVector);
            }
            if (!C.AddBoneCurve(Bone, false) || !C.SetBoneTrackKeys(Bone, Positions, Rotations, Scales, false))
                return 6;
            ++Matched;
        }
        C.NotifyPopulated();
        C.CloseBracket(false);
        if (!Matched)
            return 7;
        FAssetRegistryModule::AssetCreated(Anim);
        FSavePackageArgs Save;
        Save.TopLevelFlags = RF_Public | RF_Standalone;
        Save.SaveFlags = SAVE_NoError;
        if (!UPackage::SavePackage(P, Anim, *File, Save))
            return 8;
        if (++Done % 100 == 0)
        {
            UE_LOG(LogTemp, Display, TEXT("L2PLAYER saved %d %s tracks %d/%d"), Done, *V[0], Matched, Bones.Num());
            Current.Reset();
            CollectGarbage(RF_NoFlags);
        }
    }
    UE_LOG(LogTemp, Display, TEXT("L2PLAYER completed %d"), Done);
    return 0;
#else
    return 1;
#endif
}
