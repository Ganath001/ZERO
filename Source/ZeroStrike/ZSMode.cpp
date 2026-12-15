#include "ZSMode.h"
#include "ZSArena.h"
#include "ZSHud.h"
#include "ZSRunner.h"
#include "ZSSentinel.h"
#include "Engine/World.h"
#include "GameFramework/PlayerStart.h"
#include "Misc/ConfigCacheIni.h"

AZSMode::AZSMode(){
 PrimaryActorTick.bCanEverTick=true;
 DefaultPawnClass=AZSRunner::StaticClass();
 HUDClass=AZSHud::StaticClass();
}

void AZSMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage){
 Super::InitGame(MapName,Options,ErrorMessage);
 GetWorld()->SpawnActor<APlayerStart>(ZSArena::PlayerStart,FRotator::ZeroRotator);
}

void AZSMode::BeginSession(AZSRunner* InPlayer){
 Player=InPlayer;
 ZSArena::Build(GetWorld(),Sentinels);
 GConfig->GetInt(TEXT("ZeroStrike"),TEXT("Rating"),RP,GGameUserSettingsIni);
 ResetRound();
}

void AZSMode::StartMatch(){
 Warmup=false;
 ResetRound();
}

void AZSMode::ResetRound(){
 if(Player) Player->ResetForRound();
 for(AZSSentinel* Bot:Sentinels) Bot->ResetForRound();
 Left=Sentinels.Num(); Clock=RoundSeconds; Finish=0; Attempts=Contacts=0;
}

void AZSMode::OnSentinelDown(){
 Left--;
}

void AZSMode::Tick(float Dt){
 Super::Tick(Dt);
 if(!Player) return;
 if(Finish>0){
  Finish-=Dt;
  if(Finish<=0) ResetRound();  // next round starts automatically
  return;
 }
 if(Warmup) return;  // practice: clock frozen, nobody can lose
 Clock-=Dt;
 if(!Left||Player->HP<=0||Clock<=0) EndRound();
}

void AZSMode::EndRound(){
 Finish=ResultSeconds;
 RP=FMath::Max(0,RP+(Left?-LossRP:WinRP));
 GConfig->SetInt(TEXT("ZeroStrike"),TEXT("Rating"),RP,GGameUserSettingsIni);
 GConfig->Flush(false,GGameUserSettingsIni);
}
