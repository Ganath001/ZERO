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
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "ZSNet.h"
#include "ZSNetMatch.h"
#include "Kismet/GameplayStatics.h"

AZSMode::AZSMode(){
 PrimaryActorTick.bCanEverTick=true;
 DefaultPawnClass=AZSRunner::StaticClass();
 HUDClass=AZSHudPro::StaticClass();
}

void AZSMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage){
 Super::InitGame(MapName,Options,ErrorMessage);
 GetWorld()->SpawnActor<APlayerStart>(ZSArena::PlayerStart,FRotator::ZeroRotator);
 // Hosting an online game: more starts around the map, so friends joining don't all appear on
 // the same spot (the engine picks a free one at random).
 if(UGameplayStatics::HasOption(Options,TEXT("listen"))){
  GetWorld()->SpawnActor<APlayerStart>(DefenderSpawn(),FRotator::ZeroRotator);
  for(int32 I=0;I<ZSArena::SentinelCount;++I)
   GetWorld()->SpawnActor<APlayerStart>(ZSArena::SentinelStart(I)+FVector(0,0,20),FRotator::ZeroRotator);
 }
}

AZSMode* AZSMode::Find(const UObject* Ctx){
 UWorld* W=Ctx?Ctx->GetWorld():nullptr;
 if(!W) return nullptr;
 if(AZSMode* M=W->GetAuthGameMode<AZSMode>()) return M;
 if(W->GetNetMode()!=NM_Client) return nullptr;
 for(TActorIterator<AZSMode> It(W);It;++It) return *It;
 // Guest in an online game: make the local copy once.
 FActorSpawnParameters P;
 P.ObjectFlags|=RF_Transient;
 P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 return W->SpawnActor<AZSMode>(AZSMode::StaticClass(),FTransform::Identity,P);
}

void AZSMode::PreInitializeComponents(){
 // A game mode normally spawns the game state here. A guest already has the host's (it
 // replicates), so the local copy must not make a second one.
 if(GetWorld()&&GetWorld()->GetNetMode()==NM_Client){AActor::PreInitializeComponents(); return;}
 Super::PreInitializeComponents();
}

// Called by the player on this machine (AZSRunner::Tick, once it knows it is the one you
// control). Online, every machine builds the same level for itself: it isn't replicated.
void AZSMode::BuildWorld(){
 if(bBuilt) return;
 bBuilt=true;
 ZSArena::Build(GetWorld(),Sentinels,&Allies);
 ZSRange::Build(GetWorld());
 BuildBarrierWalls();
 BuildBomb();
 GConfig->GetInt(TEXT("ZeroStrike"),TEXT("Rating"),RP,GGameUserSettingsIni);
}

void AZSMode::BeginSession(AZSRunner* InPlayer){
 Player=InPlayer;
 BuildWorld();
 if(UZSNet::IsOnline(this)){StartOnline(); return;}
 ResetRound();
 ZSCapture::Begin(this);  // -ZSPlay / -ZSShots command-line options (ZSCapture.h)
}

// Online free-for-all: the bots aren't part of it (they only exist on one machine), the spawn
// barriers stay open, and everyone starts with the rifle. Respawns are the host's job
// (AZSRunner::ServerTick).
void AZSMode::StartOnline(){
 // Bots sit out until the match gives them a slot (ZSNetMatch: the host decides, guests copy).
 for(AZSSentinel* Bot:Sentinels) if(Bot){Bot->bNetActive=false; Bot->NetDeactivate();}
 for(AZSSentinel* Bot:Allies) if(Bot){Bot->bNetActive=false; Bot->NetDeactivate();}
 if(GetNetMode()!=NM_Client){
  const UZSNet* Net=UZSNet::Get(this);
  // -ZSComp / -ZSFfa on a "?listen" command line pick the online mode without the menu (testing).
  const bool bCmdComp=FParse::Param(FCommandLine::Get(),TEXT("ZSComp")), bCmdFfa=FParse::Param(FCommandLine::Get(),TEXT("ZSFfa"));
  AZSNetMatch* Made=AZSNetMatch::Create(GetWorld(),bCmdFfa?false:(bCmdComp||(Net?Net->bHostTeams:true)),bCmdComp||(Net&&Net->bHostComp));
  // -ZSStart skips the lobby (testing).
  if(Made&&FParse::Param(FCommandLine::Get(),TEXT("ZSStart"))) Made->bLobby=false;
 }
 Play=EZSPlay::Online;
 Warmup=false; Finish=0; Left=0; Clock=0;
 bMenuOpen=false; ModeAge=0;
 CloseBuy();
 Econ.NewMatch();
 SetBarrier(false);
 if(BombActor) BombActor->SetActorHiddenInGame(true);
 // Free-for-all starts with the rifle; Teams mode with the pistol and starting money (the host
 // strips the kit on every spawn too: AZSRunner::ClientRespawned).
 const AZSNetMatch* Match=AZSNetMatch::Get(this);
 if(Player) Player->SetLoadout(!(Match&&Match->bTeams));
}

