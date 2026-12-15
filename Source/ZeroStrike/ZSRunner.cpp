#include "ZSRunner.h"
#include "ZSArena.h"
#include "ZSMode.h"
#include "ZSSentinel.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "DrawDebugHelpers.h"
#include "Misc/ConfigCacheIni.h"

AZSRunner::AZSRunner(){
 PrimaryActorTick.bCanEverTick=true;
 View=CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
 View->SetupAttachment(GetRootComponent());
 View->SetRelativeLocation(FVector(0,0,82));
 View->bUsePawnControlRotation=true;
 GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch=true;
 auto* Move=GetCharacterMovement();
 Move->MaxAcceleration=5200;
 Move->GroundFriction=7;
 Move->BrakingDecelerationWalking=4600;
 Move->MaxWalkSpeedCrouched=240;
 Move->AirControl=.28f;
 View->SetFieldOfView(HipFOV);
 GetCharacterMovement()->JumpZVelocity=500;
 GetCharacterMovement()->GravityScale=1.43f;
}

void AZSRunner::BeginPlay(){
 Super::BeginPlay();
 GConfig->GetFloat(TEXT("ZeroStrike"),TEXT("Sensitivity"),Sensitivity,GGameUserSettingsIni);
 GConfig->GetFloat(TEXT("ZeroStrike"),TEXT("FOV"),HipFOV,GGameUserSettingsIni);
 GConfig->GetBool(TEXT("ZeroStrike"),TEXT("Motion"),Motion,GGameUserSettingsIni);
 if(auto* Mode=GetWorld()->GetAuthGameMode<AZSMode>()) Mode->BeginSession(this);
}

void AZSRunner::ResetForRound(){
 SetActorLocation(ZSArena::PlayerStart);
 GetCharacterMovement()->StopMovementImmediately();
 if(Controller) Controller->SetControlRotation(FRotator::ZeroRotator);
 UnCrouch(); StopJumping();
 HP=100; DashWait=0; Cool=Loading=HitFlash=HurtFlash=0;
 for(int I=0;I<ZSWeapons::Count;I++) Rounds[I]=ZSWeapons::List[I].Capacity;
}

void AZSRunner::ReceiveHit(int32 Damage){
 if(auto* M=GetWorld()->GetAuthGameMode<AZSMode>()) Damage=M->Drill.Absorb(Damage);
 HP=FMath::Max(0,HP-Damage);
 HurtFlash=.2f;
}

FVector AZSRunner::EyeLocation() const {
 return View->GetComponentLocation();
}

