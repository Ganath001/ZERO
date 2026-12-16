#pragma once
#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace ZSAtelier {
using V=FVector;
struct Profile { double Z,X,Y,Forward=0,Shift=0; };
struct Geo { TArray<V> P,N; TArray<int32> I; };
struct Tailor {
 USkeletalMeshComponent* Rig;
 const FReferenceSkeleton& Ref;
 UMaterialInterface* Base;
 TMap<uint32,UMaterialInstanceDynamic*> Palette;
 explicit Tailor(USkeletalMeshComponent* R):Rig(R),Ref(R->GetSkeletalMeshAsset()->GetRefSkeleton()){
  Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 }
 FTransform Rest(FName Bone) const {
  FTransform T=FTransform::Identity;
  for(int j=Ref.FindBoneIndex(Bone);j!=INDEX_NONE;j=Ref.GetParentIndex(j)) T*=Ref.GetRefBonePose()[j];
  return T;
 }
 V At(FName Bone) const {return Rest(Bone).GetLocation();}
 UMaterialInstanceDynamic* Dye(uint32 RGB){
  auto*& M=Palette.FindOrAdd(RGB);
  if(!M && Base){
   M=UMaterialInstanceDynamic::Create(Base,Rig);
   FLinearColor C=FLinearColor::FromSRGBColor(FColor(RGB>>16,RGB>>8,RGB,255));
   M->SetVectorParameterValue(TEXT("Color"),C*((RGB>>24)?3.f:1.22f));
  }
  return M;
 }
};
// Each bone gets one local mesh, with geometry batched by cloth or skin colour.
struct Piece {
 Tailor& T;
 FName Bone;
 TMap<uint32,Geo> Groups;
 V Offset;
 Piece(Tailor& In,FName Joint,V Origin=V::ZeroVector):T(In),Bone(Joint),Offset(Origin){}
 void Commit(){
  if(T.Ref.FindBoneIndex(Bone)==INDEX_NONE || Groups.IsEmpty())return;
  auto* Owner=T.Rig->GetOwner();
  auto* C=NewObject<UProceduralMeshComponent>(Owner);
  Owner->AddInstanceComponent(C);
  C->SetupAttachment(T.Rig,Bone);
  C->SetRelativeTransform(FTransform(FQuat::Identity,Offset)*T.Rest(Bone).Inverse());
  C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  C->SetCanEverAffectNavigation(false);
  int Sec=0;
  for(auto& Pair:Groups){
   auto& G=Pair.Value;
   C->CreateMeshSection(Sec,G.P,G.I,G.N,TArray<FVector2D>(),TArray<FColor>(),TArray<FProcMeshTangent>(),false);
   C->SetMaterial(Sec++,T.Dye(Pair.Key));
  }
  C->RegisterComponent();
 }
 template<class Fn> void Surface(uint32 Dye,int Rows,int Sides,Fn Position){
  Geo& G=Groups.FindOrAdd(Dye);
  int Base=G.P.Num();
  for(int R=0;R<=Rows;R++) for(int J=0;J<Sides;J++) G.P.Add(Position(R,J*2.*PI/Sides));
  for(int R=0;R<=Rows;R++) for(int J=0;J<Sides;J++){
   int A=Base+R*Sides+J,B=Base+R*Sides+(J+1)%Sides,L=Base+R*Sides+(J+Sides-1)%Sides;
   V Tangent=G.P[B]-G.P[L], Up=G.P[A+(R<Rows?Sides:0)]-G.P[A-(R?Sides:0)];
   G.N.Add((Tangent^Up).GetSafeNormal(1.e-15,V::UpVector));
   if(R<Rows) G.I.Append({A,A+Sides,B,B,A+Sides,B+Sides});
  }
 }
 void Lathe(uint32 Dye,std::initializer_list<Profile> Rings,int Sides=28,double Folds=0){
  Surface(Dye,int(Rings.size())-1,Sides,[&](int R,double A){
   auto& Q=Rings.begin()[R]; double F=1+Folds*FMath::Sin(7*A+.12*Q.Z);
   return V(Q.Shift+Q.X*FMath::Cos(A)*F,Q.Forward+Q.Y*FMath::Sin(A)*F,Q.Z);
  });
 }
 void Oval(uint32 Dye,V C,V Radius,int Sides=16){
  Surface(Dye,10,Sides,[&](int R,double A){
   double B=(R/10.-.5)*(PI-.002);
   return C+Radius*V(FMath::Cos(A)*FMath::Cos(B),FMath::Sin(A)*FMath::Cos(B),FMath::Sin(B));
  });
 }
 void Curve(uint32 Dye,V A,V B,V C,double Start,double Middle,double End,double Flat=1,int Steps=9,int Sides=10){
  V Tangent=(B-A).GetSafeNormal(),U,W;
  Tangent.FindBestAxisVectors(U,W);
  Surface(Dye,Steps,Sides,[&](int R,double Angle){
   double t=double(R)/Steps,u=1-t;
   if(Angle==0){
    V D=((B-A)*u+(C-B)*t).GetSafeNormal();
    W=(D^U).GetSafeNormal(); U=(W^D).GetSafeNormal();
   }
   double Width=Start*u*u+Middle*2*t*u+End*t*t;
   return A*(u*u)+B*(2*t*u)+C*(t*t)+(U*FMath::Cos(Angle)+W*(Flat*FMath::Sin(Angle)))*Width;
  });
 }
 void Line(uint32 Dye,V A,V B,double Width){Curve(Dye,A,(A+B)*.5,B,Width,Width,Width,1,2,8);}
};
struct Look {const TCHAR* Name; uint32 Skin,Blush,Hair,Shine,Cloth,Panel,Signal; bool Female;};
inline constexpr Look Styles[]={
 {TEXT("Veil"),0xffc5b5,0xc46b73,0xe6d5ff,0xfff4ff,0x251b36,0x563574,0xff2ba9,true},
 {TEXT("Rook"),0x9d5036,0x562621,0x8e361e,0xff833e,0x292334,0xb54b20,0xff9329,false},
 {TEXT("Surge"),0xca7952,0x853e36,0x102941,0x268587,0x142536,0x13736f,0x24ffe1,true},
 {TEXT("Flint"),0xe1a177,0x984e41,0xc5a892,0xffebcc,0x192034,0x344fac,0x50baff,false},
 {TEXT("Bramble"),0xe5976e,0x9f4539,0x761634,0xe83557,0x30352b,0x71803e,0xbaff32,true}
};
void Portrait(Tailor& T,int Id);
void Outfit(Tailor& T,int Id);
}
