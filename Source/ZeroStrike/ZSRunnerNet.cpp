// AZSRunner's online half: the free-for-all with friends (ZSNet.h, EZSPlay::Online).
//
// Model: listen server. Each player moves their own body (Unreal's character movement predicts
// and the host corrects), shoots on their own screen, and sends the shot to the host
// (ServerFire). The host checks it, applies damage, counts kills and respawns the dead. Health,
// shield and the score replicate back to everyone. Shots are "favour the shooter": if it hit on
// your screen and nothing solid was in the way, it counts, which feels right for friends
// playing over the internet without a lag-compensation system.
#include "ZSRunner.h"
#include "ZSMode.h"
#include "ZSNet.h"
#include "ZSAudio.h"
#include "ZSVfx.h"
#include "ZSArena.h"
#include "ZSScreenFx.h"
#include "ZSViewWeapon.h"
#include "ZSWeapons.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

namespace {
constexpr float NetStepLength=190;            // same stride as the first-person footsteps
const FLinearColor RivalTint(.32f,.05f,.05f); // other players' armour
}

void AZSRunner::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const {
 Super::GetLifetimeReplicatedProps(OutLifetimeProps);
 DOREPLIFETIME(AZSRunner,HP);
 DOREPLIFETIME(AZSRunner,Shield);
 DOREPLIFETIME(AZSRunner,Kills);
 DOREPLIFETIME(AZSRunner,Deaths);
 DOREPLIFETIME_CONDITION(AZSRunner,HeldWeapon,COND_SkipOwner);
}

FString AZSRunner::NetName() const {
 const APlayerState* PS=GetPlayerState();
 const FString N=PS?PS->GetPlayerName():FString();
 return N.IsEmpty()?FString(TEXT("Player")):N.Left(20);
}

// ---------------------------------------------------------------------------------------------
// Looks

// Another player's body on this machine: the full mannequin (yours shows only the legs), in
// rival colours, and none of the first-person hands and guns.
void AZSRunner::BecomeRemote(){
 bRemoteLook=true;
 if(View) View->SetVisibility(false,true);
 if(ViewWeapon) ViewWeapon->SetComponentTickEnabled(false);
 if(Tracer) Tracer->SetVisibility(false);
 USkeletalMeshComponent* Body=GetMesh();
 if(Body&&Body->GetSkeletalMeshAsset()){
  Body->SetOnlyOwnerSee(false);
  Body->SetOwnerNoSee(false);
  Body->UnHideBoneByName(TEXT("spine_01"));
  Body->SetCastShadow(true);
  // Don't animate bodies nobody can see (behind walls, off screen).
  Body->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
  for(int32 I=0;I<Body->GetNumMaterials();++I)
   if(auto* M=Cast<UMaterialInstanceDynamic>(Body->GetMaterial(I))) M->SetVectorParameterValue(TEXT("Paint Tint"),RivalTint);
  return;
 }
 // No mannequin installed: a plain capsule-sized stand-in so the player can still be seen.
 UStaticMesh* Shape=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
 UMaterialInterface* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 if(!Shape) return;
 StandIn=NewObject<UStaticMeshComponent>(this,TEXT("StandIn"));
 StandIn->SetStaticMesh(Shape);
 StandIn->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 StandIn->SetupAttachment(GetCapsuleComponent());
 const float R=GetCapsuleComponent()->GetUnscaledCapsuleRadius(), Half=GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
 StandIn->SetRelativeScale3D(FVector(R*2/100,R*2/100,Half*2/100));
 if(Mat){auto* M=UMaterialInstanceDynamic::Create(Mat,StandIn); M->SetVectorParameterValue(TEXT("Color"),FLinearColor(.6f,.08f,.08f)); StandIn->SetMaterial(0,M);}
 StandIn->RegisterComponent();
}

// Other players, every frame: legs follow their speed and direction.
void AZSRunner::RemoteTick(float Dt){
 if(!bRemoteLook) BecomeRemote();
 const float Speed=GetVelocity().Size2D();
 if(GetCharacterMovement()->IsMovingOnGround()&&Speed>20) StepPhase+=Speed*Dt/NetStepLength*PI;
 UpdateLegs(Dt,GetBaseAimRotation());
}

