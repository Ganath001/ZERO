#include "ZSMode.h"
#include "ZSArena.h"
#include "ZSCapture.h"
#include "ZSHudPro.h"
#include "ZSRange.h"
#include "ZSRunner.h"
#include "ZSSentinel.h"
#include "ZSStillpointLayout.h"
#include "ZSWeapons.h"
#include "ZSAudio.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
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
 BuildBomb();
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
 Bomb.Reset(); PlantSite=-1; LastEnd=EZSEnd::None; Defuser=nullptr; DefuseSeenAt=-1;
 bWasDefusing=false; BeepIn=Blink=Blast=0;
 if(BombActor) BombActor->SetActorHiddenInGame(true);
 if(BombLight) BombLight->SetIntensity(0);
 // Competitive rounds open with the buy phase behind the barrier.
 if(Play==EZSPlay::Competitive&&!Warmup){Econ.BeginRound(); SetBarrier(true); OpenBuy();}  // shop opens by itself, cursor showing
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
 TickBomb(Dt);  // beep light and blast flash, also on the result screen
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
 // Before the plant the round clock runs; once planted only the bomb's fuse matters.
 if(!Bomb.IsPlanted()) Clock=FMath::Max(0.f,Clock-Dt);
 else{
  const bool bDefusing=IsDefusing();
  if(bDefusing&&!bWasDefusing) ZSAudio::DefuseStart(this);  // you hear the defuse start
  bWasDefusing=bDefusing;
  if(Bomb.TickDefuse(Dt,bDefusing)){ZSAudio::BombDefused(this); EndRound(false,EZSEnd::Defused); return;}
  if((BeepIn-=Dt)<=0){BeepIn=Bomb.BeepInterval(); Blink=1; ZSAudio::BombBeep(this,BombLocation());}
  if(Bomb.TickFuse(Dt)){Detonate(); EndRound(true,EZSEnd::Detonated); return;}
 }
 // CS rules: wiping the defenders wins at any time. Dying, or the clock running out, loses only
 // before the plant; after it the bomb still has to be defused, even with you down.
 if(!Left) EndRound(true,EZSEnd::Eliminated);
 else if(!Bomb.IsPlanted()&&Player->HP<=0) EndRound(false,EZSEnd::Died);
 else if(!Bomb.IsPlanted()&&Clock<=0) EndRound(false,EZSEnd::TimeUp);
}

void AZSMode::EndRound(bool bWon,EZSEnd Why){
 Finish=ResultSeconds;
 LastEnd=Why;
 if(Play==EZSPlay::Competitive){
  Econ.EndRound(bWon);
  if(Player&&Player->HP<=0) Player->LoseLoadout();  // dead: bought guns and shield are lost
 }
 RP=FMath::Max(0,RP+(bWon?WinRP:-LossRP));
 GConfig->SetInt(TEXT("ZeroStrike"),TEXT("Rating"),RP,GGameUserSettingsIni);
 GConfig->Flush(false,GGameUserSettingsIni);
}

// ---------------------------------------------------------------------------------------------
// Bomb: plant, defuse, beeps and detonation (rules in ZSBomb.h)

void AZSMode::BuildBomb(){
 // A small dark charge with a red lamp on top, hidden until planted. No collision: it never
 // blocks a shot or a step.
 UStaticMesh* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
 UMaterialInterface* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 if(!Cube) return;
 auto* Body=GetWorld()->SpawnActor<AStaticMeshActor>(FVector::ZeroVector,FRotator::ZeroRotator);
 if(!Body) return;
 Body->SetMobility(EComponentMobility::Movable);
 Body->Tags.Add(TEXT("ZS.NoInstance"));
 auto Part=[&](UStaticMeshComponent* C,FVector Size,FVector At,FLinearColor Color){
  C->SetStaticMesh(Cube);
  C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  C->SetRelativeScale3D(Size/100);
  C->SetRelativeLocation(At);
  if(Mat){auto* M=UMaterialInstanceDynamic::Create(Mat,C); M->SetVectorParameterValue(TEXT("Color"),Color); C->SetMaterial(0,M);}
 };
 Part(Body->GetStaticMeshComponent(),FVector(42,28,16),FVector(0,0,8),FLinearColor(.02f,.022f,.025f));
 auto* Panel=NewObject<UStaticMeshComponent>(Body);
 Panel->SetupAttachment(Body->GetRootComponent());
 Part(Panel,FVector(20,16,2),FVector(-6,0,17),FLinearColor(.12f,.13f,.12f));
 Panel->RegisterComponent();
 auto* Lamp=NewObject<UStaticMeshComponent>(Body);
 Lamp->SetupAttachment(Body->GetRootComponent());
 Part(Lamp,FVector(5,5,4),FVector(12,0,18),FLinearColor(.9f,.02f,.02f));
 Lamp->RegisterComponent();
 BombLight=NewObject<UPointLightComponent>(Body);
 BombLight->SetupAttachment(Body->GetRootComponent());
 BombLight->SetRelativeLocation(FVector(12,0,30));
 BombLight->SetLightColor(FLinearColor(1,.05f,.03f));
 BombLight->SetAttenuationRadius(450);
 BombLight->SetCastShadows(false);
 BombLight->SetIntensityUnits(ELightUnits::Candelas);
 BombLight->SetIntensity(0);
 BombLight->RegisterComponent();
 Body->SetActorHiddenInGame(true);
 BombActor=Body;
}

