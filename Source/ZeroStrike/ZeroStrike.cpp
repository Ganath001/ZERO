#include "ZeroStrike.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/Engine.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "DrawDebugHelpers.h"
#include "Misc/ConfigCacheIni.h"
#include "Modules/ModuleManager.h"
IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, ZeroStrike, "ZeroStrike");

namespace {
const int32 Capacity[]={12,30,5}, Power[]={34,28,100};
const float Interval[]={.30f,.105f,.85f};
const TCHAR* const Names[]={TEXT("SIDEWINDER"),TEXT("VORTEX AR"),TEXT("LONGSHOT")};
const FVector Start(-2500,0,100);
}

AZSMode::AZSMode(){
 DefaultPawnClass=AZSRunner::StaticClass();
 HUDClass=AZSHud::StaticClass();
}
void AZSMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage){
 Super::InitGame(MapName,Options,ErrorMessage);
 GetWorld()->SpawnActor<APlayerStart>(Start,FRotator::ZeroRotator);

}
AZSRunner::AZSRunner(){
 PrimaryActorTick.bCanEverTick=true;
 View=CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
 View->SetupAttachment(GetRootComponent());
 View->SetRelativeLocation(FVector(0,0,82));
 View->bUsePawnControlRotation=true;
 GetCharacterMovement()->JumpZVelocity=500;
 GetCharacterMovement()->GravityScale=1.43f;
}
void AZSRunner::BeginPlay(){
 Super::BeginPlay();
 CreateArena();
 GConfig->GetInt(TEXT("ZeroStrike"),TEXT("Rating"),RP,GGameUserSettingsIni);
 ResetMatch();
}
void AZSRunner::CreateArena(){
 UWorld* W=GetWorld();
 auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
 auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 TMap<uint32,UMaterialInstanceDynamic*> Palette;
 auto Box=[&](const TCHAR* Label,double X,double Z,double Y,double Width,double Depth,double Height,uint32 Tint,bool Solid=true){
  auto* A=W->SpawnActor<AStaticMeshActor>(FVector(-Z*100,X*100,Y*100),FRotator::ZeroRotator);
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
 };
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
 Box(TEXT("Court"),0,0,-.25,64,64,.5,0x999993);
 for(int I=-10;I<=10;I++){
  Box(TEXT("Seam"),I*3,0,.005,.03,60,.01,0x586269,false);
  Box(TEXT("Seam"),0,I*3,.005,60,.03,.01,0x586269,false);
 }
 auto Wall=[&](double X,double Z,double B,double D,double H){
  Box(TEXT("Rampart"),X,Z,H/2,B,D,H,0xc5b39b);
  Box(TEXT("Coping"),X,Z,H+.1,B+.2,D+.2,.2,0x455d72,false);
 };
 for(int S:{-1,1}){
  Wall(S*31,0,2,64,8); Wall(0,S*31,64,2,8);
  Wall(S*14,-7,15,3,5); Wall(S*13,12,12,3,5); Wall(S*22,1,3,13,5);
  Wall(S*5,-7,1.4,3,5);
  Box(TEXT("Lane"),S*3,0,.02,.09,56,.01,0xff9226,false);
  for(int K:{-1,1}){
   Box(TEXT("Trunk"),S*25,K*20,2,.6,.6,4,0x633829);
   for(int J=0;J<5;J++)
    Box(TEXT("Maple"),S*25+1.4*FMath::Sin(J*2.f),K*20+1.4*FMath::Cos(J*2.f),4+.45*J,2,2,2,J%2?0xb02932:0xed6035,false);
  }
 }
 Box(TEXT("Lintel"),0,-7,5,11,3,1.2,0xbda78e);
 for(FVector2D P:{FVector2D(-8,0),{8,0},{-17,-17},{17,-17},{0,-21},{0,18}}){
  Box(TEXT("Cache"),P.X,P.Y,1.2,3,3,2.4,0x30475d);
  Box(TEXT("Band"),P.X,P.Y,2,3.04,3.04,.16,0xff8924,false);
 }
 for(int I=0;I<18;I++){
  double H=9+4*(I%5);
  Box(TEXT("Skyline"),48*FMath::Sin(2.4*I),48*FMath::Cos(2.4*I),H/2,5,5,H,0x536e89,false);
 }
 for(int I=0;I<5;I++){
  auto* B=Box(TEXT("Sentinel"),0,0,.85,.75,.55,1.7,0xca3345);
  Bots.Add(B);
  auto* V=Box(TEXT("Visor"),0,.28,1.48,.65,.08,.22,0xffbf37,false);
  V->AttachToActor(B,FAttachmentTransformRules::KeepWorldTransform);
 }
}