void AZSMode::StartMatch(){
 Warmup=false;
 Impact=FZSImpact{};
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
 if(NewPlay==EZSPlay::None||NewPlay==EZSPlay::Online) return;
 // Picking a solo mode during an online game leaves it first (back to a solo game).
 if(UZSNet::IsOnline(this)){if(UZSNet* Net=UZSNet::Get(this)) Net->Leave(); return;}
 Play=NewPlay;
 Warmup=false;
 bMenuOpen=false; ModeAge=0;
 RangeKills=0;
 RoamReset=0; for(float& R:Respawn) R=0;
 CloseBuy();
 Impact=FZSImpact{};
 Econ.NewMatch();
 if(Player){
  Player->Spawn=Play==EZSPlay::Range?ZSRange::PlayerSpot:ZSArena::PlayerStart;
  // Competitive starts with the pistol round: Sidewinder only. Elsewhere you get the AK too.
  Player->SetLoadout(Play!=EZSPlay::Competitive);
 }
 ResetRound();
}

void AZSMode::ResetRound(){
 // Competitive: count the round first, so this round's side (halftime after 6) is known.
 const bool bScored=Play==EZSPlay::Competitive&&!Warmup;
 if(bScored){Econ.BeginRound();Impact.Begin();}
 if(Player&&Play==EZSPlay::Competitive){
  if(bScored&&Econ.Halftime()) Player->SetLoadout(false);  // halftime: back to pistols
  Player->Spawn=PlayerAttacks()?ZSArena::PlayerStart:DefenderSpawn();
 }
 if(Player) Player->ResetForRound();
 for(AZSSentinel* Bot:Sentinels) Bot->ResetForRound();
 for(AZSSentinel* Bot:Allies) if(Bot) Bot->ResetForRound();
 Left=Sentinels.Num(); Clock=RoundSeconds; Finish=0; Attempts=Contacts=0;
 PlaceForMode();
 if(bScored)for(const auto& Mate:Allies)if(Mate&&FZSImpact::Valid(Mate->Index+1))Impact.Alive[Mate->Index+1]=!Mate->IsDown();
 // The bomb: the player carries it when attacking, otherwise a random sentinel does and the
 // sentinels go for a random site.
 Bomb.Reset(PlayerAttacks()||!Sentinels.Num()?-1:FMath::RandRange(0,Sentinels.Num()-1));
 BotSite=FMath::RandRange(0,1);
 PlantSite=-1; LastEnd=EZSEnd::None; Defuser=nullptr; DefuseSeenAt=PlantSeenAt=-1;
 bWasDefusing=bPlayerDefusing=false; BeepIn=Blink=Blast=0; DropAge=99;
 if(BombActor) BombActor->SetActorHiddenInGame(true);
 if(BombLight) BombLight->SetIntensity(0);
 // Competitive rounds open with the buy phase behind the barrier.
 if(bScored){SetBarrier(true); OpenBuy();}  // shop opens by itself, cursor showing
 else{Econ.Buy=0; SetBarrier(false);}
}

