#include "ZSForms.h"
#include "GameFramework/Actor.h"

// Local cosmetic geometry follows the same presentation pivot as the held item.
void ZSAttachGloves(AActor* Owner,USceneComponent* Parent,bool Compact){
 FZSForms F(Owner,Parent);
 F.Mesh->SetOnlyOwnerSee(true);
 F.Mesh->SetCastShadow(false);
 for(int Side:{-1,1}){
  const double S=Side;
  const FVector Palm=Side>0?FVector(-6,2.1,-4.2):Compact?FVector(-4,-2.4,-5):FVector(13,-1.1,-2.5);
  const FVector Wrist=Palm+FVector(-5,2*S,-2);
  const FVector Elbow(-30,Side>0?15:-27,-11);
  const FVector Axis=(Wrist-Elbow).GetSafeNormal();
  auto At=[&](double D){return Wrist-Axis*D;};
  F.Stroke(Elbow,(Elbow+Wrist)*.5,At(3),5.6,5.15,3.8);
  F.Finish(0x214650);
  F.Stroke(At(8),At(6),At(4),4.6,4.9,4.35);
  F.Stroke(At(3.9),At(2.4),At(.6),4.25,4.4,3.95);
  F.Finish(0x17242c);
  F.Stroke(At(4.4),At(4),At(3.6),4.51,4.61,4.4);
  F.Finish(0xe69838);
  F.Stroke(At(1),Palm+FVector(-2,0,0),Palm+FVector(2.6,0,.5),3.55,4.5,3.2,.78);
  F.Finish(0x202933);
  for(int J=0;J<5;++J){
   const bool Thumb=J==4;
   const FVector Base=Thumb?Palm+FVector(-2.4,0,1):Palm+FVector(.7,0,2.6-J*1.63);
   const FVector Mid=Thumb?FVector(2.6,S*.7,3.9):FVector(3.5-J*.28,-S*.5,.3);
   const FVector End=Thumb?FVector(6.4,-S,2.6):FVector(3.8-J*.25,-S*4.8,1.2);
   FZSForms Digit(Owner,Parent);
   Digit.Mesh->SetRelativeLocation(Base);
   Digit.Mesh->SetOnlyOwnerSee(true);
   Digit.Mesh->SetCastShadow(false);
   Digit.Mesh->ComponentTags.Add(Side>0?TEXT("FieldRight"):TEXT("FieldLeft"));
   Digit.Mesh->ComponentTags.Add(FName(*FString::FromInt(J)));
   Digit.Stroke(FVector::ZeroVector,Mid,End,Thumb?1.5:1.07,Thumb?1.6:1.18,.65);
   Digit.Finish(0x202933);
   Digit.Mesh->RegisterComponent();
  }

  for(int J=0;J<3;++J){
   const FVector A=Palm+FVector(-2,2.42*S,1.65-1.46*J);
   F.Stroke(A,A+FVector(1.9,.72*S,0),A+FVector(3.6,0,.2),.59,.83,.52);
  }
  F.Finish(0x45616a);
 }
 F.Mesh->RegisterComponent();
}
