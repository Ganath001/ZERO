#include "ZSMode.h"
#include "GameFramework/PlayerController.h"
#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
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
 // Stillpoint reference pixels (825,725) and (368,195), 9 cm/px, origin (560,470).
 if(ZSArena::PlayerStart.Equals(FVector(-1710,-3890,100),5)){
  Goals[0]=FVector(-2295,2385,0);
  Goals[1]=FVector(2475,-1728,0);
 }
 // Stillpoint can supply marker actors using tags without modifying this module.
 for(TActorIterator<AActor> It(GetWorld());It;++It){
  if(It->ActorHasTag(TEXT("SpawnBarrier"))) Gates.Add(TWeakObjectPtr<AActor>(*It));
  if(It->ActorHasTag(TEXT("ZS.SiteA"))) Goals[0]=It->GetActorLocation();
  if(It->ActorHasTag(TEXT("ZS.SiteB"))) Goals[1]=It->GetActorLocation();
 }
 GConfig->GetInt(TEXT("ZeroStrike"),TEXT("Rating"),RP,GGameUserSettingsIni);
 ResetRound();
}

void AZSMode::ShowGates(bool Visible){
 for(auto Gate:Gates) if(Gate.IsValid()) Gate->SetActorHiddenInGame(!Visible);
}

void AZSMode::StartMatch(){
 Drill=FZSDrill{};
 Warmup=false;
 ResetRound();
}

void AZSMode::ResetRound(){
 Zone=0;
 if(!Warmup) Drill.Begin();
 ShowGates(!Warmup);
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
  if(Finish<=0){Warmup=Drill.Complete();ResetRound();}  // next round starts automatically
  return;
 }
 Zone=0;
 for(int32 I=0;I<2;I++){
  FVector Center=Goals[I]+FVector(0,0,5);
  if(FVector::Dist2D(Player->GetActorLocation(),Center)<300) Zone=I+1;
  DrawDebugCircle(GetWorld(),Center,300,48,I?FColor::Cyan:FColor::Orange,false,0,0,5,FVector::ForwardVector,FVector::RightVector,false);
  DrawDebugString(GetWorld(),Center+FVector(0,0,180),I?TEXT("B"):TEXT("A"),nullptr,FColor::White,0,true);
 }
 auto* PC=Cast<APlayerController>(Player->GetController());
 if(Warmup||!PC)return;
 if(Drill.Buy>0){
  Drill.Shop(PC->WasInputKeyJustPressed(EKeys::B),PC->WasInputKeyJustPressed(EKeys::F),Dt);
  if(Drill.Buy<=0) ShowGates(false);
  return;
 }
 if(Drill.Step(Dt,Clock,Player->HP,Left,Zone,PC->IsInputKeyDown(EKeys::E))) EndRound();
}

void AZSMode::EndRound(){
 Finish=ResultSeconds;
 RP=FMath::Max(0,RP+(Drill.Won?WinRP:-LossRP));
 GConfig->SetInt(TEXT("ZeroStrike"),TEXT("Rating"),RP,GGameUserSettingsIni);
 GConfig->Flush(false,GGameUserSettingsIni);
}