void AZSRunner::OnRep_HP(int32 OldHP){
 if(!IsLocallyControlled()) return;
 // Your health went down on the host: the same flash and screen effect as a bot's hit.
 if(HP<OldHP){
  HurtFlash=.2f;
  if(ScreenFx) ScreenFx->Hurt(FMath::Clamp((OldHP-HP)/20.f,.35f,1.f));
 }
}

// ---------------------------------------------------------------------------------------------
// Your side

// Tells the host what you carry whenever it changes (buying, switching guns).
void AZSRunner::SendKit(){
 const int32 Sig=Gear[0]|((Gear[1]+1)<<8)|(Shield<<16)|(Weapon()<<24);
 if(Sig==SentKit) return;
 SentKit=Sig;
 ServerKit(uint8(Gear[0]),int8(Gear[1]),uint8(FMath::Clamp(Shield,0,255)),uint8(Weapon()));
}

void AZSRunner::ClientHitConfirm_Implementation(bool bHead,bool bKill){
 bHitHead=bHead; bHitKill=bKill; HitFlash=bKill?.32f:bHead?.23f:.14f;
 ZSAudio::Hit(this,bHead,bKill);
}

void AZSRunner::ClientRespawned_Implementation(FVector_NetQuantize At,float Yaw){
 if(Controller) Controller->SetControlRotation(FRotator(0,Yaw,0));
 GetCharacterMovement()->StopMovementImmediately();
 for(int I=0;I<2;I++) Rounds[I]=Gear[I]>=0?ZSWeapons::List[Gear[I]].Capacity:0;
 Loading=Cool=HitFlash=HurtFlash=0; DashWait=0; Spread=0;
 if(ScreenFx) ScreenFx->Reset();
 SentKit=-1;  // resend the kit: the host cleared the shield
}

void AZSRunner::MulticastShot_Implementation(FVector_NetQuantize From,FVector_NetQuantize To,uint8 Sound){
 if(IsLocallyControlled()) return;  // you already saw your own shot
 const FVector Dir=(FVector(To)-FVector(From)).GetSafeNormal();
 if(AZSVfx* Fx=AZSVfx::Get(this)){
  Fx->MuzzleFlash(From,Dir,Sound==2?1.2f:1.f,FLinearColor(1,.7f,.4f),true);
  Fx->Tracer(From,To,FLinearColor(1,.45f,.3f));
 }
 ZSAudio::EnemyShot(this,From);
}

void AZSRunner::MulticastKill_Implementation(AZSRunner* Killer,bool bHead){
 if(UZSNet* Net=UZSNet::Get(this))
  Net->AddFeed(FString::Printf(TEXT("%s  %s  %s"),Killer?*Killer->NetName():TEXT("?"),bHead?TEXT("[HEADSHOT]"):TEXT("killed"),*NetName()));
}

// ---------------------------------------------------------------------------------------------
// Host side

void AZSRunner::ServerKit_Implementation(uint8 Sidearm,int8 Primary,uint8 InShield,uint8 InHeld){
 // Everything is free online, so the host just keeps its copy in step.
 if(Sidearm<ZSWeapons::Count) Gear[0]=Sidearm;
 Gear[1]=Primary>=0&&Primary<ZSWeapons::Count?Primary:-1;
 // Shield only goes up from buying; the host's damage takes it down.
 if(HP>0&&InShield>Shield) Shield=FMath::Min<int32>(InShield,ZSWeapons::MaxShield);
 if(InHeld<ZSWeapons::Count) HeldWeapon=InHeld;
}

void AZSRunner::ServerDash_Implementation(FVector_NetQuantizeNormal Dir){
 if(HP<=0) return;
 const FVector D=FVector(Dir).GetSafeNormal2D();
 if(!D.IsNearlyZero()) LaunchCharacter(D*1550+FVector(0,0,115),true,true);
}

