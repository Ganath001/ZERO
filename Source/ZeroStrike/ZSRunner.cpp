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

AZSRunner::AZSRunner(){
 PrimaryActorTick.bCanEverTick=true;
 View=CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
 View->SetupAttachment(GetRootComponent());
 View->SetRelativeLocation(FVector(0,0,82));
 View->bUsePawnControlRotation=true;
 // 560 cm/s at 1.43x gravity peaks at about 112 cm: enough to get onto the 1 m box stacks.
 GetCharacterMovement()->JumpZVelocity=560;
 GetCharacterMovement()->GravityScale=1.43f;
 GetCharacterMovement()->AirControl=.3f;  // enough steering to land on a ledge
}

void AZSRunner::BeginPlay(){
 Super::BeginPlay();
 // AK-9 Vermillion view model (default rifle, slot 2). Until the mesh is imported, fall back
 // to the cosmetic sphere stand-in below; neither participates in collision.
 ViewWeapon=UZSViewWeapon::Attach(this,View);
 auto* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
 auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 if(!ViewWeapon && Sphere && Mat){
  auto Part=[&](FVector P,FVector S,float Pitch,FLinearColor Color){
   auto* C=NewObject<UStaticMeshComponent>(this);
   AddInstanceComponent(C);
   C->SetupAttachment(View);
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
 SetActorLocation(Spawn);
 GetCharacterMovement()->StopMovementImmediately();
 if(Controller) Controller->SetControlRotation(FRotator::ZeroRotator);
 HP=100; DashWait=0; Cool=Loading=HitFlash=HurtFlash=0;
 for(int I=0;I<ZSWeapons::Count;I++) Rounds[I]=ZSWeapons::List[I].Capacity;
}

void AZSRunner::ReceiveHit(int32 Damage){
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
 if(Tap(EKeys::Escape)||Tap(EKeys::M)){Mode->OpenMenu(); return;}

 // Look. Right mouse zooms and lowers sensitivity.
 float DX,DY; P->GetInputMouseDelta(DX,DY);
 bool Aim=Down(EKeys::RightMouseButton);
 float Sens=Aim?.075f:.135f;
 FRotator R=P->GetControlRotation().GetNormalized();
 R.Yaw+=DX*Sens; R.Pitch=FMath::Clamp(R.Pitch+DY*Sens,-83.,83.);
 P->SetControlRotation(R);
 View->SetFieldOfView(FMath::FInterpTo(View->FieldOfView,Aim?48.f:85.f,Dt,14.f));

 // Move, sprint, jump.
 GetCharacterMovement()->MaxWalkSpeed=Aim?315:(Down(EKeys::LeftShift)?700:450);
 FRotator Flat(0,R.Yaw,0);
 AddMovementInput(Flat.Vector(),Down(EKeys::W)-Down(EKeys::S));
 AddMovementInput(Flat.RotateVector(FVector::RightVector),Down(EKeys::D)-Down(EKeys::A));
 if(Tap(EKeys::SpaceBar)&&CanJump()){Jump(); ZSAudio::Jump(this);}
 // Landing thud, louder the harder the fall.
 bool bFalling=GetCharacterMovement()->IsFalling();
 if(bFalling) FallSpeed=FMath::Max(FallSpeed,float(-GetVelocity().Z));
 else if(bWasFalling){ZSAudio::Land(this,FallSpeed); FallSpeed=0;}
 bWasFalling=bFalling;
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
 if(Pick!=Slot){Slot=Pick; Loading=0; ZSAudio::StopReload(); ZSAudio::Equip(this);}
 TArray<UStaticMeshComponent*> Parts; GetComponents<UStaticMeshComponent>(Parts);
 for(auto* C:Parts) if(C->ComponentHasTag(TEXT("Vermillion"))) C->SetVisibility(Slot==1);
 const FZSWeapon& Gun=ZSWeapons::List[Slot];
 if(Loading>0){
  Loading-=Dt;
  if(Loading<=0) Rounds[Slot]=Gun.Capacity;
 }else if((Tap(EKeys::R)||!Rounds[Slot])&&Rounds[Slot]<Gun.Capacity){Loading=ZSWeapons::ReloadSeconds; ZSAudio::Reload(this,Slot);}

 // Fire a hitscan shot from the eyes.
 // (ModeAge: the click that picked a mode in the menu doesn't also fire a shot.)
 // Clicking while the magazine is being reloaded gives a dry trigger click.
 if(Tap(EKeys::LeftMouseButton)&&Mode->ModeAge>.25f&&Loading>0) ZSAudio::Dry(this);
 if(Down(EKeys::LeftMouseButton)&&Mode->ModeAge>.25f&&Cool<=0&&Loading<=0&&Rounds[Slot]){
  Mode->Attempts++; Rounds[Slot]--; Cool=Gun.Interval;
  ZSAudio::Shot(this,Slot);
  UWorld* W=GetWorld();
  FVector Eye=EyeLocation();
  FHitResult H;
  if(W->LineTraceSingleByChannel(H,Eye,Eye+R.Vector()*ZSWeapons::Range,ECC_Visibility,FCollisionQueryParams(NAME_None,false,this))){
   DrawDebugLine(W,ViewWeapon&&Slot==ViewWeapon->WeaponSlot?ViewWeapon->MuzzleWorld():Eye+R.RotateVector(FVector(40,18,-17)),H.ImpactPoint,FColor::Orange,false,.055f,0,1.4f);
   if(auto* Bot=Cast<AZSSentinel>(H.GetActor())){
    Mode->Contacts++; HitFlash=.14f;
    bool bDown=Bot->TakeShot(Gun.Damage,H.ImpactPoint,Mode->Warmup);
    ZSAudio::Hit(this,H.ImpactPoint.Z>AZSSentinel::HeadHeight,bDown);
    if(bDown) Mode->OnSentinelDown();
   }
  }
 }
}
