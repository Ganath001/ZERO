#include "ZSArena.h"
#include "ZSSentinel.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace {
struct FBuilder {
 UWorld* W=nullptr;
 UStaticMesh* Cube=nullptr;
 UMaterialInterface* Mat=nullptr;
 TMap<uint32,UMaterialInstanceDynamic*> Palette;

 // Spawns a coloured cube. Units are metres: X is sideways, Z is depth (negative is toward
 // the far wall the player faces), Y is height of the centre. Tint is 0xRRGGBB.
 template<class T=AStaticMeshActor>
 T* Box(const TCHAR* Label,double X,double Z,double Y,double Width,double Depth,double Height,uint32 Tint,bool Solid=true){
  T* A=W->SpawnActor<T>(FVector(-Z*100,X*100,Y*100),FRotator::ZeroRotator);
  auto* C=A->GetStaticMeshComponent();
  C->SetMobility(EComponentMobility::Movable);
  C->SetStaticMesh(Cube);
  A->SetActorScale3D(FVector(Depth,Width,Height));
  C->SetCollisionProfileName(Solid?TEXT("BlockAll"):TEXT("NoCollision"));
  if(Mat){
   auto*& M=Palette.FindOrAdd(Tint);
   if(!M){
    M=UMaterialInstanceDynamic::Create(Mat,W);
    M->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(FColor(Tint>>16,Tint>>8,Tint,255)));
   }
   C->SetMaterial(0,M);
  }
  A->Tags.Add(FName(Label));
#if WITH_EDITOR
  A->SetActorLabel(Label);
#endif
  return A;
 }

 // A solid wall with a decorative cap on top.
 void Wall(double X,double Z,double B,double D,double H){
  Box(TEXT("Rampart"),X,Z,H/2,B,D,H,0xc5b39b);
  Box(TEXT("Coping"),X,Z,H+.1,B+.2,D+.2,.2,0x455d72,false);
 }
};
}

void ZSArena::Build(UWorld* W, TArray<TObjectPtr<AZSSentinel>>& OutSentinels){
 FBuilder B;
 B.W=W;
 B.Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
 B.Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

 // Lighting: a warm key sun with shadows and a cool fill light, plus haze.
 for(int I=0;I<2;I++){
  auto* Sun=W->SpawnActor<ADirectionalLight>();
  auto* L=CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
  L->SetMobility(EComponentMobility::Movable);
  Sun->SetActorRotation(FRotator(I?-50:-32,I?145:-35,0));
  L->SetIntensity(I?1.6f:5.f);
  L->SetLightColor(I?FLinearColor(.52,.75,1):FLinearColor(1,.83,.65));
  L->SetCastShadows(!I);
 }
 auto* Fog=W->SpawnActor<AExponentialHeightFog>()->GetComponent();
 Fog->SetMobility(EComponentMobility::Movable);
 Fog->SetFogDensity(.035f);

 // Floor and paving lines.
 B.Box(TEXT("Court"),0,0,-.25,64,64,.5,0x999993);
 for(int I=-10;I<=10;I++){
  B.Box(TEXT("Seam"),I*3,0,.005,.03,60,.01,0x586269,false);
  B.Box(TEXT("Seam"),0,I*3,.005,60,.03,.01,0x586269,false);
 }

 // Outer walls, inner cover walls, lane markings and trees, mirrored left and right.
 for(int S:{-1,1}){
  B.Wall(S*31,0,2,64,8); B.Wall(0,S*31,64,2,8);
  B.Wall(S*14,-7,15,3,5); B.Wall(S*13,12,12,3,5); B.Wall(S*22,1,3,13,5);
  B.Wall(S*5,-7,1.4,3,5);
  B.Box(TEXT("Lane"),S*3,0,.02,.09,56,.01,0xff9226,false);
  for(int K:{-1,1}){
   B.Box(TEXT("Trunk"),S*25,K*20,2,.6,.6,4,0x633829);
   for(int J=0;J<5;J++)
    B.Box(TEXT("Maple"),S*25+1.4*FMath::Sin(J*2.f),K*20+1.4*FMath::Cos(J*2.f),4+.45*J,2,2,2,J%2?0xb02932:0xed6035,false);
  }
 }

 // Central gate and cover blocks.
 B.Box(TEXT("Lintel"),0,-7,5,11,3,1.2,0xbda78e);
 for(FVector2D P:{FVector2D(-8,0),{8,0},{-17,-17},{17,-17},{0,-21},{0,18}}){
  B.Box(TEXT("Cache"),P.X,P.Y,1.2,3,3,2.4,0x30475d);
  B.Box(TEXT("Band"),P.X,P.Y,2,3.04,3.04,.16,0xff8924,false);
 }

 // Distant towers outside the walls.
 for(int I=0;I<18;I++){
  double H=9+4*(I%5);
  B.Box(TEXT("Skyline"),48*FMath::Sin(2.4*I),48*FMath::Cos(2.4*I),H/2,5,5,H,0x536e89,false);
 }

 // Sentinels. AZSMode::ResetRound moves them to their start spots.
 for(int I=0;I<SentinelCount;I++){
  auto* Bot=B.Box<AZSSentinel>(TEXT("Sentinel"),0,0,.85,.75,.55,1.7,0xca3345);
  Bot->Index=I;
  OutSentinels.Add(Bot);
  auto* V=B.Box(TEXT("Visor"),0,.28,1.48,.65,.08,.22,0xffbf37,false);
  V->AttachToActor(Bot,FAttachmentTransformRules::KeepWorldTransform);
 }
}
