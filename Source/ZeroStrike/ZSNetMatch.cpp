#include "ZSNetMatch.h"
#include "ZSMode.h"
#include "ZSRunner.h"
#include "ZSSentinel.h"
#include "ZSArena.h"
#include "ZSAudio.h"
#include "ZSVfx.h"
#include "ZSNet.h"
#include "ZSBomb.h"
#include "ZSStillpointLayout.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/GameStateBase.h"
#include "ZSTactics.h"
#include "HAL/IConsoleManager.h"

AZSNetMatch::AZSNetMatch(){
 PrimaryActorTick.bCanEverTick=true;
 bReplicates=true;
 bAlwaysRelevant=true;
 SetNetUpdateFrequency(30.f);  // bot positions: guests smooth between updates
 SetMinNetUpdateFrequency(10.f);
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AZSNetMatch::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const {
 Super::GetLifetimeReplicatedProps(OutLifetimeProps);
 DOREPLIFETIME(AZSNetMatch,bTeams);
 DOREPLIFETIME(AZSNetMatch,Score);
 DOREPLIFETIME(AZSNetMatch,OverFor);
 DOREPLIFETIME(AZSNetMatch,Winner);
 DOREPLIFETIME(AZSNetMatch,Bots);
 DOREPLIFETIME(AZSNetMatch,bComp);
 DOREPLIFETIME(AZSNetMatch,bLobby);
 DOREPLIFETIME(AZSNetMatch,BotLevel);
 DOREPLIFETIME(AZSNetMatch,Phase);
 DOREPLIFETIME(AZSNetMatch,PhaseEnd);
 DOREPLIFETIME(AZSNetMatch,Round);
 DOREPLIFETIME(AZSNetMatch,RoundWinner);
 DOREPLIFETIME(AZSNetMatch,RoundWhy);
 DOREPLIFETIME(AZSNetMatch,BombState);
 DOREPLIFETIME(AZSNetMatch,BombPos);
 DOREPLIFETIME(AZSNetMatch,BombRunner);
 DOREPLIFETIME(AZSNetMatch,BombBot);
 DOREPLIFETIME(AZSNetMatch,BombFuse);
 DOREPLIFETIME(AZSNetMatch,BombPlant);
 DOREPLIFETIME(AZSNetMatch,BombDefuse);
 DOREPLIFETIME(AZSNetMatch,BombSite);
 DOREPLIFETIME(AZSNetMatch,BotSite);
 DOREPLIFETIME(AZSNetMatch,UsingRunner);
}

AZSNetMatch* AZSNetMatch::Get(const UObject* Ctx){
 UWorld* W=Ctx?Ctx->GetWorld():nullptr;
 if(!W) return nullptr;
 for(TActorIterator<AZSNetMatch> It(W);It;++It) return *It;
 return nullptr;
}

AZSNetMatch* AZSNetMatch::Create(UWorld* World,bool bTeams,bool bInComp){
 if(!World||World->GetNetMode()==NM_Client) return nullptr;
 if(AZSNetMatch* M=Get(World)) return M;
 AZSNetMatch* M=World->SpawnActor<AZSNetMatch>();
 if(M){M->bTeams=bTeams||bInComp; M->bComp=bInComp; M->bLobby=M->bTeams; M->HostLobby(28);}  // normal bots
 return M;
}

float AZSNetMatch::PhaseLeft() const {
 const UWorld* W=GetWorld();
 if(!W) return 0;
 const AGameStateBase* GS=W->GetGameState();
 const double Now=GS?GS->GetServerWorldTimeSeconds():W->GetTimeSeconds();
 return FMath::Max(0.f,float(PhaseEnd-Now));
}

// Bots stand with their pivot on the floor (ZSArena::SentinelStart's height), not a capsule's.
static FVector BotSpot(const FVector& At){return FVector(At.X,At.Y,ZSArena::SentinelStart(0).Z);}

int32 AZSNetMatch::TeamOf(const AZSSentinel* Bot){return Bot&&Bot->bAlly?1:0;}

FString AZSNetMatch::BotName(const AZSSentinel* Bot){
 if(!Bot) return TEXT("BOT");
 const int32 N=Bot->bAlly?Bot->Index-ZSArena::SentinelCount+1:Bot->Index+1;
 return FString::Printf(TEXT("%s BOT %d"),TeamName(TeamOf(Bot)),N);
}

AZSSentinel* AZSNetMatch::BotByIndex(const AZSMode* Mode,int32 Index){
 if(!Mode) return nullptr;
 if(Index<ZSArena::SentinelCount) return Mode->Sentinels.IsValidIndex(Index)?Mode->Sentinels[Index].Get():nullptr;
 const int32 A=Index-ZSArena::SentinelCount;
 return Mode->Allies.IsValidIndex(A)?Mode->Allies[A].Get():nullptr;
}

int32 AZSNetMatch::Humans(int32 Team) const {
 int32 N=0;
 for(TActorIterator<AZSRunner> It(GetWorld());It;++It) if(It->Team==Team) ++N;
 return N;
}

int32 AZSNetMatch::PickTeam() const {
 return Humans(1)<=Humans(0)?1:0;
}

FVector AZSNetMatch::SpawnFor(int32 Team,const AZSRunner* Who) const {
 // Each side's spawn room (Blue: attackers' room, Red: defenders'), five spots in each.
 using namespace ZSStillpointLayout;
 static constexpr FPx Offsets[]={{0,0},{-28,-40},{27,-40},{-28,30},{27,30}};
 // Competitive: the attacking side (Blue until halftime) uses the attackers' room.
 const bool bAtkRoom=bComp?Team==AttackTeam():Team==1;
 const FPx Home=bAtkRoom?SpawnAttack:SpawnDefend;
 FVector Best=ZSArena::PlayerStart;
 float BestScore=-1;
 for(const FPx& O:Offsets){
  const FPx At=bAtkRoom?FPx{Home.X+O.X,Home.Y+O.Y}:FPx{Home.X-O.X,Home.Y-O.Y};
  float X,Y; FZSBomb::PxToWorld(At,X,Y);
  const FVector S(X,Y,ZSArena::PlayerStart.Z+20);
  // Free-for-all: the spot farthest from everyone; teams: farthest from the other team.
  float Nearest=1e9f;
  for(TActorIterator<AZSRunner> It(GetWorld());It;++It)
   if(*It!=Who&&It->HP>0&&(!bTeams||bComp||It->Team!=Team)) Nearest=FMath::Min(Nearest,float(FVector::Dist(S,It->GetActorLocation())));
  const float SpotScore=Nearest+FMath::FRandRange(0.f,200.f);
  if(SpotScore>BestScore){BestScore=SpotScore; Best=S;}
 }
 return Best;
}

void AZSNetMatch::NoteKill(int32 Team){
 if(!HasAuthority()||!bTeams||bComp||OverFor>0||Team<0||Team>1) return;  // Competitive scores rounds
 if(++Score[Team]>=GoalKills){Winner=Team; OverFor=OverSeconds;}
}

void AZSNetMatch::NoteBotShot(AZSSentinel* Bot,const FVector& End,bool bHit){
 AZSNetMatch* M=Get(Bot);
 if(!M||!M->HasAuthority()||!Bot) return;
 for(FZSBotNet& S:M->Bots) if(S.Index==Bot->Index){++S.Shots; S.ShotEnd=End; S.bShotHit=bHit; return;}
}

void AZSNetMatch::MulticastFeed_Implementation(const FString& Line){
 if(UZSNet* Net=UZSNet::Get(this)) Net->AddFeed(Line);
}

void AZSNetMatch::Tick(float Dt){
 Super::Tick(Dt);
 if(HasAuthority()) HostTick(Dt);
 else GuestTick(Dt);
}

// ---------------------------------------------------------------------------------------------
// Host

void AZSNetMatch::HostTick(float Dt){
 AZSMode* Mode=AZSMode::Find(this);
 if(!Mode) return;
 const int32 Total=Mode->Sentinels.Num()+Mode->Allies.Num();
 DownFor.SetNumZeroed(Total);

 // Match won: banner, then everyone starts over.
 if(OverFor>0&&(OverFor-=Dt)<=0){OverFor=0; RestartMatch();}
 if(bComp&&!bLobby) CompTick(Dt);

 // Bots play the slots friends don't: Red has up to 5 sentinels, Blue up to 4 teammates
 // (the fifth Blue slot is always a person, the host or a friend).
 // Competitive: slots change only in the buy phase (a bot doesn't appear mid-round).
 if((BalanceIn-=Dt)<=0&&(!bComp||Phase==PhaseBuy)){
  BalanceIn=1;
  const int32 RedBots=bTeams?FMath::Clamp(TeamSize-Humans(0),0,Mode->Sentinels.Num()):0;
  const int32 BlueBots=bTeams?FMath::Clamp(TeamSize-Humans(1),0,Mode->Allies.Num()):0;
  auto Apply=[&](const TArray<TObjectPtr<AZSSentinel>>& Side,int32 Playing){
   for(int32 I=0;I<Side.Num();++I){
    AZSSentinel* Bot=Side[I];
    if(!Bot) continue;
    const bool bWant=I<Playing;
    if(bWant==Bot->bNetActive) continue;
    Bot->bNetActive=bWant;
    if(bWant){
     Bot->ResetForRound();
     Bot->SetActorLocation(BotSpot(SpawnFor(TeamOf(Bot),nullptr)));
    }else Bot->NetDeactivate();
   }
  };
  Apply(Mode->Sentinels,RedBots);
  Apply(Mode->Allies,BlueBots);
 }

 // Down bots come back at their side's spawn.
 Bots.SetNum(Total);
 for(int32 I=0;I<Total;++I){
  AZSSentinel* Bot=BotByIndex(Mode,I);
  FZSBotNet& S=Bots[I];
  S.Index=uint8(I);
  if(!Bot){S.Life=-1; continue;}
  if(Bot->bNetActive&&Bot->IsDown()&&OverFor<=0&&!bComp){  // Competitive: down until next round
   if((DownFor[I]+=Dt)>=BotRespawnSeconds){
    DownFor[I]=0;
    Bot->ResetForRound();
    Bot->SetActorLocation(BotSpot(SpawnFor(TeamOf(Bot),nullptr)));
   }
  }else DownFor[I]=0;
  S.Life=Bot->bNetActive?int8(FMath::Clamp(Bot->Life,0,100)):int8(-1);
  S.Pos=Bot->GetActorLocation();
  S.Yaw=FRotator::CompressAxisToShort(Bot->GetActorRotation().Yaw);
 }
}

void AZSNetMatch::RestartMatch(){
 Score[0]=Score[1]=0; Winner=-1;
 Round=0; LossStreak[0]=LossStreak[1]=0;  // Competitive: CompTick starts round 1
 for(TActorIterator<AZSRunner> It(GetWorld());It;++It) It->HostRestart();
 if(AZSMode* Mode=AZSMode::Find(this)){
  for(int32 I=0;I<Bots.Num();++I) if(AZSSentinel* Bot=BotByIndex(Mode,I)) if(Bot->bNetActive){
   Bot->ResetForRound();
   Bot->SetActorLocation(BotSpot(SpawnFor(TeamOf(Bot),nullptr)));
  }
 }
}

// ---------------------------------------------------------------------------------------------
// Guest

void AZSNetMatch::GuestTick(float Dt){
 AZSMode* Mode=AZSMode::Find(this);
 if(!Mode) return;
 SeenShots.SetNumZeroed(Bots.Num());
 SeenLife.SetNum(Bots.Num());
 const float Blend=1.f-FMath::Exp(-14.f*Dt);
 // Bots the host isn't sending (free-for-all) stay hidden.
 const int32 Total=Mode->Sentinels.Num()+Mode->Allies.Num();
 for(int32 I=Bots.Num();I<Total;++I) if(AZSSentinel* Bot=BotByIndex(Mode,I)) if(Bot->bNetActive){Bot->bNetActive=false; Bot->NetDeactivate();}
 for(int32 I=0;I<Bots.Num();++I){
  const FZSBotNet& S=Bots[I];
  AZSSentinel* Bot=BotByIndex(Mode,S.Index);
  if(!Bot) continue;
  if(S.Life<0){
   if(Bot->bNetActive){Bot->bNetActive=false; Bot->NetDeactivate();}
   SeenLife[I]=-1;
   continue;
  }
  const FVector Target=S.Pos;
  // Back in play or respawned: snap to the host's spot with full health.
  if(!Bot->bNetActive||(SeenLife[I]<=0&&S.Life>0)){
   Bot->bNetActive=true;
   Bot->ResetForRound();
   Bot->SetActorLocation(Target);
  }
  // Health: hits flinch the body, the killing hit drops it.
  if(S.Life<Bot->Life){
   if(S.Life<=0&&!Bot->IsDown()){
    const FVector Dir=(Target-FVector(S.ShotEnd)).GetSafeNormal2D();
    Bot->TakeShot(Bot->Life,Bot->GetActorLocation()+FVector(0,0,20),false,Dir);
   }else Bot->Life=S.Life;
  }
  SeenLife[I]=S.Life;
  if(!Bot->IsDown()){
   const FVector Now=Bot->GetActorLocation();
   Bot->SetActorLocation(FVector::Dist(Now,Target)>300?Target:FMath::Lerp(Now,Target,Blend));
   const float Yaw=FRotator::DecompressAxisFromShort(S.Yaw);
   FRotator R=Bot->GetActorRotation();
   R.Yaw=FMath::Lerp(float(R.Yaw),float(R.Yaw)+FRotator::NormalizeAxis(Yaw-float(R.Yaw)),Blend);
   Bot->SetActorRotation(R);
  }
  // Shots fired since the last update: sound, fire animation, tracer.
  if(S.Shots!=SeenShots[I]){
   const bool bFirst=SeenShots[I]==0&&S.Shots>1;  // just joined: don't replay old shots
   SeenShots[I]=S.Shots;
   if(!bFirst&&!Bot->IsDown()){
    const FVector Origin=Bot->GetActorLocation()+FVector(0,0,140);
    ZSAudio::EnemyShot(Bot,Origin);
    Bot->OnFired();
    if(AZSVfx* Fx=AZSVfx::Get(Bot)) Fx->EnemyShot(Bot,-Bot->GetActorForwardVector(),S.ShotEnd,S.bShotHit);
   }
  }
 }
}

// ---------------------------------------------------------------------------------------------
// Competitive (host)

void AZSNetMatch::NoteBotPlanting(AZSSentinel* Bot){
 if(AZSNetMatch* M=Get(Bot)) if(M->HasAuthority()&&M->BombBot==Bot->Index) M->bBotPlanting=true;
}

void AZSNetMatch::NoteBotDefusing(AZSSentinel* Bot){
 AZSNetMatch* M=Get(Bot);
 if(!M||!M->HasAuthority()||!Bot||!M->Bomb.IsPlanted()||TeamOf(Bot)==M->AttackTeam()) return;
 if(FVector::Dist2D(Bot->GetActorLocation(),FVector(M->BombPos))<=FZSBomb::DefuseReach) M->bBotDefusing=true;
}

void AZSNetMatch::HostDropBomb(AZSRunner* R){
 if(!HasAuthority()||!bComp||Phase!=PhaseLive||Bomb.State!=EZSBomb::Carried||BombRunner!=R||!R) return;
 // A step in front of them, on the floor.
 DropBombAt(R->GetActorLocation()+R->GetActorForwardVector()*80);
}

void AZSNetMatch::DropBombAt(const FVector& At){
 FCollisionQueryParams Q(NAME_None,false);
 for(TActorIterator<AZSRunner> It(GetWorld());It;++It) Q.AddIgnoredActor(*It);
 FHitResult H;
 const FVector From=At+FVector(0,0,60);
 const FVector Floor=GetWorld()->LineTraceSingleByChannel(H,From,From-FVector(0,0,500),ECC_Visibility,Q)?H.ImpactPoint:At-FVector(0,0,90);
 Bomb.X=Floor.X; Bomb.Y=Floor.Y; Bomb.Z=Floor.Z;
 Bomb.Drop();
 BombRunner=nullptr; BombBot=-1;
 MirrorBomb();
}

void AZSNetMatch::MirrorBomb(){
 BombState=uint8(Bomb.State);
 if(Bomb.State!=EZSBomb::Carried) BombPos=FVector(Bomb.X,Bomb.Y,Bomb.Z);
 BombFuse=Bomb.Fuse; BombPlant=Bomb.Plant; BombDefuse=Bomb.Defuse; BombSite=int8(Bomb.Site);
}

void AZSNetMatch::StartRound(){
 AZSMode* Mode=AZSMode::Find(this);
 UWorld* W=GetWorld();
 ++Round;
 const bool bHalf=Round==FZSEconomy::HalfRounds+1;
 const bool bPistol=Round==1||bHalf;
 if(bHalf){LossStreak[0]=LossStreak[1]=0; MulticastFeed(TEXT("HALFTIME   -   SIDES SWITCH"));}
 Phase=PhaseBuy;
 PhaseEnd=float(W->GetTimeSeconds())+CompBuySeconds;
 RoundWinner=-1; RoundWhy=0; UsingRunner=nullptr;
 // People: everyone back at their side's spawn. Survivors keep their guns, except on the two
 // pistol rounds; halftime also puts the money back to the start.
 for(TActorIterator<AZSRunner> It(W);It;++It){
  AZSRunner* R=*It;
  if(R->Team>1) continue;
  if(bPistol) R->Credits=FZSEconomy::Start;
  R->HostRespawn(bPistol||R->HP<=0);
 }
 // Bots too.
 if(Mode) for(int32 I=0;I<Mode->Sentinels.Num()+Mode->Allies.Num();++I)
  if(AZSSentinel* Bot=BotByIndex(Mode,I)) if(Bot->bNetActive){
   Bot->ResetForRound();
   Bot->SetActorLocation(BotSpot(SpawnFor(TeamOf(Bot),nullptr)));
  }
 Bomb.Reset();
 AssignBomb();
 BotSite=int8(FMath::RandRange(0,1));
 MirrorBomb();
 MulticastFeed(FString::Printf(TEXT("ROUND %d   -   %s ATTACK"),Round,TeamName(AttackTeam())));
}

// The bomb goes to a random attacker, person or bot.
void AZSNetMatch::AssignBomb(){
 AZSMode* Mode=AZSMode::Find(this);
 UWorld* W=GetWorld();
 BombRunner=nullptr; BombBot=-1;
 const int32 Atk=AttackTeam();
 TArray<AZSRunner*> People; TArray<int32> BotIdx;
 for(TActorIterator<AZSRunner> It(W);It;++It) if(It->Team==Atk) People.Add(*It);
 if(Mode) for(int32 I=0;I<Mode->Sentinels.Num()+Mode->Allies.Num();++I)
  if(AZSSentinel* Bot=BotByIndex(Mode,I)) if(Bot->bNetActive&&TeamOf(Bot)==Atk) BotIdx.Add(I);
 const int32 Pick=People.Num()+BotIdx.Num()>0?FMath::RandRange(0,People.Num()+BotIdx.Num()-1):-1;
 if(Pick>=0&&Pick<People.Num()) BombRunner=People[Pick];
 else if(Pick>=People.Num()) BombBot=int8(BotIdx[Pick-People.Num()]);
}

void AZSNetMatch::EndRound(int32 Won,uint8 Why){
 Phase=PhaseOver;
 PhaseEnd=float(GetWorld()->GetTimeSeconds())+CompOverSeconds;
 RoundWinner=int8(Won); RoundWhy=Why; UsingRunner=nullptr;
 ++Score[Won];
 const int32 Lost=1-Won;
 for(TActorIterator<AZSRunner> It(GetWorld());It;++It){
  AZSRunner* R=*It;
  if(R->Team>1) continue;
  const int32 Income=R->Team==Won?FZSEconomy::WinIncome:FZSEconomy::LossIncome[FMath::Min(LossStreak[Lost],2)];
  R->Credits=FMath::Min(FZSEconomy::Cap,R->Credits+Income);
 }
 LossStreak[Won]=0;
 ++LossStreak[Lost];
 if(Score[Won]>=FZSEconomy::WinsNeeded){Winner=int8(Won); OverFor=OverSeconds;}
 const TCHAR* How=Why==uint8(EZSEnd::Defused)?TEXT("BOMB DEFUSED"):Why==uint8(EZSEnd::Detonated)?TEXT("BOMB DETONATED")
  :Why==uint8(EZSEnd::TimeUp)?TEXT("TIME RAN OUT"):TEXT("TEAM ELIMINATED");
 MulticastFeed(FString::Printf(TEXT("%s WINS THE ROUND   -   %s"),TeamName(Won),How));
}

void AZSNetMatch::Detonate(){
 const FVector At=BombPos;
 for(TActorIterator<AZSRunner> It(GetWorld());It;++It)
  if(It->HP>0&&FVector::Dist(It->GetActorLocation(),At)<FZSBomb::BlastRadius) It->HostKill(TEXT("THE BOMB"));
 if(AZSMode* Mode=AZSMode::Find(this))
  for(int32 I=0;I<Mode->Sentinels.Num()+Mode->Allies.Num();++I)
   if(AZSSentinel* Bot=BotByIndex(Mode,I))
    if(Bot->bNetActive&&!Bot->IsDown()&&FVector::Dist(Bot->GetActorLocation(),At)<FZSBomb::BlastRadius)
     Bot->TakeShot(1000,Bot->GetActorLocation(),false,(Bot->GetActorLocation()-At).GetSafeNormal());
}

void AZSNetMatch::CompTick(float Dt){
 if(OverFor>0) return;  // the match-over banner; RestartMatch starts round 1
 UWorld* W=GetWorld();
 AZSMode* Mode=AZSMode::Find(this);
 const float Now=float(W->GetTimeSeconds());
 if(Round==0){StartRound(); return;}
 if(Phase==PhaseBuy){
  // People join and bots take or give up slots during the buy phase: keep a valid carrier.
  const AZSSentinel* CarrierBot=Mode&&BombBot>=0?BotByIndex(Mode,BombBot):nullptr;
  const bool bValid=(BombRunner&&BombRunner->Team==AttackTeam())||(CarrierBot&&CarrierBot->bNetActive);
  if(!bValid) AssignBomb();
  if(Now>=PhaseEnd){Phase=PhaseLive; PhaseEnd=Now+CompRoundSeconds;}
  return;
 }
 if(Phase==PhaseOver){
  if(Now>=PhaseEnd) StartRound();
  return;
 }
 const int32 Atk=AttackTeam(), Def=1-Atk;
 const bool bBotPlant=bBotPlanting, bBotDefuse=bBotDefusing;
 bBotPlanting=bBotDefusing=false;
 UsingRunner=nullptr;

 // Who is still standing.
 int32 Alive[2]={0,0};
 for(TActorIterator<AZSRunner> It(W);It;++It) if(It->Team<=1&&It->HP>0) ++Alive[It->Team];
 if(Mode) for(int32 I=0;I<Mode->Sentinels.Num()+Mode->Allies.Num();++I)
  if(AZSSentinel* Bot=BotByIndex(Mode,I)) if(Bot->bNetActive&&!Bot->IsDown()) ++Alive[TeamOf(Bot)];

 // The carrier: the bomb moves with them, and falls where they go down.
 if(Bomb.State==EZSBomb::Carried){
  AZSSentinel* CarrierBot=Mode&&BombBot>=0?BotByIndex(Mode,BombBot):nullptr;
  if(BombRunner){
   if(BombRunner->HP<=0||BombRunner->Team!=Atk) DropBombAt(BombRunner->GetActorLocation());
   else BombPos=BombRunner->GetActorLocation();
  }else if(CarrierBot){
   if(CarrierBot->IsDown()||!CarrierBot->bNetActive) DropBombAt(CarrierBot->GetActorLocation());
   else BombPos=CarrierBot->GetActorLocation();
  }
 }
 // A dropped bomb: the first standing attacker to walk over it picks it up.
 if(Bomb.State==EZSBomb::Dropped){
  const FVector At=FVector(Bomb.X,Bomb.Y,Bomb.Z);
  for(TActorIterator<AZSRunner> It(W);It;++It)
   if(It->Team==Atk&&It->HP>0&&FVector::Dist2D(It->GetActorLocation(),At)<FZSBomb::PickupReach&&FMath::Abs(It->GetActorLocation().Z-88-At.Z)<150){
    Bomb.PickUp(-1); BombRunner=*It; break;
   }
  if(Bomb.State==EZSBomb::Dropped&&Mode)
   for(int32 I=0;I<Mode->Sentinels.Num()+Mode->Allies.Num();++I)
    if(AZSSentinel* Bot=BotByIndex(Mode,I))
     if(Bot->bNetActive&&!Bot->IsDown()&&TeamOf(Bot)==Atk&&FVector::Dist2D(Bot->GetActorLocation(),At)<FZSBomb::PickupReach){
      Bomb.PickUp(I); BombBot=int8(I); break;
     }
 }
 // Planting: the carrier holds E (or the carrying bot works on it) inside a site.
 if(Bomb.State==EZSBomb::Carried){
  bool bHolding=false; int32 OnSite=-1; FVector Feet=BombPos;
  if(BombRunner&&BombRunner->bUseHeld){
   Feet=BombRunner->GetActorLocation();
   OnSite=FZSBomb::SiteAt(float(Feet.X),float(Feet.Y));
   bHolding=OnSite>=0;
   if(bHolding) UsingRunner=BombRunner;
  }else if(BombBot>=0&&bBotPlant){
   OnSite=FZSBomb::SiteAt(float(Feet.X),float(Feet.Y));
   bHolding=OnSite>=0;
  }
  if(Bomb.TickPlant(Dt,bHolding,OnSite)){
   DropBombAt(Feet);  // finds the floor; then it's planted there
   Bomb.State=EZSBomb::Planted; Bomb.Site=OnSite; Bomb.Fuse=FZSBomb::FuseSeconds;
   if(UsingRunner) UsingRunner->Credits=FMath::Min(FZSEconomy::Cap,UsingRunner->Credits+FZSEconomy::PlantBonus);
   UsingRunner=nullptr;
   MulticastFeed(FString::Printf(TEXT("BOMB PLANTED ON %s"),OnSite==0?TEXT("A"):TEXT("B")));
  }
 }else if(Bomb.IsPlanted()){
  // Defusing: a defender holding E at the bomb (or a bot working on it).
  bool bDefusing=bBotDefuse;
  const FVector At=FVector(Bomb.X,Bomb.Y,Bomb.Z);
  for(TActorIterator<AZSRunner> It(W);It;++It)
   if(It->Team==Def&&It->HP>0&&It->bUseHeld&&FVector::Dist2D(It->GetActorLocation(),At)<=FZSBomb::DefuseReach){
    bDefusing=true; UsingRunner=*It; break;
   }
  if(Bomb.TickDefuse(Dt,bDefusing)){MirrorBomb(); EndRound(Def,uint8(EZSEnd::Defused)); return;}
  if(Bomb.TickFuse(Dt)){MirrorBomb(); Detonate(); EndRound(Atk,uint8(EZSEnd::Detonated)); return;}
 }
 MirrorBomb();

 // How the round ends.
 if(!Bomb.IsPlanted()){
  if(Alive[Atk]==0){EndRound(Def,uint8(EZSEnd::Eliminated)); return;}
  if(Alive[Def]==0){EndRound(Atk,uint8(EZSEnd::Eliminated)); return;}
  if(Now>=PhaseEnd){EndRound(Def,uint8(EZSEnd::TimeUp)); return;}
 }else if(Alive[Def]==0){EndRound(Atk,uint8(EZSEnd::Eliminated)); return;}
}

void AZSNetMatch::HostLobby(uint8 Action){
 if(!HasAuthority()) return;
 switch(Action){
 case 25: if(bLobby){bComp=true; bTeams=true;} break;
 case 26: if(bLobby){bComp=false; bTeams=true;} break;
 case 27: case 28: case 29:{
  BotLevel=uint8(Action-27);
  // Bot skill (ZSTactics zs.ai.Skill) applies as each bot resets: at the start, and every spawn.
  static const float Skill[]={.35f,.65f,.92f};
  if(IConsoleVariable* V=IConsoleManager::Get().FindConsoleVariable(TEXT("zs.ai.Skill"))) V->Set(Skill[BotLevel],ECVF_SetByCode);
  break;}
 case 30:
  if(!bLobby) break;
  bLobby=false;
  for(TActorIterator<AZSRunner> It(GetWorld());It;++It) It->bReady=false;
  MulticastFeed(bComp?TEXT("MATCH STARTED   -   COMPETITIVE"):TEXT("MATCH STARTED   -   TEAMS"));
  RestartMatch();  // fresh scores, money and spawns; Competitive then starts round 1
  break;
 }
}
