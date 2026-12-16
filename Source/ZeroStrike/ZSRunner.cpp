#include "ZSRunner.h"
#include "ZSArena.h"
#include "ZSMode.h"
#include "ZSSentinel.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "DrawDebugHelpers.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ZSViewWeapon.h"
#include "ZSAudio.h"
#include "ZSMovement.h"
#include "Components/CapsuleComponent.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<float> CVarBob(TEXT("zs.move.Bob"),1.f,
 TEXT("Camera step bob, strafe lean and landing dip strength. 0 turns them off, 1 is the default."));

namespace {
constexpr float StepLength=190;  // cm of travel per footstep
}

AZSRunner::AZSRunner(const FObjectInitializer& ObjectInitializer)
 :Super(ObjectInitializer.SetDefaultSubobjectClass<UZSMovement>(ACharacter::CharacterMovementComponentName)){
 PrimaryActorTick.bCanEverTick=true;
 View=CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
 View->SetupAttachment(GetRootComponent());
 CamZ=StandEye-GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
 View->SetRelativeLocation(FVector(0,0,CamZ));
 View->bUsePawnControlRotation=true;
 auto* Move=GetCharacterMovement();
 // 560 cm/s at 1.43x gravity peaks at about 112 cm: enough to get onto the 1 m box stacks.
 Move->JumpZVelocity=560;
 Move->GravityScale=1.43f;
 Move->AirControl=.3f;  // enough steering to land on a ledge
 Move->MaxWalkSpeed=RunSpeed;
 Move->MaxWalkSpeedCrouched=CrouchSpeed;
 Move->SetCrouchedHalfHeight(60);
}

void AZSRunner::OnStartCrouch(float HalfHeightAdjust,float ScaledHalfHeightAdjust){
 Super::OnStartCrouch(HalfHeightAdjust,ScaledHalfHeightAdjust);
 // On the ground the capsule centre just dropped; hold the eyes where they were and let
 // UpdateCamera lower them smoothly. In the air the centre stays and the feet tuck up.
 if(GetCharacterMovement()->IsMovingOnGround()) CamZ+=ScaledHalfHeightAdjust;
}

bool AZSRunner::CanJumpInternal_Implementation() const{
 return JumpIsAllowedInternal();
}

void AZSRunner::OnEndCrouch(float HalfHeightAdjust,float ScaledHalfHeightAdjust){
 Super::OnEndCrouch(HalfHeightAdjust,ScaledHalfHeightAdjust);
 if(GetCharacterMovement()->IsMovingOnGround()) CamZ-=ScaledHalfHeightAdjust;
}

void AZSRunner::BeginPlay(){
 Super::BeginPlay();
 // AK-9 Vermillion view model (default rifle, slot 2). Until the mesh is imported, fall back
 // to the cosmetic sphere stand-in below; neither participates in collision.
 ViewWeapon=UZSViewWeapon::Attach(this,View);
 auto* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
 auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 if(!ViewWeapon && Sphere && Mat){
  Hands=NewObject<USceneComponent>(this,TEXT("Hands"));
  AddInstanceComponent(Hands);
  Hands->SetupAttachment(View);
  Hands->RegisterComponent();
  auto Part=[&](FVector P,FVector S,float Pitch,FLinearColor Color){
   auto* C=NewObject<UStaticMeshComponent>(this);
   AddInstanceComponent(C);
   C->SetupAttachment(Hands);
   C->SetStaticMesh(Sphere);
   C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
   C->SetCastShadow(false);
   C->SetRelativeLocation(P+FVector(36,16,-16));
   C->SetRelativeScale3D(S/100);
   C->SetRelativeRotation(FRotator(Pitch,0,0));
   auto* M=UMaterialInstanceDynamic::Create(Mat,C);
   M->SetVectorParameterValue(TEXT("Color"),Color);
   C->SetMaterial(0,M);
   C->ComponentTags.Add(TEXT("Vermillion"));
   C->RegisterComponent();
  };
  const FLinearColor Pearl(.85f,.81f,.78f), Black(.018f,.021f,.028f), Red(.65f,.012f,.035f);
  Part({0,0,0},{38,7,8},0,Black);
  Part({8,0,2},{34,8,5},5,Pearl);
  Part({15,0,-1},{30,8,2},-5,Red);
  Part({30,0,0},{24,4,4},0,Black);
  Part({32,0,1},{18,5,2},0,Red);
  Part({-16,0,0},{20,6,6},-8,Pearl);
  Part({-8,0,-7},{5,5,14},30,Black);
  Part({4,0,-8},{7,6,15},-22,Pearl);
  Part({5,0,-10},{4,6,12},-22,Red);
  for(float Side : {-1.f,1.f}){
   Part({0,Side*3.6f,0},{19,1.2f,2},8,Red);
   Part({-6,Side*3.7f,1},{5,1.5f,5},0,Red);
  }
 }

 if(auto* Mode=GetWorld()->GetAuthGameMode<AZSMode>()) Mode->BeginSession(this);
}

