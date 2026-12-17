#include "ZSRunner.h"
#include "ZSVfx.h"
#include "ZSGrenade.h"
#include "ZSScreenFx.h"
#include "ZSForms.h"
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
#include "ZSSettings.h"
#include "ZSSplit.h"
#include "ZSEcho.h"
#include "Components/CapsuleComponent.h"
#include "HAL/IConsoleManager.h"
#include "ZSNet.h"
#include "ZSNetMatch.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/PlayerState.h"
#include "EngineUtils.h"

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
 // 630 cm/s at 1.8x gravity peaks at about 112 cm (enough for the 1 m box stacks) but is
 // back on the ground in about 0.71 s instead of 0.8 s: a short, snappy hop like Valorant's.
 Move->JumpZVelocity=630;
 Move->GravityScale=1.8f;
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
 SetupLegs();
 ScreenFx=NewObject<UZSScreenFx>(this,TEXT("ScreenFx"));
 AddInstanceComponent(ScreenFx);
 ScreenFx->RegisterComponent();
 Smokes=ZSVfxRules::FUtility::Smokes; Flashes=ZSVfxRules::FUtility::Flashes;
 // Use the complete Field set when available. Keep legacy art as a fallback
 // for incomplete installations.
 bool HasFieldArt=false;
 auto* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
 auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 // Hands: the shared presentation pivot (moved in UpdateCamera).
 if(Mat){
  Hands=NewObject<USceneComponent>(this,TEXT("Hands"));
  AddInstanceComponent(Hands);
  Hands->SetupAttachment(View);
  Hands->RegisterComponent();
  if(LoadObject<UStaticMesh>(nullptr,UZSViewWeapon::MeshPath,nullptr,LOAD_NoWarn|LOAD_Quiet))
   ViewWeapon=UZSViewWeapon::Attach(this,View);
  HasFieldArt=BuildFieldModels();
  if(!HasFieldArt){
   if(!ViewWeapon) ViewWeapon=UZSViewWeapon::Attach(this,View);
   BuildPlaceholderGuns(Mat);
  }
 }
 if(!HasFieldArt && !ViewWeapon && Sphere && Mat && Hands){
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
  const FLinearColor Pearl(.85f,.81f,.78f), Black(.018f,.021f,.028f), Red(.75f,.52f,.18f);  // gold trim on the Gold Striker stand-in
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

 const bool bNet=UZSNet::IsOnline(this);
 // Body swap and grenades are solo-only for now: their actors aren't networked yet.
 Split=UZSSplit::Attach(this);  // online too: everyone's body 2 shows on every machine (OnRep_NetEcho)
 if(bNet){
  // Online, shots trace the Visibility channel against other players' capsules.
  GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
  // Build the level here as soon as any body appears, so nobody stands on nothing.
  if(auto* Mode=AZSMode::Find(this)) Mode->BuildWorld();
 }else if(auto* Mode=AZSMode::Find(this)) Mode->BeginSession(this);
 // (Online, the player you control starts the session from Tick, once the game knows it's
 // yours: on the host every player's body begins play before it is handed to its owner.)
}

