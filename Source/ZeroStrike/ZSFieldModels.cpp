#include "ZSRunner.h"
#include "ZSForms.h"
#include "ZSWeapons.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"

// ZSF1 is a render-only triangle list. UV0 carries metallic and roughness.
// Vertex alpha is an emission mask. Nothing here participates in collision.
bool AZSRunner::BuildFieldModels(){
 auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ZSModels/Field/M_FieldNeon.M_FieldNeon"),nullptr,LOAD_Quiet|LOAD_NoWarn);
 if(!Material||!Hands)return false;
 struct FSurface {
  TArray<FVector> P,N;
  TArray<FVector2D> UV;
  TArray<FColor> Color;
  TArray<int32> Indices;
 };
 TArray<FSurface> Art;
 Art.SetNum(ZSWeapons::Count);
 for(int32 Id=0;Id<Art.Num();++Id){
  TArray<uint8> Bytes;
  const FString File=FPaths::ProjectContentDir()/FString::Printf(TEXT("RosterArt/Field/%d.zsf"),Id);
  if(!FFileHelper::LoadFileToArray(Bytes,*File)||Bytes.Num()<12)return false;
  FMemoryReader Reader(Bytes);
  uint32 Magic=0;int32 V=0,T=0;
  Reader<<Magic<<V<<T;
  if(Magic!=0x3146535a||V<=0||V>100000||T<=0||T>600000||T%3||Bytes.Num()!=12+36*V+4*T)return false;
  auto& A=Art[Id];
  A.P.Reserve(V);A.N.Reserve(V);A.UV.Reserve(V);A.Color.Reserve(V);
  for(int32 J=0;J<V;++J){
   FVector3f Pos,Normal;
   FVector2f U;
   uint8 R,G,B,Mask;
   Reader<<Pos<<Normal<<R<<G<<B<<Mask<<U;
   if(Pos.ContainsNaN()||Normal.ContainsNaN()||U.ContainsNaN())return false;
   A.P.Add(FVector(Pos));A.N.Add(FVector(Normal));A.UV.Add(FVector2D(U));A.Color.Emplace(R,G,B,Mask);
  }
  A.Indices.SetNumUninitialized(T);
  for(auto& Index:A.Indices){Reader<<Index;if(Index<0||Index>=V)return false;}
  if(Reader.IsError())return false;
 }
 PlaceholderGuns.SetNum(Art.Num());
 for(int32 Id=0;Id<Art.Num();++Id){
  if(ViewWeapon&&Id==ZSWeapons::Vermillion)continue;
  const bool Side=!ZSWeapons::List[Id].Primary;
  auto* Pivot=NewObject<USceneComponent>(this);
  AddInstanceComponent(Pivot);Pivot->SetupAttachment(Hands);
  // Move the whole presentation together so the wrist pose stays aligned.
  Pivot->SetRelativeLocation(Side?FVector(38,12,-11.5):FVector(44,14,-16.5));
  Pivot->RegisterComponent();
  auto* Model=NewObject<UProceduralMeshComponent>(this);
  AddInstanceComponent(Model);Model->SetupAttachment(Pivot);
  Model->SetOnlyOwnerSee(true);Model->SetCastShadow(false);
  Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);Model->SetCanEverAffectNavigation(false);
  Model->SetRelativeScale3D(FVector(Side?2.1:2.22));
  Model->SetRelativeLocation(FVector(-2,0,0));
  auto& A=Art[Id];
  Model->CreateMeshSection(0,A.P,A.Indices,A.N,A.UV,A.Color,TArray<FProcMeshTangent>(),false);
  Model->SetMaterial(0,Material);Model->RegisterComponent();
  ZSAttachGloves(this,Pivot,Side);
  Pivot->SetVisibility(Id==Weapon(),true);PlaceholderGuns[Id]=Pivot;
 }
 UE_LOG(LogTemp,Display,TEXT("Field art ready: %d first-person models"),Art.Num());
 return true;
}