void AZSRunner::ResetForRound(){
 UnCrouch();
 SetActorLocation(Spawn);
 GetCharacterMovement()->StopMovementImmediately();
 if(Controller) Controller->SetControlRotation(FRotator::ZeroRotator);
 HP=100; DashWait=0; Cool=Loading=HitFlash=HurtFlash=0;
 Dip=DipVel=Spread=0; bWasFalling=false; FallSpeed=0;
 for(int I=0;I<2;I++) Rounds[I]=Gear[I]>=0?ZSWeapons::List[Gear[I]].Capacity:0;
 Slot=Gear[1]>=0?1:0;
}

void AZSRunner::SetLoadout(bool bWithRifle){
 Gear[0]=ZSWeapons::Sidewinder;
 Gear[1]=bWithRifle?ZSWeapons::Vermillion:-1;
 Shield=0;
 for(int I=0;I<2;I++) Rounds[I]=Gear[I]>=0?ZSWeapons::List[Gear[I]].Capacity:0;
 Slot=Gear[1]>=0?1:0;
 Loading=0;
}

void AZSRunner::GiveWeapon(int32 Id){
 if(Id<0||Id>=ZSWeapons::Count) return;
 const int32 S=ZSWeapons::List[Id].Primary?1:0;
 Gear[S]=Id; Rounds[S]=ZSWeapons::List[Id].Capacity;
 Slot=S; Loading=0; Cool=0;
 ZSAudio::StopReload(); ZSAudio::Equip(this);
}

