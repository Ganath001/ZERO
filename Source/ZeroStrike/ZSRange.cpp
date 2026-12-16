#include "ZSRange.h"
#include "ZSKit.h"
#include "ZSInstancer.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TextRenderActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

FVector ZSRange::TargetSpot(int32 Index){
 Index=FMath::Clamp(Index,0,4);
 return FVector(PlayerSpot.X+LaneDistanceM[Index]*100,LaneY[Index],86);
}

void ZSRange::Build(UWorld* W){
 if(!W) return;
 UStaticMesh* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
 UMaterialInterface* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 if(!Cube) return;
 TMap<uint32,UMaterialInstanceDynamic*> Palette;
 auto Box=[&](const TCHAR* Label,const FVector& Centre,const FVector& Size,uint32 Tint,bool Solid=true){
  AStaticMeshActor* A=W->SpawnActor<AStaticMeshActor>(Centre,FRotator::ZeroRotator);
  if(!A) return A;
  UStaticMeshComponent* C=A->GetStaticMeshComponent();
  C->SetMobility(EComponentMobility::Movable);
  C->SetStaticMesh(Cube);
  A->SetActorScale3D(Size/100);
  C->SetCollisionProfileName(Solid?TEXT("BlockAll"):TEXT("NoCollision"));
  if(!Solid) C->SetCastShadow(false);
  if(Mat){
   UMaterialInstanceDynamic*& M=Palette.FindOrAdd(Tint);
   if(!M){M=UMaterialInstanceDynamic::Create(Mat,W); M->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(FColor(Tint>>16,Tint>>8,Tint,255)));}
   C->SetMaterial(0,M);
  }
  const FName Tag(Label);
  EZSKit Finish=EZSKit::Count;
  if(Tag=="RangeFloor" || Tag=="RangeWall") Finish=EZSKit::Concrete;
  if(Tag=="RangeWallBand") Finish=EZSKit::WallBand;
  if(Tag=="RangeCeiling" || Tag=="RangeBackWall") Finish=EZSKit::ConcreteDark;
  if(Tag=="RangeCounter") Finish=EZSKit::SteelBlue;
  if(Finish!=EZSKit::Count) if(auto* Surface=ZSKit::Get(Finish)) A->GetStaticMeshComponent()->SetMaterial(0,Surface);
  A->Tags.Add(Tag);
  return A;
 };
 auto Label=[&](const FString& Text,const FVector& At,float Yaw,float Size,FColor Color){
  ATextRenderActor* T=W->SpawnActor<ATextRenderActor>(At,FRotator(0,Yaw,0));
  if(!T) return;
  UTextRenderComponent* C=T->GetTextRender();
  C->SetText(FText::FromString(Text));
  C->SetWorldSize(Size);
  C->SetHorizontalAlignment(EHTA_Center);
  C->SetVerticalAlignment(EVRTA_TextCenter);
  C->SetTextRenderColor(Color);
 };
 auto Light=[&](const FVector& At,float Candela,float Radius,FLinearColor Color,bool Shadows){
  APointLight* PL=W->SpawnActor<APointLight>(At,FRotator::ZeroRotator);
  if(!PL) return;
  UPointLightComponent* L=CastChecked<UPointLightComponent>(PL->GetLightComponent());
  L->SetMobility(EComponentMobility::Movable);
  L->SetIntensityUnits(ELightUnits::Candelas);
  L->SetIntensity(Candela);
  L->SetAttenuationRadius(Radius);
  L->SetLightColor(Color);
  L->SetCastShadows(Shadows);
 };

 const float X0=Origin.X, Len=5000, Half=1300, Height=600, XM=X0+Len/2;
 // Shell: floor, ceiling, side walls, back wall (dark, to make targets pop), front wall.
 Box(TEXT("RangeFloor"),FVector(XM,0,-25),FVector(Len,Half*2,50),0x9c978f);
 Box(TEXT("RangeCeiling"),FVector(XM,0,Height+25),FVector(Len,Half*2,50),0x2a2826);
 for(float S:{-1.f,1.f}){
  Box(TEXT("RangeWall"),FVector(XM,S*(Half+50),Height/2),FVector(Len,100,Height),0x7d7974);
  Box(TEXT("RangeWallBand"),FVector(XM,S*(Half-2),60),FVector(Len,6,120),0x3b3a38,false);
  Box(TEXT("RangeWallStripe"),FVector(XM,S*(Half-3),125),FVector(Len,6,8),0xff4655,false);
 }
 Box(TEXT("RangeBackWall"),FVector(X0+Len+50,0,Height/2),FVector(100,Half*2+200,Height),0x2d3238);
 Box(TEXT("RangeBackPanel"),FVector(X0+Len-4,0,Height/2),FVector(8,Half*2-200,Height-140),0x1d2228,false);
 Box(TEXT("RangeFrontWall"),FVector(X0-50,0,Height/2),FVector(100,Half*2+200,Height),0x7d7974);

 // Shooting counter with a gap on each side so you can walk out onto the range.
 Box(TEXT("RangeCounter"),FVector(PlayerSpot.X+130,0,55),FVector(50,1900,110),0x3c4248);
 Box(TEXT("RangeCounterTop"),FVector(PlayerSpot.X+130,0,112),FVector(70,1920,6),0xe0a020,false);

 // Lane dividers on the floor, distance stripes every 5 m (gold every 10 m) with labels.
 for(int32 I=0;I<4;++I){
  const float Y=(LaneY[I]+LaneY[I+1])/2;
  Box(TEXT("RangeLane"),FVector(XM+150,Y,.6f),FVector(Len-300,4,1),0x5e5a55,false);
 }
 for(int32 Metres=5;Metres<=45;Metres+=5){
  const float X=PlayerSpot.X+Metres*100; const bool Ten=Metres%10==0;
  Box(TEXT("RangeStripe"),FVector(X,0,.7f),FVector(Ten?10:4,Half*2-40,1),Ten?0xe0a020:0x6a665f,false);
  if(Ten) for(float S:{-1.f,1.f}) Label(FString::Printf(TEXT("%d M"),Metres),FVector(X,S*(Half-8),260),S>0?-90.f:90.f,70,FColor(240,180,60));
 }
 // Target pads and lane numbers.
 for(int32 I=0;I<5;++I){
  const FVector T=TargetSpot(I);
  Box(TEXT("RangePad"),FVector(T.X,T.Y,.8f),FVector(140,140,2),0x2b2b2d,false);
  Box(TEXT("RangePadEdge"),FVector(T.X-72,T.Y,1),FVector(4,140,2),0xff4655,false);
  Label(FString::Printf(TEXT("%d"),I+1),FVector(PlayerSpot.X+200,T.Y,140),180,60,FColor(235,230,220));
 }
 Label(TEXT("ZERO STRIKE  //  RANGE"),FVector(X0+Len-12,0,470),180,90,FColor(235,230,220));

 // Ceiling light rows down the lane and a warm wash on the back wall.
 for(float X=X0+300;X<X0+Len;X+=700){
  Box(TEXT("RangeLightTube"),FVector(X,0,Height-13),FVector(26,900,5),0xf4f4f0,false);
  Light(FVector(X,0,Height-45),150,1800,FLinearColor(1,.96,.9),X<X0+400);
 }
 Light(FVector(X0+Len-300,0,350),120,1400,FLinearColor(1,.85,.7),false);
 ZSInstancer::Consolidate(W);  // the range is built after Stillpoint
}