void AZSRunner::ServerFire_Implementation(FVector_NetQuantize Start,FVector_NetQuantizeNormal Dir,AZSRunner* Victim,FVector_NetQuantize HitPoint,uint8 WeaponId){
 if(HP<=0||WeaponId>=ZSWeapons::Count) return;
 const FZSWeapon& W=ZSWeapons::List[WeaponId];
 // Fire rate, with room for network jitter bunching two shots together.
 UWorld* World=GetWorld();
 const double Now=World->GetTimeSeconds();
 if(LastServerShot>=0&&Now-LastServerShot<W.Interval*.5) return;
 LastServerShot=Now;
 // The shot must start near where the host has your eyes.
 if(FVector::Dist(Start,GetActorLocation())>400) return;
 const FVector From=FVector(Start)+FVector(Dir)*45-FVector(0,0,14);
 MulticastShot(From,HitPoint,W.Sound);
 if(!Victim||Victim==this||Victim->HP<=0) return;
 // The hit has to land on (or very near) the victim as the host sees them...
 const UCapsuleComponent* Cap=Victim->GetCapsuleComponent();
 const float Half=Cap->GetScaledCapsuleHalfHeight(), Radius=Cap->GetScaledCapsuleRadius();
 const FVector Centre=Victim->GetActorLocation();
 if(FVector::Dist2D(HitPoint,Centre)>Radius+160||FMath::Abs(HitPoint.Z-Centre.Z)>Half+90) return;
 // ...with no wall or floor in the way (players don't block this check).
 FCollisionQueryParams Q(SCENE_QUERY_STAT(ZSNetShot),false,this);
 for(TActorIterator<AZSRunner> It(World);It;++It) Q.AddIgnoredActor(*It);
 FHitResult Block;
 if(World->LineTraceSingleByChannel(Block,Start,HitPoint,ECC_Visibility,Q)&&Block.Distance<FVector::Dist(Start,HitPoint)-40) return;

 const bool bHead=HitPoint.Z>Centre.Z+Half-HeadDepth;
 const int32 Damage=W.Damage*(bHead?2:1);
 const int32 Soaked=FMath::Min(Victim->Shield,Damage);
 Victim->Shield-=Soaked;
 const int32 Before=Victim->HP;
 Victim->HP=FMath::Max(0,Victim->HP-(Damage-Soaked));
 // The host's own body doesn't get OnRep: run it by hand there.
 if(Victim->IsLocallyControlled()) Victim->OnRep_HP(Before);
 const bool bKill=Victim->HP<=0;
 ClientHitConfirm(bHead,bKill);
 if(bKill){
  ++Kills;
  Victim->ServerDie(this,bHead);
 }
}

void AZSRunner::ServerDie(AZSRunner* Killer,bool bHead){
 ++Deaths;
 DeadTime=0;
 Shield=0;
 // Hidden and not solid until the respawn (both replicate to everyone).
 SetActorHiddenInGame(true);
 SetActorEnableCollision(false);
 GetCharacterMovement()->StopMovementImmediately();
 MulticastKill(Killer,bHead);
}

// The host runs this for every player.
void AZSRunner::ServerTick(float Dt){
 if(HP>0) return;
 if((DeadTime+=Dt)<RespawnSeconds) return;
 const FVector At=PickRespawn();
 const float Yaw=FMath::FRandRange(-180.f,180.f);
 TeleportTo(At,FRotator(0,Yaw,0),false,true);
 HP=100; Shield=0; DeadTime=0;
 SetActorHiddenInGame(false);
 SetActorEnableCollision(true);
 // Collision was switched off and on: make sure shots still stop on this capsule.
 GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
 ClientRespawned(At,Yaw);
}

// The spawn spot farthest from everyone still alive: the attacker and defender spawns plus
// the bots' usual starting spots around the map.
FVector AZSRunner::PickRespawn() const {
 TArray<FVector> Spots;
 Spots.Add(ZSArena::PlayerStart);
 for(int32 I=0;I<ZSArena::SentinelCount;++I) Spots.Add(ZSArena::SentinelStart(I));
 FVector Best=Spots[0];
 float BestScore=-1;
 for(const FVector& S:Spots){
  float Nearest=1e9f;
  for(TActorIterator<AZSRunner> It(GetWorld());It;++It)
   if(*It!=this&&It->HP>0) Nearest=FMath::Min(Nearest,float(FVector::Dist(S,It->GetActorLocation())));
  const float Score=Nearest+FMath::FRandRange(0.f,300.f);  // a little variety
  if(Score>BestScore){BestScore=Score; Best=S;}
 }
 return Best+FVector(0,0,20);
}