void AZSRunner::ReceiveHit(int32 Damage){
 const int32 Soaked=FMath::Min(Shield,Damage);
 Shield-=Soaked;
 HP=FMath::Max(0,HP-(Damage-Soaked));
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

 // Main menu: the HUD draws it and handles clicks. Before the first pick the camera drifts
 // slowly as a backdrop; mid-game the view holds still.
 if(Mode->bMenuOpen){
  if(Mode->Play==EZSPlay::None){
   FRotator R=P->GetControlRotation().GetNormalized();
   R.Yaw+=Dt*4; R.Pitch=FMath::FInterpTo(R.Pitch,-3.,Dt,1.f);
   P->SetControlRotation(R);
  }
  return;
 }
 // Buy menu: a Slate widget with the mouse (ZSBuyMenu.h); it takes the keys while open.
 if(Mode->bBuyOpen) return;
 if(Tap(EKeys::Escape)||Tap(EKeys::M)){Mode->OpenMenu(); return;}
 if(Tap(EKeys::B)&&Mode->CanBuy()){Mode->OpenBuy(); return;}
 if(Tap(EKeys::F)&&Mode->InBuyPhase()) Mode->SkipBuy();  // ready up: start the round now

 // Look. Right mouse zooms and lowers sensitivity.
 float DX,DY; P->GetInputMouseDelta(DX,DY);
 bool Aim=Down(EKeys::RightMouseButton);
 float Sens=Aim?.075f:.135f;
 FRotator R=P->GetControlRotation().GetNormalized();
 R.Yaw+=DX*Sens; R.Pitch=FMath::Clamp(R.Pitch+DY*Sens,-83.,83.);
 P->SetControlRotation(R);
 View->SetFieldOfView(FMath::FInterpTo(View->FieldOfView,Aim?Gun().AimFov:85.f,Dt,14.f));

 // Move: run by default, Shift walks quietly, Ctrl or C crouches, aiming slows you a little.
 // The acceleration, friction and counter-strafe feel come from UZSMovement.
 auto* Move=GetCharacterMovement();
 const bool bWalk=Down(EKeys::LeftShift);
 const bool bCrouchKey=Down(EKeys::LeftControl)||Down(EKeys::C);
 if(bCrouchKey&&!bIsCrouched) Crouch();
 else if(!bCrouchKey&&bIsCrouched) UnCrouch();  // waits for headroom on its own
 Move->MaxWalkSpeed=(bWalk?WalkSpeed:RunSpeed)*(Aim?AimSpeedScale:1.f);
 Move->MaxWalkSpeedCrouched=CrouchSpeed*(Aim?AimSpeedScale:1.f);
 FRotator Flat(0,R.Yaw,0);
 AddMovementInput(Flat.Vector(),Down(EKeys::W)-Down(EKeys::S));
 AddMovementInput(Flat.RotateVector(FVector::RightVector),Down(EKeys::D)-Down(EKeys::A));
 if(Tap(EKeys::SpaceBar)&&CanJump()){Jump(); ZSAudio::Jump(this);}
 // Landing: thud louder the harder the fall, a camera dip, and a short loss of speed so
 // hopping isn't faster than running.
 bool bFalling=Move->IsFalling();
 if(bFalling) FallSpeed=FMath::Max(FallSpeed,float(-GetVelocity().Z));
 else if(bWasFalling){
  ZSAudio::Land(this,FallSpeed);
  DipVel-=FMath::Clamp(FallSpeed*.16f,0.f,150.f);
  if(FallSpeed>380){Move->Velocity.X*=.8f; Move->Velocity.Y*=.8f;}
  FallSpeed=0;
 }
 bWasFalling=bFalling;
 if(!Down(EKeys::SpaceBar)) StopJumping();

 // Movement inaccuracy: none below a third of a run, growing to the weapon's run spread at
 // full speed, and large in the air. Stopping (counter-strafing) brings it back to zero.
 {
  const float Speed=GetVelocity().Size2D();
  Spread=bFalling?Gun().AirSpread:Gun().RunSpread*FMath::Clamp((Speed-AccurateSpeed)/(RunSpeed-AccurateSpeed),0.f,1.f);
 }
 UpdateCamera(Dt,R);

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
 // Switch weapon (1 sidearm, 2 primary if you have one), reload by key or automatically when empty.
 if(Gear[Slot]<0) Slot=0;
 int Pick=Tap(EKeys::One)?0:Tap(EKeys::Two)&&Gear[1]>=0?1:Slot;
 if(Pick!=Slot){Slot=Pick; Loading=0; ZSAudio::StopReload(); ZSAudio::Equip(this);}
 TArray<UStaticMeshComponent*> Parts; GetComponents<UStaticMeshComponent>(Parts);
 for(auto* C:Parts) if(C->ComponentHasTag(TEXT("Vermillion"))) C->SetVisibility(Weapon()==ZSWeapons::Vermillion);
 const FZSWeapon& Held=Gun();
 if(Loading>0){
  Loading-=Dt;
  if(Loading<=0) Rounds[Slot]=Held.Capacity;
 }else if((Tap(EKeys::R)||!Rounds[Slot])&&Rounds[Slot]<Held.Capacity){Loading=ZSWeapons::ReloadSeconds; ZSAudio::Reload(this,Held.Sound);}

 // Fire a hitscan shot from the eyes.
 // (ModeAge: the click that picked a mode in the menu doesn't also fire a shot.)
 // Clicking while the magazine is being reloaded gives a dry trigger click.
 // No shooting during the buy phase, nor for a moment after the buy menu closes.
 const bool bTrigger=Mode->ModeAge>.25f&&Mode->BuyAge>.25f&&!Mode->InBuyPhase();
 if(Tap(EKeys::LeftMouseButton)&&bTrigger&&Loading>0) ZSAudio::Dry(this);
 if(Down(EKeys::LeftMouseButton)&&bTrigger&&Cool<=0&&Loading<=0&&Rounds[Slot]){
  Mode->Attempts++; Rounds[Slot]--; Cool=Held.Interval;
  ZSAudio::Shot(this,Held.Sound);
  UWorld* W=GetWorld();
  FVector Eye=EyeLocation();
  FHitResult H;
  const FVector Aimed=Spread>.01f?FMath::VRandCone(R.Vector(),FMath::DegreesToRadians(Spread)):R.Vector();
  if(W->LineTraceSingleByChannel(H,Eye,Eye+Aimed*ZSWeapons::Range,ECC_Visibility,FCollisionQueryParams(NAME_None,false,this))){
   DrawDebugLine(W,ViewWeapon&&Weapon()==ViewWeapon->WeaponSlot?ViewWeapon->MuzzleWorld():Eye+R.RotateVector(FVector(40,18,-17)),H.ImpactPoint,FColor::Orange,false,.055f,0,1.4f);
   if(auto* Bot=Cast<AZSSentinel>(H.GetActor())){
    Mode->Contacts++; HitFlash=.14f;
    bool bDown=Bot->TakeShot(Held.Damage,H.ImpactPoint,Mode->Warmup);
    ZSAudio::Hit(this,H.ImpactPoint.Z>AZSSentinel::HeadHeight,bDown);
    if(bDown) Mode->OnSentinelDown();
   }
  }
 }
}