FVector AZSMode::DefenderSpawn() const {
 float X,Y; FZSBomb::PxToWorld(ZSStillpointLayout::SpawnDefend,X,Y);
 return FVector(X,Y,ZSArena::PlayerStart.Z);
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

bool AZSMode::CanBuy() const {
 if(bMenuOpen) return false;
 if(IsTeamOnline()) return Player&&Player->HP>0&&Player->BuyTimeLeft()>0;
 return InBuyPhase()||FreeShop();
}

bool AZSMode::IsTeamOnline() const {
 if(!IsOnline()) return false;
 const AZSNetMatch* M=AZSNetMatch::Get(this);
 return M&&M->bTeams;
}

bool AZSMode::CanAfford(int32 Item) const{
 if(IsTeamOnline()) return Player&&ZSWeapons::Price(Item)<=Player->Credits;
 return FreeShop()||ZSWeapons::Price(Item)<=Econ.Credits;
}

bool AZSMode::Purchase(int32 Item){
 if(!Player||!CanBuy()||Item<0||Item>=ZSWeapons::ItemCount||Owns(Item)) return false;
 // Teams mode online: the host takes your money and hands the item over (ClientBought).
 if(IsTeamOnline()){
  if(!CanAfford(Item)) return false;
  Player->ServerBuy(uint8(Item));
  return true;
 }
 if(!FreeShop()&&!Econ.Spend(ZSWeapons::Price(Item))) return false;
 if(Item<ZSWeapons::Count) Player->GiveWeapon(Item);
 else Player->Shield=ZSWeapons::Shields[Item-ZSWeapons::Count].Amount;
 return true;
}

bool AZSMode::CanSentinelsAct() const {
 if(Play==EZSPlay::Online) return false;
 return IsRoundLive()||(Play==EZSPlay::FreeRoam&&!bMenuOpen&&!bBuyOpen&&Player&&Player->HP>0);
}

// Slot zero is Veil in every mode. Range opponents remain practice targets.
void AZSMode::PlaceForMode(){
 for(int32 I=0;I<Sentinels.Num();++I){
  AZSSentinel* Bot=Sentinels[I];
  if(!Bot) continue;
  if(Play==EZSPlay::FreeRoam&&I!=0){
   Bot->Life=0;
   Bot->SetActorEnableCollision(false);
   Bot->GetRootComponent()->SetVisibility(false,true);
  }else if(Play==EZSPlay::Range){
   Bot->SetActorLocation(ZSRange::TargetSpot(I));
   Bot->SetActorRotation(FRotator::ZeroRotator);
  }else if(Play==EZSPlay::Competitive&&!PlayerAttacks()){
   // Second half: the sentinels start in the attacker spawn room.
   static constexpr ZSStillpointLayout::FPx Room[]={{100,620},{155,620},{100,690},{155,690},{128,655}};
   float X,Y; FZSBomb::PxToWorld(Room[I%UE_ARRAY_COUNT(Room)],X,Y);
   Bot->SetActorLocation(FVector(X,Y,Bot->GetActorLocation().Z));
   Bot->SetActorRotation(FRotator::ZeroRotator);
  }
 }
 if(Play==EZSPlay::FreeRoam) Left=Sentinels.IsValidIndex(0)&&Sentinels[0]?1:0;

 // Teammates: Competitive only, in the spawn room beside the player (four corners of the room,
 // the player in the middle). The defender room is the attacker room turned round.
 static constexpr ZSStillpointLayout::FPx Corner[]={{-28,-40},{27,-40},{-28,30},{27,30}};
 const bool bAtk=PlayerAttacks();
 const ZSStillpointLayout::FPx Home=bAtk?ZSStillpointLayout::SpawnAttack:ZSStillpointLayout::SpawnDefend;
 const IConsoleVariable* AllyVar=IConsoleManager::Get().FindConsoleVariable(TEXT("zs.ai.Allies"));  // ZSTactics.cpp
 const int32 Playing=FMath::Clamp(AllyVar?AllyVar->GetInt():4,0,Allies.Num());
 for(int32 I=0;I<Allies.Num();++I){
  AZSSentinel* Bot=Allies[I];
  if(!Bot) continue;
  if(Play!=EZSPlay::Competitive||I>=Playing){
   Bot->Life=0;
   Bot->SetActorEnableCollision(false);
   Bot->GetRootComponent()->SetVisibility(false,true);
   continue;
  }
  const ZSStillpointLayout::FPx C=Corner[I%UE_ARRAY_COUNT(Corner)];
  const ZSStillpointLayout::FPx At=bAtk?ZSStillpointLayout::FPx{Home.X+C.X,Home.Y+C.Y}:ZSStillpointLayout::FPx{Home.X-C.X,Home.Y-C.Y};
  float X,Y; FZSBomb::PxToWorld(At,X,Y);
  Bot->SetActorLocation(FVector(X,Y,Bot->GetActorLocation().Z));
  Bot->SetActorRotation(FRotator::ZeroRotator);
 }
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
 if(Play==EZSPlay::Online){
  // Online: nothing pauses; players and bots respawn themselves. The buy menu shows your own
  // money (Teams mode) and closes when the buy time runs out.
  if(Player&&IsTeamOnline()){Econ.Credits=Player->Credits; if(bBuyOpen&&!CanBuy()) CloseBuy();}
  SyncOnline(Dt);
  return;
 }
 if(bMenuOpen) return;  // paused while the menu is up
 if(Play==EZSPlay::FreeRoam){
  if(Player->HP<=0){
   if((RoamReset+=Dt)>=2.f){
    CloseBuy();
    ResetRound();
    RoamReset=Respawn[0]=0;
   }
   return;
  }
  if(Sentinels.IsValidIndex(0)){
   AZSSentinel* Veil=Sentinels[0];
   if(Veil&&Veil->IsDown()&&(Respawn[0]+=Dt)>=4.f){
    Veil->ResetForRound();
    Respawn[0]=0;
    Left=1;
   }
  }
  return;
 }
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
 const bool bAttack=PlayerAttacks();
 UpdateCarry(Dt);  // dropped bomb pickups, the carrier sentinel going down, sentinel plants
 // Before the plant the round clock runs; once planted only the bomb's fuse matters.
 if(!Bomb.IsPlanted()) Clock=FMath::Max(0.f,Clock-Dt);
 else{
  const bool bDefusing=IsDefusing();
  if(bDefusing&&!bWasDefusing&&bAttack) ZSAudio::DefuseStart(this);  // you hear them start
  bWasDefusing=bDefusing;
  if(Bomb.TickDefuse(Dt,bDefusing)){Impact.Objective(bPlayerDefusing?0:(Defuser?Defuser->Index+1:-1),true);ZSAudio::BombDefused(this); EndRound(!bAttack,EZSEnd::Defused); return;}
  if((BeepIn-=Dt)<=0){BeepIn=Bomb.BeepInterval(); Blink=1; ZSAudio::BombBeep(this,BombLocation());}
  if(Bomb.TickFuse(Dt)){Detonate(); EndRound(bAttack,EZSEnd::Detonated); return;}
 }
 // CS rules. Attacking: wiping the sentinels wins any time; dying or the clock running out loses
 // only before the plant (after it the bomb still has to be defused, even with you down).
 // Defending: dying loses; wiping them wins before the plant, after it you still have to defuse;
 // the clock running out before a plant wins.
 const bool bPlanted=Bomb.IsPlanted();
 if(!Left&&(bAttack||!bPlanted)) EndRound(true,EZSEnd::Eliminated);
 else if(Player->HP<=0&&(!bAttack||!bPlanted)) EndRound(false,EZSEnd::Died);
 else if(!bPlanted&&Clock<=0) EndRound(!bAttack,EZSEnd::TimeUp);
}

void AZSMode::EndRound(bool bWon,EZSEnd Why){
 Finish=ResultSeconds;
 LastEnd=Why;
 if(Play==EZSPlay::Competitive){
  Impact.Finish(bWon);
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

FVector AZSMode::FloorUnder(const FVector& At) const {
 // The floor straight below a point, ignoring people; falls back to 90 cm below it.
 FCollisionQueryParams Q(NAME_None,false);
 if(Player) Q.AddIgnoredActor(Player);
 for(AZSSentinel* Bot:Sentinels) if(Bot) Q.AddIgnoredActor(Bot);
 if(BombActor) Q.AddIgnoredActor(BombActor);
 FHitResult H;
 if(GetWorld()->LineTraceSingleByChannel(H,At,At-FVector(0,0,400),ECC_Visibility,Q)) return H.ImpactPoint;
 return At-FVector(0,0,90);
}

void AZSMode::OnPlanted(bool bByPlayer){
 Impact.Objective(bByPlayer?0:Bomb.Carrier+1,false);
 if(bByPlayer) Econ.OnPlant();  // the plant bonus goes to your side only
 ZSAudio::BombPlanted(this);
 BeepIn=.6f;
}

bool AZSMode::UpdateUse(float Dt,bool bHolding){
 PlantSite=-1;
 if(!Player||!IsRoundLive()||Player->HP<=0) return false;
 const FVector L=Player->GetActorLocation();
 if(PlayerAttacks()){
  // Plant.
  if(!PlayerCarries()) return false;
  PlantSite=FZSBomb::SiteAt(L.X,L.Y);
  if(Bomb.TickPlant(Dt,bHolding,PlantSite)){
   ShowBomb(FloorUnder(L));  // at your feet: always a walkable spot a sentinel can reach
   OnPlanted(true);
   return false;
  }
  return Bomb.Plant>0;
 }
 // Defuse: hold E standing at the planted bomb.
 if(!bHolding||!Bomb.IsPlanted()||FVector::Dist2D(L,BombLocation())>FZSBomb::DefuseReach) return false;
 Defuser=nullptr; bPlayerDefusing=true;
 DefuseSeenAt=GetWorld()->GetTimeSeconds();
 return true;
}

void AZSMode::DropBomb(){
 if(!Player||!IsRoundLive()||!PlayerCarries()) return;
 const FVector L=Player->GetActorLocation()+Player->GetActorForwardVector()*70;
 ShowBomb(FloorUnder(L));
 Bomb.Drop();
 DropAge=0;
 ZSAudio::Equip(this);
}

void AZSMode::DropCarriedBomb(const AActor* Carrier,const FVector& Feet){
 if(!Carrier||Bomb.State!=EZSBomb::Carried) return;
 const bool bPlayer=Carrier==Player&&Bomb.Carrier<0&&PlayerAttacks();
 const auto* Bot=Cast<AZSSentinel>(Carrier);
 if(!bPlayer&&!(Bot&&Bot->Index==Bomb.Carrier)) return;
 ShowBomb(FloorUnder(Feet+FVector(0,0,40)));
 Bomb.Drop();
 DropAge=0;
}

void AZSMode::UpdateCarry(float Dt){
 DropAge+=Dt;
 // A sentinel carrying the bomb: it drops where it falls, or plants once it has held still on
 // a site for 4 s (NoteBotPlanting each frame).
 if(Bomb.State==EZSBomb::Carried&&Bomb.Carrier>=0){
  AZSSentinel* C=Sentinels.IsValidIndex(Bomb.Carrier)?Sentinels[Bomb.Carrier].Get():nullptr;
  if(!C||C->IsDown()){
   if(C) ShowBomb(FloorUnder(C->GetActorLocation()));
   Bomb.Drop(); DropAge=0;
  }else{
   const FVector L=C->GetActorLocation();
   const bool bHolding=GetWorld()->GetTimeSeconds()-PlantSeenAt<.15;
   if(Bomb.TickPlant(Dt,bHolding,FZSBomb::SiteAt(L.X,L.Y))){ShowBomb(FloorUnder(L)); OnPlanted(false);}
  }
 }
 // A dropped bomb: the first attacker to walk over it takes it.
 if(Bomb.State!=EZSBomb::Dropped||DropAge<1) return;
 auto Near=[this](const FVector& P){return FVector::Dist2D(P,BombLocation())<FZSBomb::PickupReach&&FMath::Abs(P.Z-Bomb.Z)<200;};
 if(PlayerAttacks()){
  if(Player&&Player->HP>0&&Near(Player->GetActorLocation())){Bomb.PickUp(-1); ZSAudio::Equip(this);}
 }else{
  for(AZSSentinel* Bot:Sentinels)
   if(Bot&&!Bot->IsDown()&&Near(Bot->GetActorLocation())){Bomb.PickUp(Bot->Index); break;}
 }
 if(Bomb.State==EZSBomb::Carried&&BombActor) BombActor->SetActorHiddenInGame(true);
}

void AZSMode::NoteDefusing(AZSSentinel* Bot){
 if(!Bot||Bot->IsDown()||!Bomb.IsPlanted()||!PlayerAttacks()) return;
 if(FVector::Dist2D(Bot->GetActorLocation(),BombLocation())>FZSBomb::DefuseReach) return;
 Defuser=Bot; bPlayerDefusing=false;
 DefuseSeenAt=GetWorld()->GetTimeSeconds();
}

void AZSMode::NoteBotPlanting(AZSSentinel* Bot){
 if(Bot&&!Bot->IsDown()&&Bomb.State==EZSBomb::Carried&&Bomb.Carrier==Bot->Index)
  PlantSeenAt=GetWorld()->GetTimeSeconds();
}

void AZSMode::NoteAllyDefusing(AZSSentinel* Ally){
 if(!Ally||!Ally->bAlly||Ally->IsDown()||!Bomb.IsPlanted()||PlayerAttacks()) return;
 if(FVector::Dist2D(Ally->GetActorLocation(),BombLocation())>FZSBomb::DefuseReach) return;
 Defuser=Ally; bPlayerDefusing=false;
 DefuseSeenAt=GetWorld()->GetTimeSeconds();
}

bool AZSMode::IsDefusing() const {
 if(!Bomb.IsPlanted()||GetWorld()->GetTimeSeconds()-DefuseSeenAt>=.15) return false;
 return bPlayerDefusing?(Player&&Player->HP>0):(Defuser&&!Defuser->IsDown());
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
 if(Player&&FVector::Dist(Player->GetActorLocation(),At)<FZSBomb::BlastRadius){Player->HP=0;Impact.Hit(-1,0,true);}
 for(AZSSentinel* Bot:Sentinels)
  if(Bot&&!Bot->IsDown()&&FVector::Dist(Bot->GetActorLocation(),At)<FZSBomb::BlastRadius)
   if(Bot->TakeShot(1000,Bot->GetActorLocation(),false)) Impact.Hit(-1,Bot->Index+1,true);
 for(AZSSentinel* Bot:Allies)
  if(Bot&&!Bot->IsDown()&&FVector::Dist(Bot->GetActorLocation(),At)<FZSBomb::BlastRadius)
   if(Bot->TakeShot(1000,Bot->GetActorLocation(),false)) Impact.Hit(-1,Bot->Index+1,true);
}

void AZSMode::SyncOnline(float Dt){
 const AZSNetMatch* Match=AZSNetMatch::Get(this);
 const bool bComp=Match&&Match->bComp;
 // Barriers up only in a Competitive buy phase.
 const int32 WantBarrier=Match&&(Match->bLobby||(bComp&&Match->Phase==AZSNetMatch::PhaseBuy))?1:0;
 if(WantBarrier!=NetBarrier){NetBarrier=WantBarrier; SetBarrier(WantBarrier==1);}
 if(!bComp) return;
 // Mirror the host's bomb into ours: TickBomb blinks the light from it.
 const EZSBomb State=EZSBomb(Match->BombState);
 const FVector At=Match->BombPos;
 Bomb.State=State; Bomb.Fuse=Match->BombFuse; Bomb.Defuse=Match->BombDefuse; Bomb.Site=Match->BombSite;
 if(uint8(State)!=NetBombShown){
  const uint8 Was=NetBombShown;
  NetBombShown=uint8(State);
  switch(State){
  case EZSBomb::Dropped: ShowBomb(At); break;
  case EZSBomb::Planted: ShowBomb(At); BeepIn=0; if(Was!=255) ZSAudio::BombPlanted(this); break;
  case EZSBomb::Defused: if(Was==uint8(EZSBomb::Planted)) ZSAudio::BombDefused(this); break;
  case EZSBomb::Exploded:
   if(Was==uint8(EZSBomb::Planted)){
    Bomb.X=At.X; Bomb.Y=At.Y; Bomb.Z=At.Z;
    ZSAudio::BombBlast(this,At);
    Blast=1;
    if(BombActor){
     TArray<UStaticMeshComponent*> Parts; BombActor->GetComponents<UStaticMeshComponent>(Parts);
     for(UStaticMeshComponent* C:Parts) C->SetVisibility(false);
    }
   }
   break;
  default: if(BombActor&&Blast<=0) BombActor->SetActorHiddenInGame(true); break;  // carried
  }
 }
 // A dropped bomb that was picked up again and dropped elsewhere moves with the host's copy.
 if((State==EZSBomb::Dropped||State==EZSBomb::Planted)&&BombActor&&FVector::Dist(BombActor->GetActorLocation(),At)>5) ShowBomb(At);
 // Beeps, faster as the fuse runs down.
 if(State==EZSBomb::Planted&&(BeepIn-=Dt)<=0){
  BeepIn=Bomb.BeepInterval();
  Blink=1;
  ZSAudio::BombBeep(this,At);
 }
}