// Placeholder view models for every gun that has no real model yet (all but the AK-9, whose
// imported mesh is UZSViewWeapon). Built from engine cubes, one shape per class, so each gun
// reads differently in hand: pistols short with a grip, the SMG compact, rifles long with a
// magazine and stock, snipers longer still with a scope. Only the gun in hand is visible.
void AZSRunner::BuildPlaceholderGuns(UMaterialInterface* Mat){
 UStaticMesh* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
 if(!Cube||!Hands) return;
 PlaceholderGuns.SetNum(ZSWeapons::Count);
 PlaceholderSights.Init(FVector::ZeroVector,ZSWeapons::Count);
 struct FLook {FLinearColor Body, Dark, Accent; float Scale;};
 const FLinearColor Black(.02f,.022f,.026f), Gunmetal(.09f,.095f,.1f);
 const FLook Looks[ZSWeapons::Count]={
  {Gunmetal,Black,FLinearColor(.5f,.5f,.48f),1.f},                       // Sidewinder
  {FLinearColor(.4f,.41f,.42f),Black,FLinearColor(.6f,.35f,.08f),1.18f},  // Hornet
  {FLinearColor(.06f,.07f,.075f),Black,FLinearColor(.1f,.7f,.55f),1.f},   // Wasp
  {FLinearColor(.16f,.17f,.1f),Black,FLinearColor(.3f,.28f,.2f),1.f},     // Ranger
  {Gunmetal,Black,FLinearColor(.65f,.02f,.04f),1.f},                      // AK-9 (only if not imported)
  {FLinearColor(.36f,.3f,.2f),Black,Gunmetal,1.f},                        // Needle
  {Black,Gunmetal,FLinearColor(.7f,.5f,.12f),1.f},                        // Longshot
 };
 for(int32 Id=0;Id<ZSWeapons::Count;++Id){
  // The AK-9 has its real model, or the sphere stand-in below when that isn't imported.
  if(Id==ZSWeapons::Vermillion) continue;
  const FLook& L=Looks[Id];
  auto* Root=NewObject<USceneComponent>(this);
  AddInstanceComponent(Root);
  Root->SetupAttachment(Hands);
  // Pistols sit closer; the Needle's barrel is shorter than the Longshot's.
  const bool Side=!ZSWeapons::List[Id].Primary;
  Root->SetRelativeLocation(Side?FVector(39,12,-9):FVector(43,14,-12));
  Root->SetRelativeScale3D(FVector(Id==5?.85f:L.Scale,L.Scale,L.Scale));
  Root->RegisterComponent();
  float SightTop=0;   // top of the sights in gun space, filled below
  // Use the project's imported sidearm artwork when present.
  UStaticMesh* Art=Side?LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Pistol/Meshes/SM_Pistol.SM_Pistol"),nullptr,LOAD_NoWarn|LOAD_Quiet):nullptr;
  if(Art){
   auto* Display=NewObject<UStaticMeshComponent>(this);
   AddInstanceComponent(Display);
   Display->SetupAttachment(Root);
   Display->SetStaticMesh(Art);
   Display->SetCollisionEnabled(ECollisionEnabled::NoCollision);
   Display->SetCastShadow(false);
   const FBox Bounds=Art->GetBoundingBox();
   const FVector Extent=Bounds.GetSize();
   const double ArtScale=23./FMath::Max(1.,FMath::Max(Extent.X,Extent.Y));
   const FRotator Alignment(0,Extent.Y>Extent.X?-90:0,0);
   Display->SetRelativeScale3D(FVector(ArtScale));
   Display->SetRelativeRotation(Alignment);
   Display->SetRelativeLocation(FVector(1,0,-2)-Alignment.RotateVector(Bounds.GetCenter()*ArtScale));
   Display->RegisterComponent();
   SightTop=-2+Extent.Z*ArtScale*.5f;
  }else for(const FZSGunPart& B:ZSWeapons::Shape(Id)){
   SightTop=FMath::Max(SightTop,B.Z+B.H*.5f);
   auto* C=NewObject<UStaticMeshComponent>(this);
   AddInstanceComponent(C);
   C->SetupAttachment(Root);
   C->SetStaticMesh(Cube);
   C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
   C->SetCastShadow(false);
   C->SetRelativeLocation(FVector(B.X,B.Y,B.Z));
   C->SetRelativeRotation(FRotator(B.Pitch,0,0));
   C->SetRelativeScale3D(FVector(B.L,B.W,B.H)/100);
   auto* M=UMaterialInstanceDynamic::Create(Mat,C);
   M->SetVectorParameterValue(TEXT("Color"),B.Tone==0?L.Body:B.Tone==1?L.Dark:L.Accent);
   C->SetMaterial(0,M);
   C->RegisterComponent();
  }
  // Aim point: just over the sights, or the scope's centre line on snipers.
  const bool bScope=ZSWeapons::Shape(Id).GetData()==ZSWeapons::SniperShape&&!Art;
  const FVector S=Root->GetRelativeScale3D();
  PlaceholderSights[Id]=Root->GetRelativeLocation()+FVector(0,0,(bScope?7.5f:SightTop+.25f)*S.Z);
  ZSAttachGloves(this,Root,Side);
  Root->SetVisibility(false,true);
  PlaceholderGuns[Id]=Root;
 }
}

