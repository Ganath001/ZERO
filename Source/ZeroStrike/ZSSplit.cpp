#include "ZSSplit.h"
#include "ZSNetMatch.h"
#include "ZSNet.h"
#include "ZSEcho.h"
#include "ZSRunner.h"
#include "ZSSentinel.h"
#include "ZSMode.h"
#include "ZSAudio.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarSplit(TEXT("zs.split.Enabled"),1,
 TEXT("1: everyone has a second body (X to throw it and to swap). 0: off."));
static TAutoConsoleVariable<int32> CVarSplitBots(TEXT("zs.split.Bots"),1,
 TEXT("1: sentinels also place, use and fall back into a second body. 0: only the player."));

namespace {
constexpr float ThrowSpeed=1500;  // cm/s along the aim
constexpr float ThrowLift=260;    // cm/s added upward, so a level throw arcs
constexpr float ArrivalFov=112;   // the FOV burst on arrival; the runner eases it back
}

UZSSplit::UZSSplit(){
 PrimaryComponentTick.bCanEverTick=true;
 // After the owner's own tick: the warp effects overwrite the camera last, and the owner has
 // finished moving before a body swap moves it.
 PrimaryComponentTick.TickGroup=TG_PostUpdateWork;
}

UZSSplit* UZSSplit::Attach(AActor* Owner){
 if(!Owner) return nullptr;
 auto* S=NewObject<UZSSplit>(Owner,TEXT("Split"));
 Owner->AddInstanceComponent(S);
 S->RegisterComponent();
 return S;
}

UZSSplit* UZSSplit::Of(const AActor* Owner){
 return Owner?Owner->FindComponentByClass<UZSSplit>():nullptr;
}

AZSEcho* UZSSplit::EchoOf(const AActor* Owner){
 UZSSplit* S=Of(Owner);
 return S&&S->Echo&&S->Echo->IsUp()?S->Echo.Get():nullptr;
}

bool UZSSplit::IsPlayer() const {return GetOwner()&&GetOwner()->IsA<AZSRunner>();}

bool UZSSplit::Enabled() const {
 return CVarSplit.GetValueOnGameThread()!=0&&(IsPlayer()||CVarSplitBots.GetValueOnGameThread()!=0);
}

// ---------------------------------------------------------------------------------------------
// The owner's body

float UZSSplit::StandHalfHeight() const {
 if(auto* R=Cast<AZSRunner>(GetOwner())) return R->GetDefaultHalfHeight();
 if(SentinelHalf>0) return SentinelHalf;
 // Sentinel: its centre's height above the floor, measured once from where it stands.
 auto* Self=const_cast<UZSSplit*>(this);
 Self->SentinelHalf=90;
 if(AActor* O=GetOwner()){
  FHitResult H;
  FCollisionQueryParams Q(SCENE_QUERY_STAT(ZSSplitFloor),false,O);
  const FVector L=O->GetActorLocation();
  if(GetWorld()->LineTraceSingleByChannel(H,L,L-FVector(0,0,400),ECC_Visibility,Q))
   Self->SentinelHalf=FMath::Clamp(float(L.Z-H.ImpactPoint.Z),30.f,150.f);
 }
 return SentinelHalf;
}

float UZSSplit::BodyRadius() const {
 if(auto* R=Cast<AZSRunner>(GetOwner())) return R->GetCapsuleComponent()->GetScaledCapsuleRadius();
 return 34;
}

