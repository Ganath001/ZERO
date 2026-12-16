#include "ZSBaked.h"
#include "ZSKit.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"

static TAutoConsoleVariable<int32> CVarKitBaked(TEXT("zs.kit.Baked"),1,
 TEXT("1: use Stillpoint's baked modelled meshes when they are imported (default). 0: code-built shapes. Applies on the next level build."));

namespace {
UStaticMesh* LoadBaked(EZSKit Look){
 const FString Name=FString(TEXT("SM_SP_"))+ZSKit::Name(Look);
 const FString Pkg=FString(TEXT("/Game/Environment/Stillpoint/"))+Name;
 if(!FPackageName::DoesPackageExist(Pkg)) return nullptr;
 return LoadObject<UStaticMesh>(nullptr,*(Pkg+TEXT(".")+Name),nullptr,LOAD_NoWarn|LOAD_Quiet);
}

// Finds the axis order, signs and scale that put the mesh's (anchored) bounds onto
// AnchorMin..AnchorMax, so the result is right whichever convention the importer used.
FTransform Align(const UStaticMesh* Mesh){
 const FBox LB=Mesh->GetBoundingBox();
 const FVector LC=LB.GetCenter(), LE=LB.GetExtent();
 const FVector WC=(ZSBaked::AnchorMin+ZSBaked::AnchorMax)*.5, WE=(ZSBaked::AnchorMax-ZSBaked::AnchorMin)*.5;
 static const int32 Perms[6][3]={{0,1,2},{0,2,1},{1,0,2},{1,2,0},{2,0,1},{2,1,0}};
 int32 Best=0; double BestErr=TNumericLimits<double>::Max(), BestK=1;
 for(int32 P=0;P<6;P++){
  double K=0;
  for(int32 I=0;I<3;I++) K+=WE[I]/FMath::Max(LE[Perms[P][I]],1e-3);
  K/=3;
  double Err=0;
  for(int32 I=0;I<3;I++) Err+=FMath::Abs(WE[I]-K*LE[Perms[P][I]])/WE[I];
  if(Err<BestErr){BestErr=Err; Best=P; BestK=K;}
 }
 FMatrix M(ForceInitToZero);
 for(int32 I=0;I<3;I++){
  const int32 L=Perms[Best][I];
  const double Sign=(WC[I]*LC[L]>=0)?1.0:-1.0;
  M.M[L][I]=Sign*BestK;                      // row vector: World[I] += Local[L]*M[L][I]
  M.M[3][I]=WC[I]-Sign*BestK*LC[L];
 }
 M.M[3][3]=1;
 if(BestErr>.02) UE_LOG(LogTemp,Warning,TEXT("Stillpoint: baked mesh %s bounds don't match the anchors (error %.3f); it may be misplaced."),*Mesh->GetName(),BestErr);
 return FTransform(M);
}
}

bool ZSBaked::Available(){
 return CVarKitBaked.GetValueOnGameThread()!=0&&LoadBaked(EZSKit::ConcreteWarm)!=nullptr;
}

int32 ZSBaked::Spawn(UWorld* World){
 if(!World||!Available()) return 0;
 int32 N=0;
 for(int32 I=0;I<int32(EZSKit::Count);I++){
  const EZSKit Look=EZSKit(I);
  UStaticMesh* Mesh=LoadBaked(Look);
  if(!Mesh) continue;
  const FTransform T=Align(Mesh);
  AStaticMeshActor* A=World->SpawnActor<AStaticMeshActor>(FVector::ZeroVector,FRotator::ZeroRotator);
  if(!A) continue;
  UStaticMeshComponent* C=A->GetStaticMeshComponent();
  C->SetMobility(EComponentMobility::Movable);
  A->SetActorTransform(T);
  C->SetStaticMesh(Mesh);
  C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  C->SetCastShadow(Look!=EZSKit::Glass);
  if(UMaterialInterface* Mat=ZSKit::Get(Look)) C->SetMaterial(0,Mat);
  A->Tags.Add(TEXT("ZS.Baked"));
#if WITH_EDITOR
  A->SetActorLabel(Mesh->GetName());
#endif
  N++;
 }
 UE_LOG(LogTemp,Log,TEXT("Stillpoint: %d baked meshes placed."),N);
 return N;
}