void AZSRunner::ResetForRound(){
 UnCrouch();
 SetActorLocation(Spawn);
 GetCharacterMovement()->StopMovementImmediately();
 KickHeight=KickSpeed=0;
 if(Controller) Controller->SetControlRotation(FRotator::ZeroRotator);
 HP=100; DashWait=0; Cool=Loading=HitFlash=HurtFlash=0;
 Dip=DipVel=Spread=0; bWasFalling=false; FallSpeed=0;
 for(int I=0;I<2;I++) Rounds[I]=Gear[I]>=0?ZSWeapons::List[Gear[I]].Capacity:0;
 Slot=Gear[1]>=0?1:0;
 if(Split) Split->ResetRound();  // body 2 is taken back; both bodies are fresh
 // Fresh utility, clean screen; last round's smoke, debris and bullet holes are cleared.
 Smokes=ZSVfxRules::FUtility::Smokes; Flashes=ZSVfxRules::FUtility::Flashes; UtilityWait=0;
 if(ScreenFx) ScreenFx->Reset();
 if(AZSVfx* Fx=AZSVfx::Get(this)) Fx->ClearAll();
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

void AZSRunner::ReceiveHit(int32 Damage,int32 SourceSlot,AActor* From){
 if(UZSNet::IsOnline(this)){
  // Online the host applies bot hits; health replicates (OnRep_HP shows the hurt on screen).
  if(!HasAuthority()||HP<=0) return;
  const int32 Soaked=FMath::Min(Shield,Damage);
  Shield-=Soaked;
  const int32 Before=HP;
  HP=FMath::Max(0,HP-(Damage-Soaked));
  if(HP<=0&&HostEscapeDeath()) return;  // into body 2
  if(IsLocallyControlled()) OnRep_HP(Before);
  if(HP<=0){
   const AZSSentinel* Bot=Cast<AZSSentinel>(From);
   ServerDie(AZSNetMatch::BotName(Bot),AZSNetMatch::TeamOf(Bot),false);
  }
  return;
 }
 const int32 Soaked=FMath::Min(Shield,Damage);
 Shield-=Soaked;
 HP=FMath::Max(0,HP-(Damage-Soaked));
 HurtFlash=.2f;
 if(ScreenFx) ScreenFx->Hurt(FMath::Clamp(Damage/20.f,.35f,1.f));
 // A lethal hit with body 2 standing: you warp into it and this body is gone for the round.
 if(HP<=0&&Split) if(const int32 Arrive=Split->EscapeDeath()) HP=Arrive;
 if(auto* Game=GetWorld()->GetAuthGameMode<AZSMode>()) Game->Impact.Hit(SourceSlot,0,HP<=0);
}

FVector AZSRunner::EyeLocation() const {
 return View->GetComponentLocation();
}

void AZSRunner::Tick(float Dt){
 Super::Tick(Dt);
 if(UZSNet::IsOnline(this)){
  if(HasAuthority()) ServerTick(Dt);
  if(!IsLocallyControlled()){RemoteTick(Dt); return;}
 }
 auto* P=Cast<APlayerController>(Controller);
 auto* Mode=AZSMode::Find(this);
 if(P&&Mode&&Mode->Player!=this&&IsLocallyControlled()) Mode->BeginSession(this);
 if(Mode&&Mode->IsOnline()) SendKit();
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
 // Down in a round where the bomb is planted: the round plays out without you.
 // Online: watch a teammate until the respawn.
 if(HP<=0){if(Mode->IsOnline()) UpdateSpectate(P,Dt); return;}
 if(SpecCam) StopSpectate(P);
 // Bomb (AZSMode::UpdateUse, ZSBomb.h): hold E inside site A or B to plant it when attacking,
 // or at the planted bomb to defuse it when defending. Meanwhile you can't move, jump, dash or
 // shoot; letting go starts a plant over (a defuse keeps its half-way checkpoint). G drops it.
 if(Mode->IsOnline()){
  // Online Competitive (ZSNetMatch): the host runs the bomb; we tell it when E changes, and
  // stand still while it says we're the one planting or defusing.
  const bool bHeld=Down(EKeys::E)&&GetCharacterMovement()->IsMovingOnGround();
  if(bHeld!=bSentUse){bSentUse=bHeld; ServerSetUse(bHeld);}
  const AZSNetMatch* Match=AZSNetMatch::Get(this);
  bPlanting=bHeld&&Match&&Match->bComp&&Match->UsingRunner.Get()==this;
  if(Tap(EKeys::G)&&Match&&Match->IsCarrier(this)) ServerDropBomb();
 }else{
  bPlanting=Mode->UpdateUse(Dt,Down(EKeys::E)&&GetCharacterMovement()->IsMovingOnGround());
  if(Tap(EKeys::G)) Mode->DropBomb();
 }

 // Look. Right mouse zooms and lowers sensitivity.
 float DX,DY; P->GetInputMouseDelta(DX,DY);
 // Team pings (online, on a team). While the Z wheel is open the mouse picks, it doesn't look.
 PingWait=FMath::Max(0.f,PingWait-Dt);
 if(Mode->IsOnline()&&Team<=1){
  auto AimPoint=[&]{
   FHitResult H; FCollisionQueryParams Q(NAME_None,false,this);
   const FVector From=View->GetComponentLocation(),To=From+P->GetControlRotation().Vector()*6000;
   return GetWorld()->LineTraceSingleByChannel(H,From,To,ECC_Visibility,Q)?H.ImpactPoint:To;
  };
  if(Tap(EKeys::MiddleMouseButton)&&PingWait<=0){ServerPing(AimPoint(),0); PingWait=.5f;}
  if(Down(EKeys::Z)){
   if(!bPingWheel){bPingWheel=true; WheelDir=FVector2D::ZeroVector;}
   WheelDir+=FVector2D(DX,DY);
   if(WheelDir.Size()>60) WheelDir=WheelDir.GetSafeNormal()*60;
   DX=DY=0;
  }else if(bPingWheel){
   bPingWheel=false;
   const int32 Kind=PingChoice();
   if(Kind>=0&&PingWait<=0){ServerPing(Kind==2?GetActorLocation()-FVector(0,0,80):AimPoint(),uint8(Kind)); PingWait=.5f;}
  }
 }else bPingWheel=false;
 bool Aim=Down(EKeys::RightMouseButton);
 // Sensitivity and invert Y come from the settings page (ZSSettings.h, zs.input.*).
 float Sens=(Aim?.075f:.135f)*ZSSettings::MouseScale();
 if(ZSSettings::InvertY()) DY=-DY;
 FRotator R=P->GetControlRotation().GetNormalized();
 // Apply only the change in recoil, so recovery preserves mouse corrections.
 const float KickDt=FMath::Min(Dt,.075f), Decay=FMath::Exp(-15.f*KickDt);
 const float Offset=(KickSpeed+15.f*KickHeight)*KickDt;
 const float NextKick=(KickHeight+Offset)*Decay;
 KickSpeed=(KickSpeed-15.f*Offset)*Decay;
 R.Yaw+=DX*Sens; R.Pitch=FMath::Clamp(R.Pitch+DY*Sens+NextKick-KickHeight,-83.,83.);
 KickHeight=NextKick;
 P->SetControlRotation(R);
 View->SetFieldOfView(FMath::FInterpTo(View->FieldOfView,Aim?Gun().AimFov:85.f,Dt,14.f));

 // Move: run by default, Shift walks quietly, Ctrl or C crouches, aiming slows you a little.
 // The acceleration, friction and counter-strafe feel come from UZSMovement.
 auto* Move=GetCharacterMovement();
 const bool bWalk=Down(EKeys::LeftShift);
 const bool bCrouchKey=Down(EKeys::LeftControl)||Down(EKeys::C);
 if(bCrouchKey&&!bIsCrouched) Crouch();
 else if(!bCrouchKey&&bIsCrouched) UnCrouch();  // waits for headroom on its own
 // UZSMovement turns these into the top speed (and sends them to the host online).
 if(auto* ZMove=Cast<UZSMovement>(Move)){ZMove->bWantsWalk=bWalk; ZMove->bWantsAim=Aim;}
 else{Move->MaxWalkSpeed=(bWalk?WalkSpeed:RunSpeed)*(Aim?AimSpeedScale:1.f); Move->MaxWalkSpeedCrouched=CrouchSpeed*(Aim?AimSpeedScale:1.f);}
 FRotator Flat(0,R.Yaw,0);
 const float Free=bPlanting?0.f:1.f;  // input only: planting holds you still
 AddMovementInput(Flat.Vector(),Free*(Down(EKeys::W)-Down(EKeys::S)));
 AddMovementInput(Flat.RotateVector(FVector::RightVector),Free*(Down(EKeys::D)-Down(EKeys::A)));
 if(!bPlanting&&Tap(EKeys::SpaceBar)&&CanJump()){Jump(); ZSAudio::Jump(this);}
 // Landing: thud louder the harder the fall, a camera dip, and a short loss of speed so
 // hopping isn't faster than running.
 bool bFalling=Move->IsFalling();
 if(bFalling) FallSpeed=FMath::Max(FallSpeed,float(-GetVelocity().Z));
 else if(bWasFalling){
  ZSAudio::Land(this,FallSpeed);
  DipVel-=FMath::Clamp(FallSpeed*.16f,0.f,150.f);
  // (Offline only: online the host would undo a change it can't see.)
  if(FallSpeed>380&&!Mode->IsOnline()){Move->Velocity.X*=.8f; Move->Velocity.Y*=.8f;}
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
 if(!bPlanting&&Tap(EKeys::Q)&&DashWait<=0){
  FVector Direction=GetPendingMovementInputVector().GetSafeNormal2D();
  if(Direction.IsNearlyZero()) Direction=Flat.Vector();
  LaunchCharacter(Direction*1550+FVector(0,0,115),true,true);
  if(Mode->IsRoundLive())Mode->Impact.Use(0);
  if(Mode->IsOnline()&&!HasAuthority()) ServerDash(Direction);  // the host dashes you too
  DashWait=DashCooldown;
 }

 // Utility: 4 throws a smoke, 5 a flashbang (not while planting or in the buy phase).
 UtilityWait=FMath::Max(0.f,UtilityWait-Dt);
 // Online: not in the lobby, nor outside a live Competitive round.
 const AZSNetMatch* UtilMatch=Mode->IsOnline()?AZSNetMatch::Get(this):nullptr;
 const bool bUtilBlocked=UtilMatch&&!UtilMatch->IsLive();
 if(!bPlanting&&!Mode->InBuyPhase()&&!bUtilBlocked&&UtilityWait<=0){
  if(Tap(EKeys::Four)) ThrowUtility(true);
  else if(Tap(EKeys::Five)) ThrowUtility(false);
 }

 // Enter leaves practice and starts the first real round.
 if(Mode->Warmup&&Tap(EKeys::Enter)){
  Mode->StartMatch();
  return;
 }
 Cool-=Dt; HitFlash-=Dt; HurtFlash-=Dt;
 if(Tracer&&TracerLife>0&&(TracerLife-=Dt)<=0) Tracer->SetVisibility(false);

 // Switch weapon, reload by key or automatically when empty.
 // Switch weapon (1 sidearm, 2 primary if you have one), reload by key or automatically when empty.
 if(Gear[Slot]<0) Slot=0;
 int Pick=Tap(EKeys::One)?0:Tap(EKeys::Two)&&Gear[1]>=0?1:Slot;
 if(Pick!=Slot){Slot=Pick; Loading=0; ZSAudio::StopReload(); ZSAudio::Equip(this);}
 // Show the model of the gun in hand, only when it changes (not every frame).
 if(Weapon()!=ShownWeapon){
  ShownWeapon=Weapon();
  TArray<UStaticMeshComponent*> Parts; GetComponents<UStaticMeshComponent>(Parts);
  for(auto* C:Parts) if(C->ComponentHasTag(TEXT("Vermillion"))) C->SetVisibility(ShownWeapon==ZSWeapons::Vermillion);
  for(int32 I=0;I<PlaceholderGuns.Num();++I)
   if(USceneComponent* G=PlaceholderGuns[I]) G->SetVisibility(I==ShownWeapon,true);
 }
 const FZSWeapon& Held=Gun();
 if(Loading>0){
  Loading-=Dt;
  if(Loading<=0) Rounds[Slot]=Held.Capacity;
 }else if((Tap(EKeys::R)||!Rounds[Slot])&&Rounds[Slot]<Held.Capacity){Loading=ZSWeapons::ReloadSeconds; ZSAudio::Reload(this,Held.Sound);}

 // Fire a hitscan shot from the eyes.
 // (ModeAge: the click that picked a mode in the menu doesn't also fire a shot.)
 // Clicking while the magazine is being reloaded gives a dry trigger click.
 // No shooting during the buy phase, nor for a moment after the buy menu closes.
 const bool bTrigger=Mode->ModeAge>.25f&&Mode->BuyAge>.25f&&!Mode->InBuyPhase()&&!bPlanting
  &&!(Split&&Split->Rules.Phase==1);  // no shots during a body swap's wind-up
 if(Tap(EKeys::LeftMouseButton)&&bTrigger&&Loading>0) ZSAudio::Dry(this);
 if(Down(EKeys::LeftMouseButton)&&bTrigger&&Cool<=0&&Loading<=0&&Rounds[Slot]){
  Mode->Attempts++; Rounds[Slot]--; Cool=Held.Interval;
  KickSpeed+=Aim?12.f:18.f;
  ZSAudio::Shot(this,Held.Sound);
  UWorld* W=GetWorld();
  FVector Eye=EyeLocation();
  FHitResult H;
  const FVector Aimed=Spread>.01f?FMath::VRandCone(R.Vector(),FMath::DegreesToRadians(Spread)):R.Vector();
  // Effects (ZSVfx.h): muzzle flash, a spent case, a tracer streak, and the impact below.
  const FVector Muzzle=ViewWeapon&&Weapon()==ViewWeapon->WeaponSlot?ViewWeapon->MuzzleWorld():Eye+R.RotateVector(FVector(40,18,-17));
  const bool bHit=W->LineTraceSingleByChannel(H,Eye,Eye+Aimed*ZSWeapons::Range,ECC_Visibility,FCollisionQueryParams(NAME_None,false,this));
  AZSVfx* Fx=AZSVfx::Get(this);
  if(Fx){
   const FVector Fwd=R.Vector(), Side=FRotationMatrix(R).GetScaledAxis(EAxis::Y), Up=FRotationMatrix(R).GetScaledAxis(EAxis::Z);
   const float Size=Held.Sound==0?.62f:Held.Sound==2?.95f:.8f;  // first person: smaller than a bot's
   const FLinearColor Tint=Weapon()==ZSWeapons::Vermillion?FLinearColor(1,.68f,.28f):FLinearColor(1,.78f,.52f);
   Fx->MuzzleFlash(Muzzle,Fwd,Size,Tint,false);
   Fx->EjectCasing(Muzzle-Fwd*(Held.Primary?24.f:12.f)+Side*2+Up*2,
    GetVelocity()+Side*FMath::FRandRange(170.f,250.f)+Up*FMath::FRandRange(110.f,190.f)-Fwd*FMath::FRandRange(10.f,50.f),R,!Held.Primary);
   Fx->Tracer(Muzzle,bHit?H.ImpactPoint:Eye+Aimed*ZSWeapons::Range,FLinearColor(1,.62f,.3f));
  }
  if(bHit){
   if(!Fx||!Fx->HasSprites()) ShowTracer(Muzzle,H.ImpactPoint);  // the old rod, until the effect materials exist
   if(Fx) Fx->Impact(H,Aimed,Cast<AZSSentinel>(H.GetActor())||Cast<AZSRunner>(H.GetActor())?EZSSurface::Armour:Cast<AZSEcho>(H.GetActor())?EZSSurface::Echo:AZSVfx::SurfaceOf(H));
   if(auto* Foe=Cast<AZSRunner>(H.GetActor())) if(Foe->HP>0&&!IsTeamMate(Foe)){Mode->Contacts++; bHitHead=bHitKill=false; HitFlash=.14f;}  // online: the host confirms
   if(Mode->IsOnline()&&Cast<AZSSentinel>(H.GetActor())){
    // Online the host applies it (ServerFire below); here just the hit marker for enemies.
    const AZSSentinel* NetBot=Cast<AZSSentinel>(H.GetActor());
    if(!NetBot->IsDown()&&(Team==255||AZSNetMatch::TeamOf(NetBot)!=Team)){Mode->Contacts++; bHitHead=bHitKill=false; HitFlash=.14f;}
   }else if(auto* Bot=Cast<AZSSentinel>(H.GetActor());Bot&&!Bot->bAlly&&!Bot->IsDown()){  // teammates: no friendly fire, the bullet just stops
    Mode->Contacts++; HitFlash=.14f;
    bool bDown=Bot->TakeShot(Held.Damage,H.ImpactPoint,Mode->Warmup,Aimed);
    bHitHead=H.ImpactPoint.Z>AZSSentinel::HeadHeight;
    bHitKill=bDown;
    HitFlash=bDown?.32f:bHitHead?.23f:.14f;
    ZSAudio::Hit(this,bHitHead,bDown);
    Mode->Impact.Hit(0,Bot->Index+1,bDown);
    if(bDown){Bot->Tags.AddUnique(FName(TEXT("ZS.LocalElimination"))); Mode->OnSentinelDown();}
   }else if(auto* Echo=Cast<AZSEcho>(H.GetActor())){
    // A sentinel's second body: it can be shot down (yours only blocks the shot). Online, an
    // enemy player's body 2: the host applies it (ServerFire with BotIndex -2).
    const AZSRunner* EchoOwner=Cast<AZSRunner>(Echo->GetOwner());
    if(Mode->IsOnline()){
     if(EchoOwner&&EchoOwner!=this&&!IsTeamMate(EchoOwner)&&Echo->IsUp()){Mode->Contacts++; HitFlash=.14f; bHitHead=bHitKill=false;}
    }else if(Echo->IsEnemyOfPlayer()&&Echo->IsUp()){
     Mode->Contacts++; HitFlash=.14f;
     const bool bGone=Echo->TakeShot(Held.Damage,H.ImpactPoint);
     bHitHead=bHitKill=false;
     ZSAudio::Hit(this,false,bGone);
    }
   }
  }
  if(Mode->IsOnline()){
   AZSRunner* Foe=bHit?Cast<AZSRunner>(H.GetActor()):nullptr;
   const AZSSentinel* HitBot=bHit?Cast<AZSSentinel>(H.GetActor()):nullptr;
   const AZSEcho* HitEcho=bHit?Cast<AZSEcho>(H.GetActor()):nullptr;
   AZSRunner* EchoOf=HitEcho?Cast<AZSRunner>(HitEcho->GetOwner()):nullptr;
   if(EchoOf) ServerFire(Eye,Aimed,EchoOf,int16(-2),FVector(H.ImpactPoint),uint8(Weapon()));
   else ServerFire(Eye,Aimed,Foe&&Foe->HP>0?Foe:nullptr,HitBot?int16(HitBot->Index):int16(-1),bHit?FVector(H.ImpactPoint):Eye+Aimed*ZSWeapons::Range,uint8(Weapon()));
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
 CamZ+=((bIsCrouched?CrouchEye:StandEye)-Half-CamZ)*(1.f-FMath::Exp(-16.f*Dt));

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
 BobAmount=FMath::Lerp(BobAmount,Grounded?FMath::Clamp(Speed/RunSpeed,0.f,1.f):0.f,1.f-FMath::Exp(-12.f*Dt));
 UpdateLegs(Dt,Look);
 const float Bob=BobAmount*Scale*.32f;
 const float BobUp=-Bob*.29f*FMath::Cos(2.f*StepPhase);
 const float BobSide=Bob*.22f*FMath::Cos(StepPhase);

 // Lean a fraction of a degree into a strafe.
 const FVector Right=FRotator(0,Look.Yaw,0).RotateVector(FVector::RightVector);
 Lean=FMath::Lerp(Lean,float(Vel|Right)/RunSpeed*.12f*Scale,1.f-FMath::Exp(-11.f*Dt));

 // Landing dip: a damped spring kicked by the landing.
 // Closed-form critically damped spring: no extra bounce at low FPS.
 const float Omega=16.f, Decay=FMath::Exp(-Omega*Dt);
 const float Travel=(DipVel+Omega*Dip)*Dt;
 Dip=(Dip+Travel)*Decay;
 DipVel=(DipVel-Omega*Travel)*Decay;
 Dip=FMath::Clamp(Dip,-9.f,3.f);
 const float DipShown=Dip*Scale*.6f;

 View->SetRelativeLocation(FVector(0,BobSide,CamZ+BobUp+DipShown));
 View->ClearAdditiveOffset();
 View->AddAdditiveOffset(FTransform(FRotator(DipShown*.08f,0,Lean+Bob*.2f*FMath::Cos(StepPhase))),0);

 // Stand-in rifle: lags behind fast turns and dips with the steps. (The imported AK-9 view
 // model animates itself in UZSViewWeapon.)
 if(Hands){
  const FRotator D=(Look-LastLook).GetNormalized();
  const FVector2D Target(FMath::Clamp(float(D.Yaw)/FMath::Max(Dt,.001f)*.01f,-3.f,3.f),FMath::Clamp(float(D.Pitch)/FMath::Max(Dt,.001f)*.01f,-3.f,3.f));
  HandSway=FMath::Vector2DInterpTo(HandSway,Target,Dt,9.f);
  const FVector Local=FRotator(0,Look.Yaw,0).UnrotateVector(Vel);
  const FVector TargetCarry=Local.GetClampedToMaxSize(560.)/560.;
  PoseCarry+=(TargetCarry-PoseCarry)*(1.f-FMath::Exp(-10.f*Dt));
  const float Step=BobAmount*Scale;
  const float Lower=Loading>0?1.f:0.f;
  LowerPose+=(Lower-LowerPose)*(1.f-FMath::Exp(-12.f*Dt));
  // Draw: every swap brings the gun up from below the screen in about 0.45 s.
  if(Weapon()!=HandWeapon){HandWeapon=Weapon(); HandEquip=1; HandInspect=-1;}
  HandEquip=FMath::Max(0.f,HandEquip-Dt/.45f);
  const float Draw=HandEquip*HandEquip*HandEquip;
  // Inspect on Y: a slow turn to show the gun's side, then back. Shooting, aiming or
  // reloading cancels it.
  auto* PC=Cast<APlayerController>(GetController());
  const bool bBusy=Loading>0||(PC&&(PC->IsInputKeyDown(EKeys::RightMouseButton)||PC->IsInputKeyDown(EKeys::LeftMouseButton)));
  if(PC&&PC->WasInputKeyJustPressed(EKeys::Y)&&HandInspect<0&&!bBusy&&HandEquip<=0) HandInspect=0;
  if(HandInspect>=0&&(bBusy||(HandInspect+=Dt/2.4f)>=1)) HandInspect=-1;
  // Key poses from the Blender presentation, pivoted at the wrist.
  const float T=HandInspect<0?0.f:HandInspect;
  const float Turn=FMath::SmoothStep(.02f,.36f,T)*(1.f-FMath::SmoothStep(.58f,.98f,T));
  HandTurn=FMath::FInterpTo(HandTurn,Turn,Dt,18.f);
  const float In=HandTurn;
  const float Settle=FMath::Sin(HandEquip*PI*2.f)*HandEquip;
  const float Breathe=FMath::Sin(GetWorld()->GetTimeSeconds()*2.f)*(bBusy?0.f:1.f);
  if(PlaceholderGuns.IsValidIndex(HandWeapon)){
   if(auto* Pivot=ViewWeapon&&HandWeapon==ViewWeapon->WeaponSlot?ViewWeapon->GlovePivot():PlaceholderGuns[HandWeapon].Get()){
    for(USceneComponent* Part:Pivot->GetAttachChildren()){
     const bool bRightDigit=Part->ComponentHasTag(TEXT("FieldRight"));
     if(Part->ComponentTags.Num()<2||(!bRightDigit&&!Part->ComponentHasTag(TEXT("FieldLeft"))))continue;
     const int32 J=FCString::Atoi(*Part->ComponentTags[1].ToString());
     const float SideSign=bRightDigit?1.f:-1.f;
     const float Open=FMath::SmoothStep(.04f+.056f*J,.62f+.04f*J,HandEquip);
     const float Flex=In*FMath::Sin(PI*FMath::Clamp((T-.16f-.05f*J)*2.2f,0.f,1.f));
     const float Curl=Open*20.f+Flex*(bRightDigit?6.f:14.f)+Breathe*.45f;
     Part->SetRelativeRotation(J==4?FRotator(Curl*.6f,SideSign*Curl*.32f,0):FRotator(-Curl*.14f,SideSign*Curl,0));
    }
   }
  }
  HandAir+=((Grounded?0.f:1.f)-HandAir)*(1.f-FMath::Exp(-10.f*Dt));
  // Aim down sights: bring the gun's sight line onto the screen centre, steady it, and on
  // scoped guns hide the gun once fully in (the crosshair and zoom act as the scope).
  const bool bAimIn=PC&&PC->IsInputKeyDown(EKeys::RightMouseButton)&&Loading<=0&&HandInspect<0
   &&PlaceholderSights.IsValidIndex(HandWeapon)&&PlaceholderGuns.IsValidIndex(HandWeapon)&&PlaceholderGuns[HandWeapon]
   &&!(ViewWeapon&&HandWeapon==ViewWeapon->WeaponSlot);
  HandAim=FMath::FInterpTo(HandAim,bAimIn?1.f:0.f,Dt,13.f);
  FVector AimShift=FVector::ZeroVector;
  if(PlaceholderSights.IsValidIndex(HandWeapon)){
   const FVector Sight=PlaceholderSights[HandWeapon];
   const bool bSide=!ZSWeapons::List[HandWeapon].Primary;
   // Eye this far behind the gun's centre: pistols held out, long guns shouldered.
   const float Reach=bSide?30.f:26.f;
   AimShift=FVector(Reach-Sight.X,-Sight.Y,-Sight.Z)*HandAim;
   if(USceneComponent* G=PlaceholderGuns.IsValidIndex(HandWeapon)?PlaceholderGuns[HandWeapon].Get():nullptr){
    const bool bScoped=ZSWeapons::Shape(HandWeapon).GetData()==ZSWeapons::SniperShape&&HandWeapon==ShownWeapon;
    if(bScoped&&G->IsVisible()==(HandAim>.85f)) G->SetVisibility(HandAim<=.85f,true);
   }
  }
  const float Steady=1.f-.85f*HandAim;
  const FVector Carry(-PoseCarry.X-2*KickHeight,-1.25*PoseCarry.Y+.7*Step*FMath::Cos(StepPhase),
   -Step*(.6+.32*FMath::Cos(2*StepPhase))-.85*PoseCarry.Z-6*LowerPose);
  Hands->SetRelativeLocationAndRotation(
   (Carry+FVector(0,0,Breathe*.10f+Settle*.8f)+FVector(0,-HandSway.X*.8f+BobSide*.6f,-HandSway.Y*.5f+BobUp*.8f+DipShown*.4f+1.2f*HandAir))*Steady
    +FVector(-6,3,-24)*Draw+FVector(-3,13,1)*In+AimShift,
   FRotator((HandSway.Y*.7f-HandAir*1.5f)*Steady+KickHeight*(2-1.4f*HandAim)-Draw*36+In*8,(HandSway.X*1.2f-PoseCarry.Y)*Steady-In*32,
    (-2*PoseCarry.Y)*Steady-21*LowerPose-Draw*22+In*32+Settle*4));
 }
 LastLook=Look;
}

void AZSRunner::ShowTracer(const FVector& From,const FVector& To){
 const FVector D=To-From;
 const float Len=D.Size();
 if(Len<1) return;
 if(!Tracer){
  UStaticMesh* Rod=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
  UMaterialInterface* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
  if(!Rod) return;
  Tracer=NewObject<UStaticMeshComponent>(this,TEXT("Tracer"));
  Tracer->SetStaticMesh(Rod);
  Tracer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Tracer->SetCastShadow(false);
  Tracer->SetMobility(EComponentMobility::Movable);
  Tracer->SetupAttachment(GetRootComponent());
  Tracer->SetUsingAbsoluteLocation(true); Tracer->SetUsingAbsoluteRotation(true); Tracer->SetUsingAbsoluteScale(true);
  if(Mat){auto* M=UMaterialInstanceDynamic::Create(Mat,Tracer); M->SetVectorParameterValue(TEXT("Color"),FLinearColor(1.f,.62f,.2f)); Tracer->SetMaterial(0,M);}
  Tracer->RegisterComponent();
 }
 // The cylinder is 100 cm tall along Z and 100 cm wide: stretch it along the shot, 1.2 cm thick.
 Tracer->SetWorldLocationAndRotation(From+D*.5f,FRotationMatrix::MakeFromZ(D/Len).Rotator());
 Tracer->SetWorldScale3D(FVector(.012f,.012f,Len/100));
 Tracer->SetVisibility(true);
 TracerLife=.055f;
}

// Throws a smoke (true) or flashbang from just below and right of the eyes, a little above the
// aim, carrying your own speed. In Competitive each costs a charge; elsewhere they recharge.
void AZSRunner::ThrowUtility(bool bSmoke){
 auto* Mode=AZSMode::Find(this);
 const bool bOnline=Mode&&Mode->IsOnline();
 // Online Competitive counts them like offline Competitive (refilled each round); other online
 // modes recharge like Free Roam.
 const AZSNetMatch* Match=bOnline?AZSNetMatch::Get(this):nullptr;
 const bool bFree=bOnline?!(Match&&Match->bComp):(Mode&&Mode->Play!=EZSPlay::Competitive);
 int32& Left=bSmoke?Smokes:Flashes;
 if(!bFree&&Left<=0) return;
 const FRotator R=GetControlRotation().GetNormalized();
 const FVector Fwd=R.Vector(), Side=FRotationMatrix(R).GetScaledAxis(EAxis::Y);
 const FVector From=EyeLocation()+Fwd*35+Side*14-FVector(0,0,12);
 const FVector Toss=FRotator(FMath::Min(R.Pitch+8.,80.),R.Yaw,0).Vector()*1450+GetVelocity()*.8f;
 // Online the host passes the throw to everyone (MulticastThrow), this machine included.
 if(bOnline) ServerThrow(bSmoke,From,Toss);
 else if(!AZSGrenade::Throw(GetWorld(),this,bSmoke?EZSGrenade::Smoke:EZSGrenade::Flash,From,Toss)) return;
 if(!bFree) --Left;
 if(Mode&&Mode->IsRoundLive())Mode->Impact.Use(0);
 UtilityWait=bFree?ZSVfxRules::FUtility::FreeRecharge:.6f;
 KickSpeed+=6;  // a small nudge of the view sells the throw
 ZSAudio::EchoThrow(this,From,true);
}