void AZSRunner::Tick(float Dt){
 Super::Tick(Dt);
 auto* P=Cast<APlayerController>(Controller);
 auto* Mode=GetWorld()->GetAuthGameMode<AZSMode>();
 if(!P||!Mode||Mode->IsShowingResult()) return;
 auto Down=[P](FKey K){return P->IsInputKeyDown(K);};
 auto Tap=[P](FKey K){return P->WasInputKeyJustPressed(K);};

 // Look. Right mouse zooms and lowers sensitivity.
 float DX,DY; P->GetInputMouseDelta(DX,DY);
 bool Aim=Down(EKeys::RightMouseButton);
 if(Tap(EKeys::Equals)||Tap(EKeys::Hyphen)||Tap(EKeys::LeftBracket)||Tap(EKeys::RightBracket)||Tap(EKeys::V)){
  Sensitivity=FMath::Clamp(Sensitivity+.005f*(int(Tap(EKeys::Equals))-int(Tap(EKeys::Hyphen))),.025f,.35f);
  HipFOV=FMath::Clamp(HipFOV+2.f*(int(Tap(EKeys::RightBracket))-int(Tap(EKeys::LeftBracket))),80.f,110.f);
  if(Tap(EKeys::V)) Motion=!Motion;
  GConfig->SetFloat(TEXT("ZeroStrike"),TEXT("Sensitivity"),Sensitivity,GGameUserSettingsIni);
  GConfig->SetFloat(TEXT("ZeroStrike"),TEXT("FOV"),HipFOV,GGameUserSettingsIni);
  GConfig->SetBool(TEXT("ZeroStrike"),TEXT("Motion"),Motion,GGameUserSettingsIni);
  GConfig->Flush(false,GGameUserSettingsIni);
 }
 const float Sens=Sensitivity*(Aim?.62f:1.f);
 FRotator R=P->GetControlRotation().GetNormalized();
 R.Yaw+=DX*Sens; R.Pitch=FMath::Clamp(R.Pitch+DY*Sens,-83.,83.);
 P->SetControlRotation(R);
 auto* Move=GetCharacterMovement();
 const float Stride=FMath::Clamp(float(GetVelocity().Size2D()/500.),0.f,1.3f);
 Phase+=Dt*Stride*13.f;
 Bob=FMath::Lerp(Bob,Motion&&Move->IsMovingOnGround()&&!Aim?Stride:0.f,1.f-FMath::Exp(-14*Dt));
 EyeHeightOffset=FMath::Lerp(EyeHeightOffset,bIsCrouched?38.f:82.f,1.f-FMath::Exp(-20*Dt));
 View->SetRelativeLocation(FVector(0,0,EyeHeightOffset+Bob*FMath::Sin(Phase)*1.15f));
 View->SetFieldOfView(FMath::Lerp(View->FieldOfView,Aim?62.f:HipFOV,1.f-FMath::Exp(-17*Dt)));

 if(Mode->Drill.Buy>0)return;
 // Move, sprint, jump.
 GetCharacterMovement()->MaxWalkSpeed=Aim?315:(Down(EKeys::LeftShift)?700:450);
 if(Down(EKeys::LeftControl)) Crouch(); else UnCrouch();
 FRotator Flat(0,R.Yaw,0);
 AddMovementInput(Flat.Vector(),Down(EKeys::W)-Down(EKeys::S));
 AddMovementInput(Flat.RotateVector(FVector::RightVector),Down(EKeys::D)-Down(EKeys::A));
 if(Tap(EKeys::SpaceBar)) Jump();
 if(!Down(EKeys::SpaceBar)) StopJumping();

 // Dash in the movement direction, or forward when standing still.
 DashWait=FMath::Max(0.f,DashWait-Dt);
 if(Tap(EKeys::Q)&&DashWait<=0){
  FVector Direction=GetPendingMovementInputVector().GetSafeNormal2D();
  if(Direction.IsNearlyZero()) Direction=Flat.Vector();
  LaunchCharacter(Direction*1550+FVector(0,0,115),true,true);
  DashWait=DashCooldown;
 }

 // Enter leaves practice and starts the first real round.
 if(Mode->Warmup&&Tap(EKeys::Enter)){
  Mode->StartMatch();
  return;
 }
 Cool-=Dt; HitFlash-=Dt; HurtFlash-=Dt;

 // Switch weapon, reload by key or automatically when empty.
 int Pick=Tap(EKeys::One)?0:Tap(EKeys::Two)?1:Tap(EKeys::Three)?2:Slot;
 if(Pick!=Slot){Slot=Pick; Loading=0;}
 const FZSWeapon& Gun=ZSWeapons::List[Slot];
 if(Loading>0){
  Loading-=Dt;
  if(Loading<=0) Rounds[Slot]=Gun.Capacity;
 }else if((Tap(EKeys::R)||!Rounds[Slot])&&Rounds[Slot]<Gun.Capacity) Loading=ZSWeapons::ReloadSeconds;

 // Fire a hitscan shot from the eyes.
 if(Down(EKeys::LeftMouseButton)&&Cool<=0&&Loading<=0&&Rounds[Slot]){
  Mode->Attempts++; Rounds[Slot]--; Cool=Gun.Interval;
  UWorld* W=GetWorld();
  FVector Eye=EyeLocation();
  FHitResult H;
  if(W->LineTraceSingleByChannel(H,Eye,Eye+R.Vector()*ZSWeapons::Range,ECC_Visibility,FCollisionQueryParams(NAME_None,false,this))){
   DrawDebugLine(W,Eye+R.RotateVector(FVector(40,18,-17)),H.ImpactPoint,FColor::Orange,false,.055f,0,1.4f);
   if(auto* Bot=Cast<AZSSentinel>(H.GetActor())){
    Mode->Contacts++; HitFlash=.14f;
    if(Bot->TakeShot(Gun.Damage,H.ImpactPoint,Mode->Warmup)) Mode->OnSentinelDown();
   }
  }
 }
}