void AZSRunner::ResetMatch(){
 SetActorLocation(Start);
 GetCharacterMovement()->StopMovementImmediately();
 if(Controller) Controller->SetControlRotation(FRotator::ZeroRotator);
 Attempts=Contacts=0; DashWait=0; HP=100; Left=5; Clock=120; Cool=Loading=Hit=Hurt=Finish=0;
 for(int I=0;I<3;I++) Rounds[I]=Capacity[I];
 for(int I=0;I<5;I++){
  Life[I]=100; Attack[I]=1+I*.3f;
  Bots[I]->SetActorLocation(FVector(1400+600*(I%2),-1600+800*I,85));
  Bots[I]->GetRootComponent()->SetVisibility(true,true);
  Bots[I]->SetActorEnableCollision(true);
 }
}
void AZSRunner::Tick(float Dt){
 Super::Tick(Dt);
 auto* P=Cast<APlayerController>(Controller);
 if(!P) return;
 if(Finish>0){Finish-=Dt; if(Finish<=0) ResetMatch(); return;}
 auto Down=[P](FKey K){return P->IsInputKeyDown(K);};
 auto Tap=[P](FKey K){return P->WasInputKeyJustPressed(K);};
 float DX,DY; P->GetInputMouseDelta(DX,DY);
 bool Aim=Down(EKeys::RightMouseButton);
 float Sens=Aim?.075f:.135f;
 FRotator R=P->GetControlRotation().GetNormalized();
 R.Yaw+=DX*Sens; R.Pitch=FMath::Clamp(R.Pitch+DY*Sens,-83.,83.);
 P->SetControlRotation(R);
 View->SetFieldOfView(FMath::FInterpTo(View->FieldOfView,Aim?48.f:85.f,Dt,14.f));
 GetCharacterMovement()->MaxWalkSpeed=Aim?315:(Down(EKeys::LeftShift)?700:450);
 FRotator Flat(0,R.Yaw,0);
 AddMovementInput(Flat.Vector(),Down(EKeys::W)-Down(EKeys::S));
 AddMovementInput(Flat.RotateVector(FVector::RightVector),Down(EKeys::D)-Down(EKeys::A));
 if(Tap(EKeys::SpaceBar)) Jump();
 if(!Down(EKeys::SpaceBar)) StopJumping();
 DashWait=FMath::Max(0.f,DashWait-Dt);
 if(Tap(EKeys::Q)&&DashWait<=0){
  FVector Direction=GetPendingMovementInputVector().GetSafeNormal2D();
  if(Direction.IsNearlyZero()) Direction=Flat.Vector();
  LaunchCharacter(Direction*1550+FVector(0,0,115),true,true);
  DashWait=3;
 }
 if(Warmup&&Tap(EKeys::Enter)){
  Warmup=false;
  ResetMatch();
  return;
 }
 if(!Warmup){ Clock-=Dt; } Cool-=Dt; Hit-=Dt; Hurt-=Dt;
 int Pick=Tap(EKeys::One)?0:Tap(EKeys::Two)?1:Tap(EKeys::Three)?2:Slot;
 if(Pick!=Slot){Slot=Pick; Loading=0;}
 if(Loading>0){
  Loading-=Dt;
  if(Loading<=0) Rounds[Slot]=Capacity[Slot];
 }else if((Tap(EKeys::R)||!Rounds[Slot])&&Rounds[Slot]<Capacity[Slot]) Loading=1.25f;
 FVector Eye=View->GetComponentLocation();
 UWorld* W=GetWorld();
 if(Down(EKeys::LeftMouseButton)&&Cool<=0&&Loading<=0&&Rounds[Slot]){
  Attempts++; Rounds[Slot]--; Cool=Interval[Slot];
  FHitResult H;
  if(W->LineTraceSingleByChannel(H,Eye,Eye+R.Vector()*11000,ECC_Visibility,FCollisionQueryParams(NAME_None,false,this))){
   DrawDebugLine(W,Eye+R.RotateVector(FVector(40,18,-17)),H.ImpactPoint,FColor::Orange,false,.055f,0,1.4f);
   for(int I=0;I<5;I++) if(H.GetActor()==Bots[I].Get()){
    Contacts++; Hit=.14f; Life[I]-=Power[Slot]*(H.ImpactPoint.Z>135?2:1);
    if(Warmup) Life[I]=100;
    if(Life[I]<=0){
     Left--; Bots[I]->SetActorEnableCollision(false);
     Bots[I]->GetRootComponent()->SetVisibility(false,true);
    }
   }
  }
 }
 for(int I=0;I<5;I++){
  if(Warmup||Life[I]<=0) continue;
  auto* B=Bots[I].Get();
  FVector Pos=B->GetActorLocation(), Delta=Eye-Pos;
  double D=Delta.Size2D();
  FVector Dir=Delta.GetSafeNormal2D();
  B->SetActorRotation(FRotator(0,Dir.Rotation().Yaw+180,0));
  FVector Side(-Dir.Y,Dir.X,0);
  FVector Move=Dir*(D>800?175.:0.)+Side*(110.*FMath::Sin(Clock*1.6+I));
  FHitResult Block;
  B->AddActorWorldOffset(Move*Dt,true,&Block);
  if(Block.bBlockingHit) B->AddActorWorldOffset(FVector::VectorPlaneProject(Move,Block.Normal)*Dt,true);
  Attack[I]-=Dt;
  if(D<2200&&Attack[I]<=0){
   Attack[I]=FMath::FRandRange(.95f,1.8f);
   FVector Origin=B->GetActorLocation()+FVector(0,0,60);
   FCollisionQueryParams Q(NAME_None,false,B); Q.AddIgnoredActor(this);
   if(!W->LineTraceTestByChannel(Origin,Eye,ECC_Visibility,Q)){
    HP=FMath::Max(0,HP-5); Hurt=.2f;
    DrawDebugLine(W,Origin,Eye-FVector(0,0,25),FColor::Red,false,.12f,0,2);
   }
  }
 }
 if(!Left||HP<=0||Clock<=0){
  Finish=2.5f; RP=FMath::Max(0,RP+(Left?-15:25));
  GConfig->SetInt(TEXT("ZeroStrike"),TEXT("Rating"),RP,GGameUserSettingsIni);
  GConfig->Flush(false,GGameUserSettingsIni);
 }
}
void AZSHud::DrawHUD(){
 Super::DrawHUD();
 auto* A=Cast<AZSRunner>(GetOwningPawn());
 if(!Canvas||!A) return;
 float W=Canvas->ClipX,H=Canvas->ClipY,X=W/2,Y=H/2,S=FMath::Clamp(W/1280.f,.65f,2.f);
 FLinearColor White=FLinearColor::White,Gold(1,.48,.09),Dark(.01,.025,.05,.87);
 DrawRect(Dark,0,0,W,46*S);
 DrawRect(Dark,0,H-56*S,W,56*S);
 auto Label=[&](FString T,float U,float V,FLinearColor C){
  DrawText(T,C,U,V,GEngine->GetMediumFont(),1.25f*S);
 };
 Label(TEXT("ZERO STRIKE   /   COURTYARD"),20*S,12*S,Gold);
 Label(FString::Printf(TEXT("%02d:%02d    /    %d LEFT"),int(A->Clock)/60,int(A->Clock)%60,A->Left),X-70*S,12*S,White);
 Label(FString::Printf(TEXT("%d RP"),A->RP),W-120*S,12*S,Gold);
 Label(FString::Printf(TEXT("HP   %d"),A->HP),20*S,H-46*S,White);
 DrawRect(Gold,20*S,H-18*S,2*S*A->HP,5*S);
 Label(FString::Printf(TEXT("%s    %d / %d"),Names[A->Slot],A->Rounds[A->Slot],Capacity[A->Slot]),W-310*S,H-40*S,White);
 for(int I:{-1,1}){
  DrawLine(X+4*I,Y,X+11*I,Y,White,2);
  DrawLine(X,Y+4*I,X,Y+11*I,White,2);
  if(A->Hit>0) for(int J:{-1,1}) DrawLine(X+6*I,Y+6*J,X+13*I,Y+13*J,Gold,3);
  if(A->Hurt>0) DrawRect(FLinearColor(1,0,0,.45),I<0?0:W-12,0,12,H);
 }
 if(A->Loading>0) Label(TEXT("RELOADING"),X-52*S,Y+40*S,Gold);
 if(A->Warmup){
  DrawRect(Dark,X-235*S,56*S,470*S,60*S);
  Label(TEXT("PRACTICE   /   ENTER TO START   /   5 SENTINELS"),X-210*S,63*S,Gold);
  Label(TEXT("WASD move    Shift sprint    Q dash    Space jump"),X-210*S,87*S,White);
 }
 Label(A->DashWait>0?FString::Printf(TEXT("DASH   %.1fs"),A->DashWait):FString(TEXT("Q   DASH READY")),X-70*S,H-40*S,Gold);
 if(A->Finish>0){
  DrawRect(Dark,X-170*S,Y-90*S,340*S,85*S);
  Label(FString::Printf(TEXT("%d / %d hits    %d%% accuracy"),A->Contacts,A->Attempts,100*A->Contacts/FMath::Max(A->Attempts,1)),X-118*S,Y-42*S,White);
 }
 if(A->Finish>0) Label(A->Left?TEXT("ROUND LOST"):TEXT("ROUND WON   +25 RP"),X-80*S,Y-70*S,Gold);
}


