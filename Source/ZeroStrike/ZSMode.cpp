#include "ZSMode.h"
#include "ZSArena.h"
#include "ZSCapture.h"
#include "ZSHudPro.h"
#include "ZSRange.h"
#include "ZSRunner.h"
#include "ZSSentinel.h"
#include "ZSStillpointLayout.h"
#include "ZSWeapons.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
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
 BuildBarrierWalls();
 GConfig->GetInt(TEXT("ZeroStrike"),TEXT("Rating"),RP,GGameUserSettingsIni);
 ResetRound();
 ZSCapture::Begin(this);  // -ZSPlay / -ZSShots command-line options (ZSCapture.h)
}

void AZSMode::StartMatch(){
 Warmup=false;
 Econ.NewMatch();
 if(Player) Player->SetLoadout(false);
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
 CloseBuy();
 Econ.NewMatch();
 if(Player){
  Player->Spawn=Play==EZSPlay::Range?ZSRange::PlayerSpot:ZSArena::PlayerStart;
  // Competitive starts with the pistol round: Sidewinder only. Elsewhere you get the AK too.
  Player->SetLoadout(Play!=EZSPlay::Competitive);
 }
 ResetRound();
}

void AZSMode::ResetRound(){
 if(Player) Player->ResetForRound();
 for(AZSSentinel* Bot:Sentinels) Bot->ResetForRound();
 Left=Sentinels.Num(); Clock=RoundSeconds; Finish=0; Attempts=Contacts=0;
 PlaceForMode();
 // Competitive rounds open with the buy phase behind the barrier.
 if(Play==EZSPlay::Competitive&&!Warmup){Econ.BeginRound(); SetBarrier(true);}
 else{Econ.Buy=0; SetBarrier(false);}
}

// ---------------------------------------------------------------------------------------------
// Buy phase and buy menu

void AZSMode::BuildBarrierWalls(){
 // One hidden, solid box along each blue barrier curtain (ZSStillpointLayout::Barriers), 6 m
 // tall. The curtains themselves are see-through decoration with no collision.
 using namespace ZSStillpointLayout;
 UStaticMesh* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
 if(!Cube) return;
 auto ToWorld=[](FPx P){return FVector2D(-(P.Y-MapCentre.Y)*PxToCm,(P.X-MapCentre.X)*PxToCm);};
 for(const auto& Bar:Barriers){
  const FVector2D A=ToWorld(Bar[0]), B=ToWorld(Bar[1]), Mid=(A+B)/2, D=B-A;
  const double Len=D.Size()+60;  // overlap the posts at each end
  auto* Wall=GetWorld()->SpawnActor<AStaticMeshActor>(FVector(Mid.X,Mid.Y,WallHeight/2),FRotator(0,FMath::RadiansToDegrees(FMath::Atan2(D.Y,D.X)),0));
  if(!Wall) continue;
  Wall->SetMobility(EComponentMobility::Movable);
  UStaticMeshComponent* C=Wall->GetStaticMeshComponent();
  C->SetStaticMesh(Cube);
  C->SetWorldScale3D(FVector(Len/100,.3f,WallHeight/100));
  C->SetCollisionProfileName(TEXT("BlockAllDynamic"));
  Wall->SetActorHiddenInGame(true);
  Wall->Tags.Add(TEXT("ZS.NoInstance"));
  Wall->SetActorEnableCollision(false);
  BarrierWalls.Add(Wall);
 }
}

void AZSMode::SetBarrier(bool bUp){
 for(AActor* Wall:BarrierWalls) if(Wall) Wall->SetActorEnableCollision(bUp);
 // The blue curtains show only while they're solid.
 for(TActorIterator<AActor> It(GetWorld());It;++It)
  if(It->ActorHasTag(TEXT("SpawnBarrier"))) It->SetActorHiddenInGame(!bUp);
}

void AZSMode::OpenBuy(){
 if(CanBuy()) bBuyOpen=true;
}

void AZSMode::CloseBuy(){
 if(!bBuyOpen) return;
 bBuyOpen=false; BuyAge=0;
}

void AZSMode::SkipBuy(){
 if(InBuyPhase()) Econ.Buy=FMath::Min(Econ.Buy,.01f);
}

bool AZSMode::Owns(int32 Item) const{
 if(!Player||Item<0||Item>=ZSWeapons::ItemCount) return false;
 if(Item<ZSWeapons::Count) return Player->Gear[0]==Item||Player->Gear[1]==Item;
 return Player->Shield>=ZSWeapons::Shields[Item-ZSWeapons::Count].Amount;
}

bool AZSMode::CanAfford(int32 Item) const{
 return FreeShop()||ZSWeapons::Price(Item)<=Econ.Credits;
}

bool AZSMode::Purchase(int32 Item){
 if(!Player||!CanBuy()||Item<0||Item>=ZSWeapons::ItemCount||Owns(Item)) return false;
 if(!FreeShop()&&!Econ.Spend(ZSWeapons::Price(Item))) return false;
 if(Item<ZSWeapons::Count) Player->GiveWeapon(Item);
 else Player->Shield=ZSWeapons::Shields[Item-ZSWeapons::Count].Amount;
 return true;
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
 if(IsRoundLive()) Econ.OnKill();
}

void AZSMode::Tick(float Dt){
 Super::Tick(Dt);
 if(!Player) return;
 ZSCapture::Tick(this,Dt);
 MenuAge+=Dt; ModeAge+=Dt; BuyAge+=Dt;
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
  if(Finish<=0){
   // Match over: back to practice with the final score up, Enter starts the next match.
   if(Econ.Complete()) Warmup=true;
   ResetRound();  // next round starts automatically
  }
  return;
 }
 if(Warmup||Play!=EZSPlay::Competitive) return;  // practice: clock frozen, nobody can lose
 if(Econ.Buy>0){
  Econ.Buy-=Dt;
  if(Econ.Buy<=0){Econ.Buy=0; SetBarrier(false); CloseBuy();}
  return;
 }
 Clock-=Dt;
 if(!Left||Player->HP<=0||Clock<=0) EndRound();
}

void AZSMode::EndRound(){
 Finish=ResultSeconds;
 if(Play==EZSPlay::Competitive){
  Econ.EndRound(Left==0);
  if(Player&&Player->HP<=0) Player->LoseLoadout();  // dead: bought guns and shield are lost
 }
 RP=FMath::Max(0,RP+(Left?-LossRP:WinRP));
 GConfig->SetInt(TEXT("ZeroStrike"),TEXT("Rating"),RP,GGameUserSettingsIni);
 GConfig->Flush(false,GGameUserSettingsIni);
}