// Camera feel: smooth crouch height, step bob with footsteps, landing dip and a slight lean
// into strafes. Positions move the camera component (the weapon follows); the small rolls and
// pitches go through the camera's additive offset so they never touch the aim itself.
void AZSRunner::UpdateCamera(float Dt,const FRotator& Look){
 Dt=FMath::Min(Dt,.05f);
 auto* Move=GetCharacterMovement();
 const float Scale=FMath::Max(0.f,CVarBob.GetValueOnGameThread());
 const float Half=GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
 CamZ=FMath::FInterpTo(CamZ,(bIsCrouched?CrouchEye:StandEye)-Half,Dt,13.f);

 // Steps: the bob and the footstep sounds share one phase, so a step lands on each dip.
 const FVector Vel=GetVelocity();
 const float Speed=Vel.Size2D();
 const bool Grounded=Move->IsMovingOnGround();
 if(Grounded&&Speed>20){
  const int32 Before=FMath::FloorToInt(StepPhase/PI);
  StepPhase+=Speed*Dt/StepLength*PI;
  if(FMath::FloorToInt(StepPhase/PI)!=Before&&Speed>LoudSpeed)
   ZSAudio::Footstep(this,FMath::GetMappedRangeValueClamped(FVector2f(LoudSpeed,RunSpeed),FVector2f(.55f,1.f),Speed));
 }else if(!Grounded) StepPhase=FMath::FloorToFloat(StepPhase/PI)*PI+PI*.5f;  // first step on landing comes half a stride later
 BobAmount=FMath::FInterpTo(BobAmount,Grounded?FMath::Clamp(Speed/RunSpeed,0.f,1.f):0.f,Dt,8.f);
 const float Bob=BobAmount*Scale;
 const float BobUp=Bob*.75f*(FMath::Abs(FMath::Sin(StepPhase))-.6f);
 const float BobSide=Bob*.35f*FMath::Cos(StepPhase);

 // Lean a fraction of a degree into a strafe.
 const FVector Right=FRotator(0,Look.Yaw,0).RotateVector(FVector::RightVector);
 Lean=FMath::FInterpTo(Lean,float(Vel|Right)/RunSpeed*.55f*Scale,Dt,7.f);

 // Landing dip: a damped spring kicked by the landing.
 const float K=180.f, Damp=19.f;
 DipVel+=(-K*Dip-Damp*DipVel)*Dt;
 Dip+=DipVel*Dt;
 Dip=FMath::Clamp(Dip,-9.f,3.f);
 const float DipShown=Dip*Scale;

 View->SetRelativeLocation(FVector(0,BobSide,CamZ+BobUp+DipShown));
 View->ClearAdditiveOffset();
 View->AddAdditiveOffset(FTransform(FRotator(DipShown*.25f,0,Lean+Bob*.2f*FMath::Cos(StepPhase))),0);

 // Stand-in rifle: lags behind fast turns and dips with the steps. (The imported AK-9 view
 // model animates itself in UZSViewWeapon.)
 if(Hands){
  const FRotator D=(Look-LastLook).GetNormalized();
  const FVector2D Target(FMath::Clamp(float(D.Yaw)/FMath::Max(Dt,.001f)*.01f,-3.f,3.f),FMath::Clamp(float(D.Pitch)/FMath::Max(Dt,.001f)*.01f,-3.f,3.f));
  HandSway=FMath::Vector2DInterpTo(HandSway,Target,Dt,9.f);
  Hands->SetRelativeLocationAndRotation(
   FVector(0,-HandSway.X*.8f+BobSide*.6f,-HandSway.Y*.5f+BobUp*.8f+DipShown*.4f),
   FRotator(HandSway.Y*.7f,HandSway.X*1.2f,BobSide*1.5f));
 }
 LastLook=Look;
}