void AZSMode::ShowBomb(const FVector& At){
 Bomb.X=At.X; Bomb.Y=At.Y; Bomb.Z=At.Z;
 if(!BombActor) return;
 BombActor->SetActorLocationAndRotation(At,FRotator(0,Player?Player->GetActorRotation().Yaw:0,0));
 TArray<UStaticMeshComponent*> Parts; BombActor->GetComponents<UStaticMeshComponent>(Parts);
 for(UStaticMeshComponent* C:Parts) C->SetVisibility(true);  // Detonate hid them
 BombActor->SetActorHiddenInGame(false);
}

bool AZSMode::UpdatePlant(float Dt,bool bHolding){
 if(!Player||!IsRoundLive()||Bomb.State!=EZSBomb::Carried){PlantSite=-1; return false;}
 const FVector L=Player->GetActorLocation();
 PlantSite=FZSBomb::SiteAt(L.X,L.Y);
 if(Bomb.TickPlant(Dt,bHolding,PlantSite)){
  const float Half=Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
  ShowBomb(L-FVector(0,0,Half));  // at the feet: always a walkable spot a bot can reach
  Econ.OnPlant();
  ZSAudio::BombPlanted(this);
  BeepIn=.6f;
  return false;
 }
 return Bomb.Plant>0;
}

void AZSMode::NoteDefusing(AZSSentinel* Bot){
 if(!Bot||Bot->IsDown()||!Bomb.IsPlanted()) return;
 if(FVector::Dist2D(Bot->GetActorLocation(),BombLocation())>FZSBomb::DefuseReach) return;
 Defuser=Bot;
 DefuseSeenAt=GetWorld()->GetTimeSeconds();
}

bool AZSMode::IsDefusing() const {
 return Bomb.IsPlanted()&&Defuser&&!Defuser->IsDown()&&GetWorld()->GetTimeSeconds()-DefuseSeenAt<.15;
}

void AZSMode::TickBomb(float Dt){
 if(!BombLight) return;
 Blink=FMath::Max(0.f,Blink-Dt*7);
 Blast=FMath::Max(0.f,Blast-Dt*1.4f);
 if(Blast>0){
  BombLight->SetAttenuationRadius(4000);
  BombLight->SetLightColor(FLinearColor(1,.55f,.25f));
  BombLight->SetIntensity(3000*Blast*Blast);
 }else{
  BombLight->SetAttenuationRadius(450);
  BombLight->SetLightColor(FLinearColor(1,.05f,.03f));
  BombLight->SetIntensity(Bomb.IsPlanted()?15*Blink:0);
 }
}

void AZSMode::Detonate(){
 const FVector At=BombLocation();
 ZSAudio::BombBlast(this,At);
 Blast=1;
 if(BombActor){
  // Keep the actor (its light makes the flash) but hide the charge itself.
  TArray<UStaticMeshComponent*> Parts; BombActor->GetComponents<UStaticMeshComponent>(Parts);
  for(UStaticMeshComponent* C:Parts) C->SetVisibility(false);
  BombActor->SetActorHiddenInGame(false);
 }
 if(Player&&FVector::Dist(Player->GetActorLocation(),At)<FZSBomb::BlastRadius) Player->HP=0;
 for(AZSSentinel* Bot:Sentinels)
  if(Bot&&!Bot->IsDown()&&FVector::Dist(Bot->GetActorLocation(),At)<FZSBomb::BlastRadius)
   Bot->TakeShot(1000,Bot->GetActorLocation(),false);
}
