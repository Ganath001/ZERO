#include "ZSInstancer.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"

static TAutoConsoleVariable<int32> CVarInstancing(TEXT("zs.gfx.Instancing"),1,
 TEXT("1 merges repeated map pieces into instanced meshes when the map is built (default). 0 keeps one actor per piece, for debugging."));

namespace {
struct FGroupKey {
 UStaticMesh* Mesh=nullptr;
 UMaterialInterface* Material=nullptr;
 FName Profile;
 bool bShadow=true;
 FName Tag;
 bool operator==(const FGroupKey& O) const {
  return Mesh==O.Mesh&&Material==O.Material&&Profile==O.Profile&&bShadow==O.bShadow&&Tag==O.Tag;
 }
 friend uint32 GetTypeHash(const FGroupKey& K){
  uint32 H=HashCombine(GetTypeHash(K.Mesh),GetTypeHash(K.Material));
  H=HashCombine(H,GetTypeHash(K.Profile));
  H=HashCombine(H,GetTypeHash(K.Tag));
  return HashCombine(H,K.bShadow?1u:0u);
 }
};

bool ShouldKeepActor(const AStaticMeshActor* A){
 if(A->GetClass()!=AStaticMeshActor::StaticClass()) return true;
 if(!IsValid(A)||A->IsHidden()||A->GetAttachParentActor()) return true;
 TArray<AActor*> Kids; A->GetAttachedActors(Kids);
 if(Kids.Num()) return true;
 for(const FName& T:A->Tags){
  if(T==TEXT("Floor")) return true;
  if(T.ToString().StartsWith(TEXT("ZS."))) return true;
 }
 const UStaticMeshComponent* C=A->GetStaticMeshComponent();
 // Interchange prop materials lack the HISM shader permutation. Preserve their original draw path.
 if(C && C->GetStaticMesh() && C->GetStaticMesh()->GetPathName().StartsWith(TEXT("/Game/Environment/Props/"))) return true;
 return !C||!C->GetStaticMesh()||C->GetNumMaterials()>1||C->IsSimulatingPhysics();
}
}

int32 ZSInstancer::Consolidate(UWorld* World, int32 MinGroup){
 if(!World||CVarInstancing.GetValueOnGameThread()==0) return 0;
 TMap<FGroupKey,TArray<AStaticMeshActor*>> Groups;
 for(TActorIterator<AStaticMeshActor> It(World);It;++It){
  AStaticMeshActor* A=*It;
  if(ShouldKeepActor(A)) continue;
  UStaticMeshComponent* C=A->GetStaticMeshComponent();
  FGroupKey K;
  K.Mesh=C->GetStaticMesh();
  K.Material=C->GetMaterial(0);
  K.Profile=C->GetCollisionEnabled()==ECollisionEnabled::NoCollision?FName(TEXT("NoCollision")):C->GetCollisionProfileName();
  K.bShadow=C->CastShadow;
  K.Tag=A->Tags.Num()?A->Tags[0]:NAME_None;
  Groups.FindOrAdd(K).Add(A);
 }

 int32 Merged=0, Made=0;
 for(auto& [K,Actors]:Groups){
  if(Actors.Num()<MinGroup) continue;
  AActor* G=World->SpawnActor<AActor>();
  if(!G) continue;
  auto* ISM=NewObject<UHierarchicalInstancedStaticMeshComponent>(G,TEXT("Instances"));
  ISM->SetMobility(EComponentMobility::Static);  // never moves: lets shadow maps and Lumen cache it
  G->SetRootComponent(ISM);
  ISM->SetStaticMesh(K.Mesh);
  if(K.Material) ISM->SetMaterial(0,K.Material);
  ISM->SetCollisionProfileName(K.Profile);
  ISM->SetCastShadow(K.bShadow);
  ISM->RegisterComponent();
  G->AddInstanceComponent(ISM);

  TArray<FTransform> Xf;
  Xf.Reserve(Actors.Num());
  for(AStaticMeshActor* A:Actors) Xf.Add(A->GetStaticMeshComponent()->GetComponentTransform());
  ISM->AddInstances(Xf,false,true);
  if(K.Tag!=NAME_None) G->Tags.Add(K.Tag);
#if WITH_EDITOR
  G->SetActorLabel(FString::Printf(TEXT("Inst_%s_%d"),*K.Tag.ToString(),Made));
#endif
  for(AStaticMeshActor* A:Actors) A->Destroy();
  Merged+=Actors.Num(); Made++;
 }
 UE_LOG(LogTemp,Log,TEXT("ZSInstancer: merged %d actors into %d instanced groups"),Merged,Made);
 return Merged;
}
