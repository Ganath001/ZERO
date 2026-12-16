#include "ZSOperatives.h"
#include "ZSAtelier.h"
void ZSOperatives::Build(USkeletalMeshComponent* Model,int Index){
 if(!Model || !Model->GetSkeletalMeshAsset())return;
 ZSAtelier::Tailor T(Model);
 if(!T.Base || T.Ref.FindBoneIndex(TEXT("head"))==INDEX_NONE)return;
 const int Id=FMath::Max(0,Index)%5;
 Model->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
 Model->SetHiddenInGame(true,false);
 ZSAtelier::Portrait(T,Id);
 ZSAtelier::Outfit(T,Id);
}
