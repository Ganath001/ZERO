#pragma once
#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

// Variable-width quadratic sweeps. Each finish is batched into a single section.
struct FZSForms {
 TArray<FVector> P,N;
 TArray<int32> I;
 UProceduralMeshComponent* Mesh;
 FZSForms(AActor* Owner,USceneComponent* Parent,FName Socket=NAME_None){
  Mesh=NewObject<UProceduralMeshComponent>(Owner);
  Owner->AddInstanceComponent(Mesh);
  Mesh->SetupAttachment(Parent,Socket);
  Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Mesh->SetCanEverAffectNavigation(false);
 }
 void Stroke(FVector A,FVector B,FVector C,double Start,double Mid,double End,double Flat=1){
  constexpr int S=12,R=9;
  const int Base=P.Num();
  FVector U,V;
  (B-A).GetSafeNormal().FindBestAxisVectors(U,V);
  for(int J=0;J<=R;J++){
   const double T=double(J)/R,W=1-T;
   FVector D=((B-A)*W+(C-B)*T).GetSafeNormal();
   V=(D^U).GetSafeNormal();
   U=(V^D).GetSafeNormal();
   const FVector Center=A*(W*W)+B*(2*T*W)+C*(T*T);
   const double Radius=Start*W*W+2*T*W*Mid+T*T*End;
   for(int K=0;K<S;K++){
    double Angle=2*PI*K/S, X=FMath::Cos(Angle),Y=FMath::Sin(Angle);
    P.Add(Center+(U*X+V*(Y*Flat))*Radius);
    N.Add((U*X+V*(Y/Flat)).GetSafeNormal());
    if(J){
     const int L=Base+(J-1)*S+K,H=Base+(J-1)*S+(K+1)%S;
     I.Append({L,L+S,H,H,L+S,H+S});
    }
   }
  }
  for(int K=1;K<S-1;K++){
   int Last=Base+S*R;
   I.Append({Base,Base+K,Base+K+1,Last,Last+K+1,Last+K});
  }
 }
 void Finish(uint32 RGB){
  if(!P.Num()) return;
  int Section=Mesh->GetNumSections();
  Mesh->CreateMeshSection(Section,P,I,N,TArray<FVector2D>(),TArray<FColor>(),TArray<FProcMeshTangent>(),false);
  if(auto* Parent=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))){
   auto* M=UMaterialInstanceDynamic::Create(Parent,Mesh);
   M->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(FColor(RGB>>16,RGB>>8,RGB,255)));
   Mesh->SetMaterial(Section,M);
  }
  P.Reset();N.Reset();I.Reset();
 }
};
void ZSAttachGloves(AActor* Owner,USceneComponent* Parent,bool Compact);