FVector UZSSplit::OwnerFeet() const {
 AActor* O=GetOwner();
 if(!O) return FVector::ZeroVector;
 if(auto* R=Cast<AZSRunner>(O)) return R->GetActorLocation()-FVector(0,0,R->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
 return O->GetActorLocation()-FVector(0,0,StandHalfHeight());
}

// The way the owner faces. A sentinel's visor is on its -X side, so it faces actor yaw + 180.
float UZSSplit::OwnerYaw() const {
 if(auto* R=Cast<AZSRunner>(GetOwner())) return R->GetController()?R->GetController()->GetControlRotation().Yaw:R->GetActorRotation().Yaw;
 return GetOwner()?GetOwner()->GetActorRotation().Yaw+180:0;
}

void UZSSplit::MoveOwnerTo(const FVector& Feet,float FacingYaw){
 if(auto* R=Cast<AZSRunner>(GetOwner())){
  R->UnCrouch();
  R->GetCharacterMovement()->StopMovementImmediately();
  const float Half=R->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
  R->TeleportTo(Feet+FVector(0,0,Half+1),FRotator(0,FacingYaw,0),false,true);
  if(AController* C=R->GetController()){
   FRotator Look=C->GetControlRotation(); Look.Yaw=FacingYaw;
   C->SetControlRotation(Look);
  }
 }else if(AActor* O=GetOwner()){
  O->SetActorLocationAndRotation(Feet+FVector(0,0,StandHalfHeight()),FRotator(0,FacingYaw-180,0));
 }
 bJustWarped=true;
}

static int32& OwnerHealth(AActor* O){
 static int32 None=0;
 if(auto* R=Cast<AZSRunner>(O)) return R->HP;
 if(auto* S=Cast<AZSSentinel>(O)) return S->Life;
 return None;
}

void UZSSplit::DropBombIfCarrying(){
 if(UZSNet::IsOnline(this)) return;  // online the bomb stays with its carrier (ZSNetMatch)
 if(auto* Mode=GetWorld()->GetAuthGameMode<AZSMode>()) Mode->DropCarriedBomb(GetOwner(),OwnerFeet());
}

bool UZSSplit::EnsureEcho(){
 if(Echo) return true;
 FActorSpawnParameters P; P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 P.Owner=GetOwner();
 Echo=GetWorld()->SpawnActor<AZSEcho>(OwnerFeet(),FRotator::ZeroRotator,P);
 if(!Echo) return false;
 Echo->Init(this,StandHalfHeight(),BodyRadius());
 return true;
}

// ---------------------------------------------------------------------------------------------
// Actions

void UZSSplit::ResetRound(){
 Rules.ResetRound();
 if(Echo) Echo->Vanish(false);
 Arc.Reset(); bArcLands=false;
 SinceWarp=SinceDeathWarp=SinceDenied=99; SinceBotSwap=99;
 bJustWarped=false;
 if(auto* R=Cast<AZSRunner>(GetOwner())) if(R->View){
  FPostProcessSettings& P=R->View->PostProcessSettings;
  P.bOverride_SceneFringeIntensity=P.bOverride_VignetteIntensity=P.bOverride_SceneColorTint=P.bOverride_ColorSaturation=false;
 }
}

bool UZSSplit::Throw(const FVector& Start,const FVector& Velocity,float FacingYaw){
 if(!Enabled()||!Rules.CanThrow()||!EnsureEcho()) return false;
 // Re-throwing: body 2 dissolves where it stood and flies again.
 if(Rules.Echo==EZSEcho::Standing||Rules.Echo==EZSEcho::Forming){
  AZSWarpBurst::Spawn(GetWorld(),Echo->Feet()+FVector(0,0,StandHalfHeight()),.6f);
  Echo->Vanish(false);
 }
 auto* Mode=GetWorld()->GetAuthGameMode<AZSMode>();
 Rules.OnThrown(Mode&&Mode->IsRoundLive());
 Echo->Launch(Start,Velocity,FacingYaw);
 ZSAudio::EchoThrow(GetOwner(),Start,IsPlayer());
 return true;
}

bool UZSSplit::Place(const FVector& Feet,float FacingYaw){
 if(!Enabled()||!EnsureEcho()) return false;
 Rules.OnThrown(false);
 Rules.OnLanded();
 Echo->FormAt(Feet,FacingYaw);
 return true;
}

void UZSSplit::OnEchoLanded(const FVector& Feet,float FacingYaw){
 Rules.OnLanded();
 if(Echo) Echo->FormAt(Feet,FacingYaw);
 // Online: your body 2 landed on your screen; the host keeps it from here (AZSRunner::NetEcho).
 if(auto* R=Cast<AZSRunner>(GetOwner())) if(UZSNet::IsOnline(R)&&R->IsLocallyControlled()) R->ServerEchoUp(Feet,FacingYaw,int16(Rules.EchoHP));
}

void UZSSplit::OnEchoFizzled(){
 Rules.OnFizzled();
 if(Echo) Echo->Vanish(false);
 SinceDenied=0;
}

void UZSSplit::OnEchoKilled(){
 if(Echo) Echo->Vanish(true);
 if(IsPlayer()) SinceDenied=0;
}

bool UZSSplit::StartSwap(){
 if(!Enabled()||!Rules.CanSwap()||!Echo||!Echo->IsUp()) return false;
 if(FVector::Dist(Echo->Feet(),OwnerFeet())<FZSSplitRules::MinSwapDistance) return false;
 Rules.BeginSwap();
 // Both ends shimmer as the wind-up starts: anyone watching either body sees it coming.
 const float Half=StandHalfHeight();
 AZSWarpBurst::Spawn(GetWorld(),OwnerFeet()+FVector(0,0,Half),.45f);
 AZSWarpBurst::Spawn(GetWorld(),Echo->Feet()+FVector(0,0,Half),.45f);
 ZSAudio::WarpOut(GetOwner(),OwnerFeet()+FVector(0,0,Half),IsPlayer());
 return true;
}

// The wind-up is over: the bodies trade places and health.
void UZSSplit::Jump(){
 AActor* O=GetOwner();
 if(!O||!Echo||!Echo->IsUp()){Rules.EndWarp(); return;}
 DropBombIfCarrying();  // the bomb stays with the body you leave
 const FVector OldFeet=OwnerFeet(), NewFeet=Echo->Feet();
 const float OldYaw=OwnerYaw(), NewYaw=Echo->Facing(), Half=StandHalfHeight();
 int32& HP=OwnerHealth(O);
 // Online the host trades the health (AZSRunner::ServerSwap); here only the rules' count.
 auto* NetR=Cast<AZSRunner>(O);
 const bool bNet=NetR&&UZSNet::IsOnline(NetR);
 if(bNet) Rules.Jump(HP); else HP=Rules.Jump(HP);
 Echo->SetActorEnableCollision(false);
 Echo->StandAt(OldFeet,OldYaw);
 MoveOwnerTo(NewFeet,NewYaw);
 Echo->SetActorEnableCollision(true);
 if(bNet) NetR->ServerSwap(OldFeet,OldYaw);
 AZSWarpBurst::Spawn(GetWorld(),OldFeet+FVector(0,0,Half),1);
 AZSWarpBurst::Spawn(GetWorld(),NewFeet+FVector(0,0,Half),1);
 ZSAudio::WarpIn(O,NewFeet+FVector(0,0,Half),IsPlayer());
 SinceWarp=0;
 if(auto* R=Cast<AZSRunner>(O)) R->View->SetFieldOfView(ArrivalFov);
}

int32 UZSSplit::EscapeDeath(){
 AActor* O=GetOwner();
 if(!O||!Enabled()||!Echo||!Echo->IsUp()||!Rules.CanEscapeDeath()) return 0;
 DropBombIfCarrying();  // falls where the dying body stood
 const FVector OldFeet=OwnerFeet(), NewFeet=Echo->Feet();
 const float NewYaw=Echo->Facing(), Half=StandHalfHeight();
 const int32 Arrive=Rules.DeathWarp();
 // The dying body shatters; you snap into body 2, which is now simply you.
 AZSWarpBurst::Spawn(GetWorld(),OldFeet+FVector(0,0,Half),1.4f,true);
 ZSAudio::EchoShatter(O,OldFeet+FVector(0,0,Half));
 Echo->SetActorEnableCollision(false);
 Echo->Vanish(false);
 MoveOwnerTo(NewFeet,NewYaw);
 Echo->SetActorEnableCollision(true);
 AZSWarpBurst::Spawn(GetWorld(),NewFeet+FVector(0,0,Half),1.2f);
 ZSAudio::WarpIn(O,NewFeet+FVector(0,0,Half),IsPlayer());
 SinceWarp=SinceDeathWarp=0;
 if(auto* R=Cast<AZSRunner>(O)) R->View->SetFieldOfView(ArrivalFov+8);
 return Arrive;
}

void UZSSplit::PlayerThrowFrom(FVector& Start,FVector& Velocity) const {
 auto* R=Cast<AZSRunner>(GetOwner());
 if(!R){Start=Velocity=FVector::ZeroVector; return;}
 const FRotator Aim=R->GetController()?R->GetController()->GetControlRotation():R->GetActorRotation();
 const FVector Dir=Aim.Vector();
 Start=R->EyeLocation()+Dir*30-FVector(0,0,8);
 // Looking well down drops it close (a "place"); level throws carry about 20 m.
 Velocity=Dir*ThrowSpeed+FVector(0,0,ThrowLift)*FMath::Clamp(1+Dir.Z,0.f,1.f)+R->GetVelocity()*FVector(.3f,.3f,0);
}

// ---------------------------------------------------------------------------------------------
// Tick

void UZSSplit::TickComponent(float Dt,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction){
 Super::TickComponent(Dt,TickType,ThisTickFunction);
 AActor* O=GetOwner();
 if(!O) return;
 if(!Enabled()){
  if(Rules.Echo!=EZSEcho::Ready&&Rules.Echo!=EZSEcho::Lost){Rules.ResetRound(); if(Echo) Echo->Vanish(false);}
  return;
 }
 auto* Mode=AZSMode::Find(this);  // the local copy on an online guest
 if(Mode&&Mode->bMenuOpen&&!Mode->IsOnline()) return;  // paused (online nothing pauses)
 if(Rules.Tick(Dt)) ZSAudio::EchoReady(O,IsPlayer());
 SinceWarp+=Dt; SinceDeathWarp+=Dt; SinceDenied+=Dt; SinceBotSwap+=Dt;
 // Body 2 of a sentinel that went down for good (it had none to fall back to) is never left over.
 if(auto* Bot=Cast<AZSSentinel>(O)) if(Bot->IsDown()&&Echo&&Echo->IsUp()){Rules.EchoHurt(1000); Echo->Vanish(true);}
 if(Rules.WindUpDone()){
  if(OwnerHealth(O)>0) Jump(); else Rules.EndWarp();
 }
 if(Rules.ArrivalDone()) Rules.EndWarp();
 if(auto* R=Cast<AZSRunner>(O)){
  TickPlayer(Dt,R,Mode);
  TickWarpFx(Dt);
 }
}

void UZSSplit::TickPlayer(float Dt,AZSRunner* R,AZSMode* Mode){
 auto* PC=Cast<APlayerController>(R->GetController());
 if(!PC||!Mode||!PC->IsLocalController()) return;  // the host doesn't read a guest's keys
 const AZSNetMatch* Match=Mode->IsOnline()?AZSNetMatch::Get(R):nullptr;
 const bool bAllowed=!Mode->bBuyOpen&&!Mode->bMenuOpen&&!Mode->IsShowingResult()&&Mode->Play!=EZSPlay::None&&R->HP>0&&!R->bPlanting&&!(Match&&!Match->IsLive());
 const EZSSplitAct Act=Rules.Key(PC->IsInputKeyDown(EKeys::X),Dt,bAllowed);
 Arc.Reset(); bArcLands=false;
 FVector Start,Velocity;
 switch(Act){
  case EZSSplitAct::Aim:
   PlayerThrowFrom(Start,Velocity);
   bArcLands=AZSEcho::PredictThrow(GetWorld(),R,Start,Velocity,Arc,ArcLanding,StandHalfHeight(),BodyRadius());
   break;
  case EZSSplitAct::Throw:
   PlayerThrowFrom(Start,Velocity);
   Throw(Start,Velocity,OwnerYaw());
   break;
  case EZSSplitAct::Swap:
   if(!StartSwap()){SinceDenied=0; ZSAudio::Dry(R);}
   break;
  case EZSSplitAct::Denied:
   SinceDenied=0; ZSAudio::Dry(R);
   break;
  default: break;
 }
}

// The player's screen during a warp: chromatic fringe, a violet-tinted, desaturated, darkened
// view and an FOV pull while winding up; the FOV burst on arrival is set in Jump. The HUD adds
// the void vignette and the streaks (ZSHudPro).
void UZSSplit::TickWarpFx(float Dt){
 auto* R=Cast<AZSRunner>(GetOwner());
 if(!R||!R->View) return;
 const float A=Rules.WarpAmount();
 FPostProcessSettings& P=R->View->PostProcessSettings;
 const bool bOn=A>.001f;
 P.bOverride_SceneFringeIntensity=bOn;
 P.bOverride_VignetteIntensity=bOn;
 P.bOverride_SceneColorTint=bOn;
 P.bOverride_ColorSaturation=bOn;
 if(!bOn) return;
 const FLinearColor Tint=Rules.bForced?FLinearColor(1.15f,.75f,.95f):FLinearColor(.88f,.72f,1.18f);
 P.SceneFringeIntensity=6*A;
 P.VignetteIntensity=.4f+1.1f*A;
 P.SceneColorTint=FMath::Lerp(FLinearColor::White,Tint,A);
 P.ColorSaturation=FVector4(1,1,1,1-.55f*A);
 if(Rules.Phase==1) R->View->SetFieldOfView(FMath::Max(R->View->FieldOfView-Dt*170,66.f));
}

void UZSSplit::EndPlay(const EEndPlayReason::Type Reason){
 if(Echo) Echo->Destroy();
 Echo=nullptr;
 Super::EndPlay(Reason);
}
