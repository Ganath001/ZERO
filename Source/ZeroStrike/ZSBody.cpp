#include "ZSRunner.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"

// Owner-only legs follow the collision capsule rather than the camera's pitch.
void AZSRunner::SetupLegs(){
 auto* Body=GetMesh();
 auto* Model=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"),nullptr,LOAD_NoWarn|LOAD_Quiet);
 if(!Body||!Model||!Model->GetSkeleton()||Model->GetRefSkeleton().FindBoneIndex(TEXT("spine_01"))==INDEX_NONE) return;
 auto Load=[&](const FString& Clip){
  const FString Path=TEXT("/Game/Mannequins/Anims/Rifle/")+Clip+TEXT(".")+FPaths::GetCleanFilename(Clip);
  auto* Seq=LoadObject<UAnimSequence>(nullptr,*Path,nullptr,LOAD_NoWarn|LOAD_Quiet);
  GaitClips.Add(Seq && Seq->GetSkeleton()==Model->GetSkeleton() && !Seq->IsValidAdditive()?Seq:nullptr);
 };
 Load(TEXT("MF_Rifle_Idle_ADS"));
 for(const FString& Pace:{FString(TEXT("Walk")),FString(TEXT("Jog"))}){
  for(auto Dir:{TEXT("Fwd"),TEXT("Fwd_Right"),TEXT("Right"),TEXT("Bwd_Right"),TEXT("Bwd"),TEXT("Bwd_Left"),TEXT("Left"),TEXT("Fwd_Left")})
   Load(Pace+TEXT("/MF_Rifle_")+Pace+TEXT("_")+Dir);
 }
 if(!GaitClips[0]){GaitClips.Reset();return;}
 Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Body->SetOnlyOwnerSee(true);
 Body->SetCastShadow(false);
 Body->SetSkeletalMeshAsset(Model);
 for(int32 MaterialIndex=0;MaterialIndex<Body->GetNumMaterials();++MaterialIndex){
  if(auto* M=Body->CreateDynamicMaterialInstance(MaterialIndex))
   M->SetVectorParameterValue(TEXT("Paint Tint"),FLinearColor(.06f,.18f,.21f));
 }
 Body->SetRelativeRotation(FRotator(0,-90,0));
 Body->SetRelativeLocation(FVector(-24,0,-GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
 Body->PlayAnimation(GaitClips[0],true);
 Body->HideBoneByName(TEXT("spine_01"),PBO_None);
 GaitIndex=0;
 UE_LOG(LogTemp,Display,TEXT("Stillpoint body: %d of 17 locomotion clips ready"),GaitClips.FilterByPredicate([](const auto& A){return A!=nullptr;}).Num());
}

void AZSRunner::UpdateLegs(float Dt,const FRotator& Look){
 if(!GaitClips.Num()) return;
 auto* Body=GetMesh();
 const FVector Local=FRotator(0,Look.Yaw,0).UnrotateVector(GetVelocity());
 const float Speed=Local.Size2D();
 const bool Grounded=GetCharacterMovement()->IsMovingOnGround();
 const int32 Dir=(FMath::RoundToInt(FMath::Atan2(Local.Y,Local.X)*4/PI)+8)%8;
 const bool Jog=Speed>(GaitIndex>8?335.f:365.f);
 int32 Next=Speed>22?1+Dir+(Jog?8:0):0;
 if(!Grounded) Next=GaitIndex;
 if(!GaitClips[Next]) Next=0;
 if(Next!=GaitIndex){
  Body->PlayAnimation(GaitClips[Next],true);
  GaitIndex=Next;
 }
 if(Next){
  // Preserve foot phase through rapid direction changes.
  Body->SetPlayRate(0);
  Body->SetPosition(FMath::Frac(StepPhase/(2.f*PI))*GaitClips[Next]->GetPlayLength(),false);
 }else Body->SetPlayRate(1);
 const float Half=GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
 const float Target=bIsCrouched?.79f:1.f;
 const float Height=FMath::Lerp(float(Body->GetRelativeScale3D().Z),Target,1.f-FMath::Exp(-17.f*Dt));
 Body->SetRelativeScale3D(FVector(1,1,Height));
 Body->SetRelativeLocation(FVector(-24,0,-Half));
}
