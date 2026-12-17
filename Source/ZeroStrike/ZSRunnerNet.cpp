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
#include "ZSNetMatch.h"
#include "ZSTactics.h"
#include "ZSSentinel.h"
#include "Camera/CameraActor.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ZSAudio.h"
#include "ZSVfx.h"
#include "ZSGrenade.h"
#include "ZSEcho.h"
#include "ZSSplit.h"
#include "ZSVfxRules.h"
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
 DOREPLIFETIME(AZSRunner,NetEcho);
 DOREPLIFETIME(AZSRunner,bReady);
 DOREPLIFETIME(AZSRunner,HP);
 DOREPLIFETIME(AZSRunner,Shield);
 DOREPLIFETIME(AZSRunner,Kills);
 DOREPLIFETIME(AZSRunner,Deaths);
 DOREPLIFETIME_CONDITION(AZSRunner,HeldWeapon,COND_SkipOwner);
 DOREPLIFETIME(AZSRunner,Team);
 DOREPLIFETIME(AZSRunner,Credits);
 DOREPLIFETIME_CONDITION(AZSRunner,BuyUntil,COND_OwnerOnly);
}

FString AZSRunner::NetName() const {
 const APlayerState* PS=GetPlayerState();
 FString N=PS?PS->GetPlayerName():FString();
 // LAN (no Steam) names are the PC's name plus a long code: keep the PC name and two characters.
 int32 Dash=INDEX_NONE;
 if(N.FindLastChar(TEXT('-'),Dash)&&N.Len()-Dash-1>=8) N=N.Left(Dash)+TEXT(" ")+N.Right(2);
 return N.IsEmpty()?FString(TEXT("Player")):N.Left(20);
}

// ---------------------------------------------------------------------------------------------
// Looks

