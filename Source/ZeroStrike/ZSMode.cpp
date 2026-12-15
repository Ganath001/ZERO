#include "ZSMode.h"
#include "ZSArena.h"
#include "ZSCapture.h"
#include "ZSHudPro.h"
#include "ZSRange.h"
#include "ZSRunner.h"
#include "ZSSentinel.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Misc/ConfigCacheIni.h"

AZSMode::AZSMode(){
 PrimaryActorTick.bCanEverTick=true;
 DefaultPawnClass=AZSRunner::StaticClass();
 HUDClass=AZSHudPro::StaticClass();
}

void AZSMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage){
 Super::InitGame(MapName,Options,ErrorMessage);
 GetWorld()->SpawnActor<APlayerStart>(ZSArena::PlayerStart,FRotator::ZeroRotator);
}

void AZSMode::BeginSession(AZSRunner* InPlayer){
 Player=InPlayer;
 ZSArena::Build(GetWorld(),Sentinels);
 ZSRange::Build(GetWorld());
 GConfig->GetInt(TEXT("ZeroStrike"),TEXT("Rating"),RP,GGameUserSettingsIni);
 ResetRound();
 ZSCapture::Begin(this);  // -ZSPlay / -ZSShots command-line options (ZSCapture.h)
}

void AZSMode::StartMatch(){
 Warmup=false;
 ResetRound();
}

void AZSMode::OpenMenu(){
 if(bMenuOpen) return;
 bMenuOpen=true; MenuAge=0;
}

void AZSMode::CloseMenu(){
 if(!bMenuOpen||Play==EZSPlay::None) return;
 bMenuOpen=false; ModeAge=0;
}

void AZSMode::ChooseMode(EZSPlay NewPlay){
 if(NewPlay==EZSPlay::None) return;
 Play=NewPlay;
 Warmup=false;
 bMenuOpen=false; ModeAge=0;
 RangeKills=0;
 for(float& R:Respawn) R=0;
 if(Player) Player->Spawn=Play==EZSPlay::Range?ZSRange::PlayerSpot:ZSArena::PlayerStart;
 ResetRound();
}

void AZSMode::ResetRound(){
 if(Player) Player->ResetForRound();
 for(AZSSentinel* Bot:Sentinels) Bot->ResetForRound();
 Left=Sentinels.Num(); Clock=RoundSeconds; Finish=0; Attempts=Contacts=0;
 PlaceForMode();
}

// Free Roam has no enemies; the Range moves the sentinels onto its lanes as still targets.
void AZSMode::PlaceForMode(){
 for(int32 I=0;I<Sentinels.Num();++I){
  AZSSentinel* Bot=Sentinels[I];
  if(!Bot) continue;
  if(Play==EZSPlay::FreeRoam){
   Bot->Life=0;
   Bot->SetActorEnableCollision(false);
   Bot->GetRootComponent()->SetVisibility(false,true);
  }else if(Play==EZSPlay::Range){
   Bot->SetActorLocation(ZSRange::TargetSpot(I));
   Bot->SetActorRotation(FRotator::ZeroRotator);
  }
 }
 if(Play==EZSPlay::FreeRoam) Left=0;
}

void AZSMode::OnSentinelDown(){
 if(Play==EZSPlay::Range){++RangeKills; return;}
 Left--;
}

// Shows the mouse cursor and lets clicks through while the menu is up; hides it in play.
void AZSMode::ApplyMenuInput(){
 auto* PC=Player?Cast<APlayerController>(Player->GetController()):nullptr;
 if(!PC||bool(PC->bShowMouseCursor)==bMenuOpen) return;
 PC->bShowMouseCursor=bMenuOpen;
 if(bMenuOpen){
  FInputModeGameAndUI In;
  In.SetHideCursorDuringCapture(false);
  In.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
  PC->SetInputMode(In);
 }else PC->SetInputMode(FInputModeGameOnly());
}

void AZSMode::Tick(float Dt){
 Super::Tick(Dt);
 if(!Player) return;
 ApplyMenuInput();
 ZSCapture::Tick(this,Dt);
 MenuAge+=Dt; ModeAge+=Dt;
 if(bMenuOpen) return;  // paused while the menu is up
 if(Play==EZSPlay::FreeRoam) return;
 if(Play==EZSPlay::Range){
  // Downed targets stand back up on their lane after a moment.
  for(int32 I=0;I<Sentinels.Num()&&I<int32(UE_ARRAY_COUNT(Respawn));++I){
   AZSSentinel* Bot=Sentinels[I];
   if(!Bot||!Bot->IsDown()){Respawn[I]=0; continue;}
   if((Respawn[I]+=Dt)<RangeRespawnSeconds) continue;
   Respawn[I]=0;
   Bot->ResetForRound();
   Bot->SetActorLocation(ZSRange::TargetSpot(I));
   Bot->SetActorRotation(FRotator::ZeroRotator);
  }
  return;
 }
 if(Finish>0){
  Finish-=Dt;
  if(Finish<=0) ResetRound();  // next round starts automatically
  return;
 }
 if(Warmup||Play!=EZSPlay::Competitive) return;  // practice: clock frozen, nobody can lose
 Clock-=Dt;
 if(!Left||Player->HP<=0||Clock<=0) EndRound();
}

void AZSMode::EndRound(){
 Finish=ResultSeconds;
 RP=FMath::Max(0,RP+(Left?-LossRP:WinRP));
 GConfig->SetInt(TEXT("ZeroStrike"),TEXT("Rating"),RP,GGameUserSettingsIni);
 GConfig->Flush(false,GGameUserSettingsIni);
}
