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
}

AZSNetMatch* AZSNetMatch::Get(const UObject* Ctx){
 UWorld* W=Ctx?Ctx->GetWorld():nullptr;
 if(!W) return nullptr;
 for(TActorIterator<AZSNetMatch> It(W);It;++It) return *It;
 return nullptr;
}

AZSNetMatch* AZSNetMatch::Create(UWorld* World,bool bTeams){
 if(!World||World->GetNetMode()==NM_Client) return nullptr;
 if(AZSNetMatch* M=Get(World)) return M;
 AZSNetMatch* M=World->SpawnActor<AZSNetMatch>();
 if(M) M->bTeams=bTeams;
 return M;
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
 const FPx Home=Team==1?SpawnAttack:SpawnDefend;
 FVector Best=ZSArena::PlayerStart;
 float BestScore=-1;
 for(const FPx& O:Offsets){
  const FPx At=Team==1?FPx{Home.X+O.X,Home.Y+O.Y}:FPx{Home.X-O.X,Home.Y-O.Y};
  float X,Y; FZSBomb::PxToWorld(At,X,Y);
  const FVector S(X,Y,ZSArena::PlayerStart.Z+20);
  // Free-for-all: the spot farthest from everyone; teams: farthest from the other team.
  float Nearest=1e9f;
  for(TActorIterator<AZSRunner> It(GetWorld());It;++It)
   if(*It!=Who&&It->HP>0&&(!bTeams||It->Team!=Team)) Nearest=FMath::Min(Nearest,float(FVector::Dist(S,It->GetActorLocation())));
  const float SpotScore=Nearest+FMath::FRandRange(0.f,200.f);
  if(SpotScore>BestScore){BestScore=SpotScore; Best=S;}
 }
 return Best;
}

void AZSNetMatch::NoteKill(int32 Team){
 if(!HasAuthority()||!bTeams||OverFor>0||Team<0||Team>1) return;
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

 // Bots play the slots friends don't: Red has up to 5 sentinels, Blue up to 4 teammates
 // (the fifth Blue slot is always a person, the host or a friend).
 if((BalanceIn-=Dt)<=0){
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
  if(Bot->bNetActive&&Bot->IsDown()&&OverFor<=0){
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