// Another player's body on this machine: the full mannequin (yours shows only the legs), in
// rival colours, and none of the first-person hands and guns.
void AZSRunner::BecomeRemote(){
 bRemoteLook=true;
 ShownTeam=Team;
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
   if(auto* M=Cast<UMaterialInstanceDynamic>(Body->GetMaterial(I))) M->SetVectorParameterValue(TEXT("Paint Tint"),LookTint());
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
// Teammates in blue, everyone else in red (as you see them).
FLinearColor AZSRunner::LookTint() const {
 const APlayerController* PC=GetWorld()?GetWorld()->GetFirstPlayerController():nullptr;
 const AZSRunner* Me=PC?Cast<AZSRunner>(PC->GetPawn()):nullptr;
 return Me&&Me->IsTeamMate(this)?FLinearColor(.04f,.12f,.3f):RivalTint;
}

void AZSRunner::RemoteTick(float Dt){
 if(!bRemoteLook) BecomeRemote();
 else if(ShownTeam!=Team){
  // Switched sides (or the team arrived after the body): recolour.
  ShownTeam=Team;
  if(USkeletalMeshComponent* Body=GetMesh())
   for(int32 I=0;I<Body->GetNumMaterials();++I)
    if(auto* M=Cast<UMaterialInstanceDynamic>(Body->GetMaterial(I))) M->SetVectorParameterValue(TEXT("Paint Tint"),LookTint());
 }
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

void AZSRunner::ClientRespawned_Implementation(FVector_NetQuantize At,float Yaw,bool bStrip){
 if(APlayerController* PC=Cast<APlayerController>(Controller)) StopSpectate(PC);
 if(bStrip){Gear[0]=ZSWeapons::Sidewinder; Gear[1]=-1; Slot=0;}
 Smokes=ZSVfxRules::FUtility::Smokes; Flashes=ZSVfxRules::FUtility::Flashes; UtilityWait=0;  // fresh utility each life
 if(Split) Split->ResetRound();  // body 2 ready again
 if(Controller) Controller->SetControlRotation(FRotator(0,Yaw,0));
 GetCharacterMovement()->StopMovementImmediately();
 // Moves made before the respawn would replay from the old spot: drop them.
 GetCharacterMovement()->ResetPredictionData_Client();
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

void AZSRunner::MulticastKill_Implementation(const FString& Killer,bool bHead){
 if(UZSNet* Net=UZSNet::Get(this))
  Net->AddFeed(FString::Printf(TEXT("%s  %s  %s"),*Killer,bHead?TEXT("[HEADSHOT]"):TEXT("killed"),*NetName()));
}

float AZSRunner::BuyTimeLeft() const {
 const AGameStateBase* GS=GetWorld()?GetWorld()->GetGameState():nullptr;
 const double Now=GS?GS->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
 return FMath::Max(0.f,float(BuyUntil-Now));
}

void AZSRunner::ClientBought_Implementation(uint8 Item){
 if(Item<ZSWeapons::Count) GiveWeapon(Item);
 else if(Item<ZSWeapons::ItemCount) Shield=ZSWeapons::Shields[Item-ZSWeapons::Count].Amount;
 SentKit=-1;
}

void AZSRunner::ServerBuy_Implementation(uint8 Item){
 const AZSNetMatch* Match=AZSNetMatch::Get(this);
 if(!Match||!Match->bTeams||HP<=0||Item>=ZSWeapons::ItemCount) return;
 if(GetWorld()->GetTimeSeconds()>BuyUntil+1.0) return;  // a second of grace for lag
 const bool bGun=Item<ZSWeapons::Count;
 if(bGun&&(Gear[0]==Item||Gear[1]==Item)) return;
 if(!bGun&&Shield>=ZSWeapons::Shields[Item-ZSWeapons::Count].Amount) return;
 const int32 Price=ZSWeapons::Price(Item);
 if(Price>Credits) return;
 Credits-=Price;
 if(bGun){const int32 S=ZSWeapons::List[Item].Primary?1:0; Gear[S]=Item;}
 else Shield=ZSWeapons::Shields[Item-ZSWeapons::Count].Amount;
 ClientBought(Item);
}

void AZSRunner::ServerSwitchTeam_Implementation(){
 const AZSNetMatch* Match=AZSNetMatch::Get(this);
 if(!Match||!Match->bTeams) return;
 Team=Team==1?0:1;
 // Competitive: mid-round you sit out until the next round on your new side.
 if(Match->bComp&&Match->Phase!=AZSNetMatch::PhaseBuy) HostSitOut();
 else HostRespawn(true);
}

void AZSRunner::ServerSetUse_Implementation(bool bHeld){bUseHeld=bHeld;}

void AZSRunner::ServerDropBomb_Implementation(){
 if(AZSNetMatch* Match=AZSNetMatch::Get(this)) Match->HostDropBomb(this);
}

void AZSRunner::HostSitOut(){
 HP=0; Shield=0; DeadTime=0; bUseHeld=false;
 SetActorHiddenInGame(true);
 SetActorEnableCollision(false);
 GetCharacterMovement()->StopMovementImmediately();
 if(IsLocallyControlled()) OnRep_HP(100);
}

void AZSRunner::HostKill(const FString& By){
 if(HP<=0) return;
 const int32 Before=HP;
 HP=0;
 if(IsLocallyControlled()) OnRep_HP(Before);
 ServerDie(By,255,false);
}

// ---------------------------------------------------------------------------------------------
// Host side

void AZSRunner::ServerKit_Implementation(uint8 Sidearm,int8 Primary,uint8 InShield,uint8 InHeld){
 if(InHeld<ZSWeapons::Count) HeldWeapon=InHeld;
 // Teams mode: the host hands out guns itself (ServerBuy).
 if(const AZSNetMatch* Match=AZSNetMatch::Get(this)) if(Match->bTeams) return;
 // Free-for-all: everything is free, so the host just keeps its copy in step.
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

void AZSRunner::ServerFire_Implementation(FVector_NetQuantize Start,FVector_NetQuantizeNormal Dir,AZSRunner* Victim,int16 BotIndex,FVector_NetQuantize HitPoint,uint8 WeaponId){
 if(HP<=0||WeaponId>=ZSWeapons::Count) return;
 if(const AZSNetMatch* L=AZSNetMatch::Get(this)) if(L->bLobby) return;  // no damage in the lobby
 // Teams mode: only the guns the host gave you.
 if(const AZSNetMatch* M=AZSNetMatch::Get(this)) if(M->bTeams&&WeaponId!=Gear[0]&&WeaponId!=Gear[1]) WeaponId=uint8(Gear[0]);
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
 // The bots hear it.
 UZSTactics::HearShot(World,Start,Team);
 AZSNetMatch* Match=AZSNetMatch::Get(this);
 AZSMode* Mode=AZSMode::Find(this);

 // Which body it hit, and where that body is on the host.
 // Body 2 of another player (BotIndex -2): close to where the host has it standing.
 if(BotIndex==-2){
  if(Victim&&Victim!=this&&!IsTeamMate(Victim)&&Victim->NetEcho.bUp&&FVector::Dist(FVector(HitPoint),FVector(Victim->NetEcho.Feet))<280)
   ClientHitConfirm(false,Victim->HostHitEcho(W.Damage));
  return;
 }
 AActor* Target=nullptr;
 AZSSentinel* Bot=nullptr;
 if(Victim&&Victim!=this&&Victim->HP>0&&!IsTeamMate(Victim)) Target=Victim;
 else if(BotIndex>=0&&Mode){
  Bot=AZSNetMatch::BotByIndex(Mode,BotIndex);
  if(Bot&&Bot->bNetActive&&!Bot->IsDown()&&(Team==255||AZSNetMatch::TeamOf(Bot)!=Team)) Target=Bot;
  else Bot=nullptr;
 }
 if(!Target) return;
 FVector Centre=Target->GetActorLocation();
 float Half=110, Radius=40;
 if(Victim&&Target==Victim){
  Half=Victim->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
  Radius=Victim->GetCapsuleComponent()->GetScaledCapsuleRadius();
 }else Centre.Z+=85;  // a bot's pivot is at its feet; its box is 170 cm tall
 // The hit has to land on (or near) the target as the host sees it...
 if(FVector::Dist2D(HitPoint,Centre)>Radius+160||FMath::Abs(HitPoint.Z-Centre.Z)>Half+90) return;
 // ...with no wall or floor in the way (players and bots don't block this check).
 FCollisionQueryParams Q(SCENE_QUERY_STAT(ZSNetShot),false,this);
 for(TActorIterator<AZSRunner> It(World);It;++It) Q.AddIgnoredActor(*It);
 if(Mode){
  for(AZSSentinel* S:Mode->Sentinels) if(S) Q.AddIgnoredActor(S);
  for(AZSSentinel* S:Mode->Allies) if(S) Q.AddIgnoredActor(S);
 }
 FHitResult Block;
 if(World->LineTraceSingleByChannel(Block,Start,HitPoint,ECC_Visibility,Q)&&Block.Distance<FVector::Dist(Start,HitPoint)-40) return;

 const int32 Bonus=Match&&Match->bTeams?1:0;  // money only in Teams mode
 if(Bot){
  const bool bHead=HitPoint.Z>AZSSentinel::HeadHeight;  // the same test as AZSSentinel::TakeShot
  const bool bDown=Bot->TakeShot(W.Damage,FVector(HitPoint),false,FVector(Dir));
  ClientHitConfirm(bHead,bDown);
  if(bDown){
   ++Kills;
   if(Match) Credits=FMath::Min(Match->MoneyCap(),Credits+Bonus*Match->KillMoney(bHead));
   if(Match) Match->NoteKill(Team);
   if(UZSNet* Net=UZSNet::Get(this)) Net->AddFeed(FString::Printf(TEXT("%s  %s  %s"),*NetName(),bHead?TEXT("[HEADSHOT]"):TEXT("killed"),*AZSNetMatch::BotName(Bot)));
   MulticastBotKill(NetName(),AZSNetMatch::BotName(Bot),bHead);
  }
  return;
 }
 const bool bHead=HitPoint.Z>Centre.Z+Half-HeadDepth;
 const int32 Damage=W.Damage*(bHead?2:1);
 const int32 Soaked=FMath::Min(Victim->Shield,Damage);
 Victim->Shield-=Soaked;
 const int32 Before=Victim->HP;
 Victim->HP=FMath::Max(0,Victim->HP-(Damage-Soaked));
 // Killed with body 2 standing: they warp into it and fight on.
 if(Victim->HP<=0&&Victim->HostEscapeDeath()){ClientHitConfirm(bHead,false); return;}
 // The host's own body doesn't get OnRep: run it by hand there.
 if(Victim->IsLocallyControlled()) Victim->OnRep_HP(Before);
 const bool bKill=Victim->HP<=0;
 ClientHitConfirm(bHead,bKill);
 if(bKill){
  ++Kills;
  if(Match) Credits=FMath::Min(Match->MoneyCap(),Credits+Bonus*Match->KillMoney(bHead));
  Victim->ServerDie(NetName(),Team,bHead);
 }
}

void AZSRunner::MulticastBotKill_Implementation(const FString& Killer,const FString& Victim,bool bHead){
 if(HasAuthority()) return;  // the host added it already
 if(UZSNet* Net=UZSNet::Get(this)) Net->AddFeed(FString::Printf(TEXT("%s  %s  %s"),*Killer,bHead?TEXT("[HEADSHOT]"):TEXT("killed"),*Victim));
}

void AZSRunner::ServerDie(const FString& Killer,int32 KillerTeam,bool bHead){
 ++Deaths;
 DeadTime=0;
 Shield=0;
 // Teams mode: a little money for dying, so the next life can buy something.
 if(const AZSNetMatch* Match=AZSNetMatch::Get(this)) if(Match->bTeams){
  Credits=FMath::Min(Match->MoneyCap(),Credits+Match->DeathMoney());
  if(KillerTeam!=Team) if(AZSNetMatch* M=AZSNetMatch::Get(this)) M->NoteKill(KillerTeam);
 }
 // Hidden and not solid until the respawn (both replicate to everyone).
 SetActorHiddenInGame(true);
 SetActorEnableCollision(false);
 GetCharacterMovement()->StopMovementImmediately();
 MulticastKill(Killer,bHead);
}

// The host runs this for every player.
void AZSRunner::ServerTick(float Dt){
 AZSNetMatch* Match=AZSNetMatch::Get(this);
 // A new player in Teams mode: onto the side with fewer people, starting money, fresh spawn.
 // Wait until the joining player's machine has taken control of this body: before that, the
 // move to the team's spawn (ClientRespawned) can be lost and they'd stay where they appeared.
 if(Match&&Match->bTeams&&Team==255&&Controller){
  if(const APlayerController* PC=Cast<APlayerController>(Controller))
   if(!PC->IsLocalController()&&PC->AcknowledgedPawn!=this) return;
  Team=uint8(Match->PickTeam());
  Credits=AZSNetMatch::StartCredits;
  // Competitive: joining mid-round, you watch until the next round starts.
  if(Match->bComp&&Match->Phase!=AZSNetMatch::PhaseBuy) HostSitOut();
  else HostRespawn(true);
  return;
 }
 if(HP>0) return;
 if(Match&&Match->bComp) return;  // Competitive: no respawns inside a round (StartRound)
 if(Match&&Match->OverFor>0) return;  // the match-over banner: everyone waits for the restart
 if((DeadTime+=Dt)<RespawnSeconds) return;
 HostRespawn(Match&&Match->bTeams);
}

void AZSRunner::HostRespawn(bool bStrip){
 const AZSNetMatch* Match=AZSNetMatch::Get(this);
 const FVector At=Match&&Match->bTeams&&Team!=255?Match->SpawnFor(Team,this):PickRespawn();
 // Face out of the spawn room, toward the middle of the map.
 const FVector Mid(0,0,At.Z);
 const float Yaw=Team==255?FMath::FRandRange(-180.f,180.f):float((Mid-At).Rotation().Yaw);
 TeleportTo(At,FRotator(0,Yaw,0),false,true);
 HP=100; Shield=0; DeadTime=0;
 if(NetEcho.bUp){NetEcho.bUp=false; NetEcho.bDied=false; if(IsLocallyControlled()) OnRep_NetEcho();}  // body 2 is taken back
 if(bStrip){Gear[0]=ZSWeapons::Sidewinder; Gear[1]=-1; Slot=0;}
 BuyUntil=float(GetWorld()->GetTimeSeconds())+AZSNetMatch::BuySeconds;
 SetActorHiddenInGame(false);
 SetActorEnableCollision(true);
 // Collision was switched off and on: make sure shots still stop on this capsule.
 GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
 // Put the body there on the player's own machine too, through the controller (its channel is
 // always open), so their screen and the host agree on where they stand.
 if(AController* C=Controller) if(!IsLocallyControlled()) C->ClientSetLocation(At,FRotator(0,Yaw,0));
 ClientRespawned(At,Yaw,bStrip);
}

void AZSRunner::HostRestart(){
 Kills=Deaths=0;
 if(Team!=255) Credits=AZSNetMatch::StartCredits;
 HostRespawn(Team!=255);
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

// ---------------------------------------------------------------------------------------------
// Spectating while down

void AZSRunner::UpdateSpectate(APlayerController* PC,float Dt){
 if(!PC) return;
 UWorld* W=GetWorld();
 // Who can be watched: living teammates (people and bots), or anyone in free-for-all.
 TArray<AActor*> Choices;
 for(TActorIterator<AZSRunner> It(W);It;++It)
  if(*It!=this&&It->HP>0&&!It->IsHidden()&&(Team==255||It->Team==Team)) Choices.Add(*It);
 if(Team!=255) if(const AZSMode* Mode=AZSMode::Find(this)){
  const TArray<TObjectPtr<AZSSentinel>>& Side=Team==1?Mode->Allies:Mode->Sentinels;
  for(AZSSentinel* Bot:Side) if(Bot&&Bot->bNetActive&&!Bot->IsDown()) Choices.Add(Bot);
 }
 AActor* Target=SpecTarget.Get();
 const bool bNext=PC->WasInputKeyJustPressed(EKeys::LeftMouseButton)||PC->WasInputKeyJustPressed(EKeys::SpaceBar);
 if(!Choices.Contains(Target)||bNext){
  const int32 At=Choices.Find(Target);
  Target=Choices.Num()?Choices[(At+1)%Choices.Num()]:nullptr;
  SpecTarget=Target;
 }
 if(!Target){StopSpectate(PC); return;}
 if(!SpecCam){
  FActorSpawnParameters P; P.ObjectFlags|=RF_Transient;
  SpecCam=W->SpawnActor<ACameraActor>(ACameraActor::StaticClass(),FTransform::Identity,P);
  if(!SpecCam) return;
 }
 // Over the shoulder: behind and a little above their head, looking where they look.
 const AZSRunner* R=Cast<AZSRunner>(Target);
 const FRotator Look=R?R->GetBaseAimRotation():FRotator(0,Target->GetActorRotation().Yaw+180,0);  // bots face -X
 const FVector Head=R?R->GetActorLocation()+FVector(0,0,70):Target->GetActorLocation()+FVector(0,0,165);
 FVector Want=Head-FRotator(FMath::Clamp(float(Look.Pitch),-40.f,40.f),Look.Yaw,0).Vector()*230+FVector(0,0,25);
 // Keep the camera out of walls.
 FHitResult H;
 FCollisionQueryParams Q(SCENE_QUERY_STAT(ZSSpectate),false,Target);
 Q.AddIgnoredActor(this);
 if(W->SweepSingleByChannel(H,Head,Want,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(12),Q)) Want=H.Location;
 const float Blend=1.f-FMath::Exp(-12.f*Dt);
 const bool bSnap=PC->GetViewTarget()!=SpecCam;
 SpecCam->SetActorLocation(bSnap?Want:FMath::Lerp(SpecCam->GetActorLocation(),Want,Blend));
 SpecCam->SetActorRotation((Head+Look.Vector()*1000-SpecCam->GetActorLocation()).Rotation());
 if(bSnap) PC->SetViewTargetWithBlend(SpecCam,.25f);
}

void AZSRunner::StopSpectate(APlayerController* PC){
 SpecTarget=nullptr;
 if(PC&&SpecCam&&PC->GetViewTarget()==SpecCam) PC->SetViewTarget(this);
 if(SpecCam){SpecCam->Destroy(); SpecCam=nullptr;}
}

// ---------------------------------------------------------------------------------------------
// Pings

int32 AZSRunner::PingChoice() const {
 if(WheelDir.Size()<8) return -1;
 const float Deg=FMath::RadiansToDegrees(FMath::Atan2(WheelDir.Y,WheelDir.X));  // mouse up is +Y
 if(Deg>30&&Deg<150) return 0;          // up: enemy here
 return WheelDir.X>=0?1:2;               // down right: go here; down left: need help
}

void AZSRunner::ServerPing_Implementation(FVector_NetQuantize At,uint8 Kind){
 if(Team>1||Kind>2) return;
 const double Now=GetWorld()->GetTimeSeconds();
 if(Now-LastPingAt<.4) return;  // no spamming
 LastPingAt=Now;
 MulticastPing(At,Kind,Team,NetName());
}

void AZSRunner::MulticastPing_Implementation(FVector_NetQuantize At,uint8 Kind,uint8 FromTeam,const FString& Who){
 // Only the pinger's team sees it.
 const APlayerController* PC=GetWorld()?GetWorld()->GetFirstPlayerController():nullptr;
 const AZSRunner* Viewer=PC?Cast<AZSRunner>(PC->GetPawn()):nullptr;
 if(!Viewer||Viewer->Team!=FromTeam) return;
 if(UZSNet* Net=UZSNet::Get(this)) Net->AddPing(At,Kind,Who);
}

// ---------------------------------------------------------------------------------------------
// Lobby

void AZSRunner::ServerSetReady_Implementation(bool bInReady){bReady=bInReady;}

void AZSRunner::ServerPickTeam_Implementation(uint8 InTeam){
 const AZSNetMatch* Match=AZSNetMatch::Get(this);
 if(!Match||!Match->bTeams||InTeam>1||InTeam==Team) return;
 Team=InTeam;
 if(Match->bComp&&!Match->bLobby&&Match->Phase!=AZSNetMatch::PhaseBuy) HostSitOut();
 else HostRespawn(true);
}

void AZSRunner::ServerLobby_Implementation(uint8 Action){
 // Only the host's own body speaks for the host.
 const APlayerController* PC=Cast<APlayerController>(Controller);
 if(!PC||!PC->IsLocalController()) return;
 if(AZSNetMatch* Match=AZSNetMatch::Get(this)) Match->HostLobby(Action);
}

// ---------------------------------------------------------------------------------------------
// Grenades

void AZSRunner::ServerThrow_Implementation(bool bSmoke,FVector_NetQuantize From,FVector_NetQuantize Velocity){
 if(HP<=0) return;
 if(const AZSNetMatch* Match=AZSNetMatch::Get(this)) if(!Match->IsLive()) return;
 const double Now=GetWorld()->GetTimeSeconds();
 if(Now-LastThrowAt<.5) return;
 // From near the thrower, at a throwing speed.
 if(FVector::Dist(FVector(From),GetActorLocation())>250||FVector(Velocity).Size()>2600) return;
 LastThrowAt=Now;
 MulticastThrow(bSmoke,From,Velocity);
}

void AZSRunner::MulticastThrow_Implementation(bool bSmoke,FVector_NetQuantize From,FVector_NetQuantize Velocity){
 AZSGrenade::Throw(GetWorld(),this,bSmoke?EZSGrenade::Smoke:EZSGrenade::Flash,From,Velocity);
}

// ---------------------------------------------------------------------------------------------
// Body swap online

void AZSRunner::ServerEchoUp_Implementation(FVector_NetQuantize Feet,float Yaw,int16 EchoHP){
 if(HP<=0) return;
 if(const AZSNetMatch* Match=AZSNetMatch::Get(this)) if(!Match->IsLive()) return;
 if(FVector::Dist(FVector(Feet),GetActorLocation())>4000) return;  // further than any throw
 NetEcho.bUp=true; NetEcho.bDied=false;
 NetEcho.Feet=Feet; NetEcho.Yaw=Yaw;
 NetEcho.HP=int16(FMath::Clamp<int32>(EchoHP,1,100));
 if(IsLocallyControlled()) OnRep_NetEcho();
}

void AZSRunner::ServerSwap_Implementation(FVector_NetQuantize From,float FromYaw){
 if(HP<=0||!NetEcho.bUp) return;
 // The body you leave stands where you were (as your machine had it).
 const FVector Old=IsLocallyControlled()?FVector(From):(FVector::Dist(FVector(From),GetActorLocation()-FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight()))<400?FVector(From):GetActorLocation()-FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
 const FVector To=NetEcho.Feet;
 const float ToYaw=NetEcho.Yaw;
 // The bodies trade health.
 const int16 Arrive=NetEcho.HP;
 NetEcho.HP=int16(FMath::Clamp(HP,1,100));
 const int32 Before=HP;
 HP=FMath::Max(1,int32(Arrive));
 if(IsLocallyControlled()&&HP!=Before) OnRep_HP(Before);
 NetEcho.Feet=Old; NetEcho.Yaw=FromYaw; ++NetEcho.Swaps;
 if(!IsLocallyControlled()){
  // The owner's machine already moved; put the host's copy there too.
  const float Half=GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
  TeleportTo(To+FVector(0,0,Half+1),FRotator(0,ToYaw,0),false,true);
 }
 SeenSwaps=NetEcho.Swaps;  // the owner played it already
 if(IsLocallyControlled()) OnRep_NetEcho();
}

bool AZSRunner::HostEscapeDeath(){
 if(!HasAuthority()||!NetEcho.bUp) return false;
 const FVector To=NetEcho.Feet;
 const float Half=GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
 HP=FMath::Max(1,int32(NetEcho.HP));
 NetEcho.bUp=false; NetEcho.bDied=false; ++NetEcho.Escapes;
 TeleportTo(To+FVector(0,0,Half+1),FRotator(0,NetEcho.Yaw,0),false,true);
 if(AController* C=Controller) if(!IsLocallyControlled()) C->ClientSetLocation(To+FVector(0,0,Half+1),FRotator(0,NetEcho.Yaw,0));
 if(IsLocallyControlled()) OnRep_NetEcho();
 return true;
}

bool AZSRunner::HostHitEcho(int32 Damage){
 if(!HasAuthority()||!NetEcho.bUp) return false;
 NetEcho.HP=int16(FMath::Max(0,NetEcho.HP-Damage));
 if(NetEcho.HP>0) return false;
 NetEcho.bUp=false; NetEcho.bDied=true;
 if(IsLocallyControlled()) OnRep_NetEcho();
 return true;
}

// Every machine: make the local copy of this player's body 2 match the host's.
void AZSRunner::OnRep_NetEcho(){
 UZSSplit* S=Split.Get();
 if(!S) return;
 const bool bMine=IsLocallyControlled();
 AZSEcho* E=S->Echo.Get();
 const bool bLocalUp=E&&E->IsUp();
 const float Half=S->StandHalfHeight();
 // A death warp: the dying body shatters, you're in body 2 now.
 if(NetEcho.Escapes!=SeenEscapes){
  SeenEscapes=NetEcho.Escapes;
  AZSWarpBurst::Spawn(GetWorld(),GetActorLocation(),1.2f);
  if(bMine){S->Rules.DeathWarp(); S->SinceWarp=S->SinceDeathWarp=0;}
  if(E) E->Vanish(false);
  if(!bMine) S->Rules.ResetRound();
  ZSAudio::WarpIn(this,GetActorLocation(),bMine);
  return;
 }
 if(!NetEcho.bUp){
  if(bLocalUp){
   if(bMine&&NetEcho.bDied){S->Rules.EchoHurt(1000); S->SinceDenied=0;}
   E->Vanish(NetEcho.bDied);
   if(!bMine) S->Rules.ResetRound();
  }
  return;
 }
 if(bMine){SeenSwaps=NetEcho.Swaps; return;}  // the owner's machine runs its own body 2
 // Someone else's body 2: appear, or move after a swap (with the warp at both ends).
 if(!bLocalUp){S->Place(NetEcho.Feet,NetEcho.Yaw); SeenSwaps=NetEcho.Swaps; return;}
 if(NetEcho.Swaps!=SeenSwaps){
  SeenSwaps=NetEcho.Swaps;
  AZSWarpBurst::Spawn(GetWorld(),E->Feet()+FVector(0,0,Half),1);
  AZSWarpBurst::Spawn(GetWorld(),FVector(NetEcho.Feet)+FVector(0,0,Half),1);
  ZSAudio::WarpIn(this,GetActorLocation(),false);
 }
 if(FVector::Dist(E->Feet(),FVector(NetEcho.Feet))>20) E->StandAt(NetEcho.Feet,NetEcho.Yaw);
}
