#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ZSEconomy.h"
#include "ZSBomb.h"
#include "ZSImpact.h"
#include "ZSMode.generated.h"

class AZSRunner;
class AZSSentinel;
class AActor;
class UPointLightComponent;

// Why the last Competitive round ended (shown on the result banner).
enum class EZSEnd : uint8 {None, Eliminated, Detonated, Defused, Died, TimeUp};

// What the player picked in the main menu. None until the first pick.
// Online: a networked free-for-all with friends (ZSNet.h): no bots, respawns, kill count.
enum class EZSPlay : uint8 {None, Competitive, FreeRoam, Range, Online};

// Match rules: the main menu and its modes, the round clock, win and loss, RP rating, and
// round resets. Competitive is a match to 7 round wins with money (FZSEconomy): each round opens
// with a 20 s buy phase behind the spawn barrier, then 2 min against the 5 sentinels. Free Roam (one
// respawning rival, no clock), Range (targets at 10-40 m that stand still and don't shoot back).
// Config/DefaultEngine.ini points at this class as /Script/ZeroStrike.ZSMode; keep the name.
UCLASS()
class AZSMode : public AGameModeBase {
 GENERATED_BODY()
public:
 AZSMode();
 // The match rules on this machine. On the host (and offline) that's the real game mode; a
 // guest in an online game has no game mode, so it gets a local copy that builds the level and
 // drives the menu and HUD there (it never decides anything for other players).
 static AZSMode* Find(const UObject* Ctx);
 // Skips the game-state setup for that local copy on a guest.
 virtual void PreInitializeComponents() override;
 virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
 virtual void Tick(float DeltaSeconds) override;

 // Called once by the player on spawn: builds the level, loads RP, and resets.
 void BeginSession(AZSRunner* InPlayer);
 // Builds the level on this machine, once (also called early online, before you have a body).
 void BuildWorld();
 // Leaves practice and starts the first real round.
 void StartMatch();
 void ResetRound();
 FZSImpact Impact;
 void OnSentinelDown();

 // Main menu. The game opens on it; Esc (or M, for the editor) opens it again mid-game,
 // which pauses a competitive round.
 void OpenMenu();
 void CloseMenu();
 void ChooseMode(EZSPlay NewPlay);

 // True while a real competitive round is being played: sentinels only move and shoot then.
 bool IsRoundLive() const {return Play==EZSPlay::Competitive&&!bMenuOpen&&!Warmup&&Finish<=0&&Econ.Buy<=0;}
 // Free Roam runs enemy AI without enabling competitive objectives.
 bool CanSentinelsAct() const;

 // Competitive buy phase: the player waits behind the barrier and can shop.
 bool InBuyPhase() const {return Play==EZSPlay::Competitive&&!Warmup&&Finish<=0&&Econ.Buy>0;}
 // Free Roam and the Range let you try every gun for free, any time.
 bool IsOnline() const {return Play==EZSPlay::Online;}
 // Online Teams mode (ZSNetMatch.h): money and buy time per player.
 bool IsTeamOnline() const;
 bool FreeShop() const {return Play==EZSPlay::FreeRoam||Play==EZSPlay::Range||(Play==EZSPlay::Online&&!IsTeamOnline());}
 bool CanBuy() const;

 // Buy menu (ZSBuyMenu.h), B to open. Item ids: ZSWeapons::Price / ItemName.
 void OpenBuy();
 void CloseBuy();
 void SkipBuy();
 // Buys an item for the player if it's allowed and affordable. Returns true if bought.
 bool Purchase(int32 Item);
 // True when the player already carries this item (or a shield at least this strong).
 bool Owns(int32 Item) const;
 bool CanAfford(int32 Item) const;

 // Bomb (ZSBomb.h). First half the player attacks: hold E on site A or B to plant, and the
 // sentinels defuse. After halftime the sentinels attack (one carries the bomb to BotSite)
 // and the player holds E at the planted bomb to defuse.
 bool PlayerAttacks() const {return Play!=EZSPlay::Competitive||Econ.PlayerAttacks();}
 // Called by the player every frame with whether E is held. Plants when attacking, defuses when
 // defending. Returns true while a plant or defuse is in progress (the player is rooted).
 bool UpdateUse(float Dt,bool bHolding);
 // G: the player drops the bomb in front of them (attacking, before the plant).
 void DropBomb();
 // A body swap (ZSSplit.h): if Carrier (the player or a sentinel) carries the bomb, it falls at
 // Feet, where the body it leaves (or the body that dies) stands.
 void DropCarriedBomb(const AActor* Carrier,const FVector& Feet);
 // Called every frame by a sentinel working on the bomb: defusing (it defends) or planting (it
 // carries the bomb on a site).
 void NoteDefusing(AZSSentinel* Bot);
 void NoteBotPlanting(AZSSentinel* Bot);
 // Called every frame by one of the player's teammates defusing the sentinels' bomb.
 void NoteAllyDefusing(AZSSentinel* Ally);
 bool IsDefusing() const;
 bool IsPlayerDefusing() const {return IsDefusing()&&bPlayerDefusing;}
 bool PlayerCarries() const {return Bomb.State==EZSBomb::Carried&&Bomb.Carrier<0&&PlayerAttacks();}
 int32 BotSite=0;               // site the sentinels attack this round (0 A, 1 B)
 FVector BombLocation() const {return FVector(Bomb.X,Bomb.Y,Bomb.Z);}
 FZSBomb Bomb;
 int32 PlantSite=-1;            // site the player stands in while carrying (0 A, 1 B), else -1
 EZSEnd LastEnd=EZSEnd::None;   // why the last round ended
 UPROPERTY() TObjectPtr<AActor> BombActor;
 UPROPERTY() TObjectPtr<UPointLightComponent> BombLight;
 UPROPERTY() TObjectPtr<AZSSentinel> Defuser;
 bool IsShowingResult() const {return Finish>0;}

 UPROPERTY() TObjectPtr<AZSRunner> Player;
 UPROPERTY() TArray<TObjectPtr<AZSSentinel>> Sentinels;
 // The player's teammates (Competitive only; zs.ai.Allies sets how many play, 0 for none).
 UPROPERTY() TArray<TObjectPtr<AZSSentinel>> Allies;
 // Invisible walls along the spawn barriers, solid only during the buy phase.
 UPROPERTY() TArray<TObjectPtr<AActor>> BarrierWalls;

 FZSEconomy Econ;
 bool bBuyOpen=false;
 float BuyAge=99;  // seconds since the buy menu closed

 EZSPlay Play=EZSPlay::None;
 bool bMenuOpen=true;
 float MenuAge=0;   // seconds since the menu opened
 float ModeAge=0;   // seconds since the menu last closed
 int32 RangeKills=0;
 float RoamReset=0;
 float Respawn[8]={};  // Range: seconds each downed target has been down

 bool Warmup=true;  // practice: no clock, targets never go down (Competitive picks skip it)
 float Clock=0;     // seconds left in the round
 float Finish=0;    // seconds left on the result screen, 0 when playing
 int32 Left=0;      // sentinels still standing
 int32 RP=0;        // saved rating
 int32 Attempts=0, Contacts=0;  // shots fired and hits this round

 static constexpr float RoundSeconds=120;
 static constexpr float ResultSeconds=2.5f;
 static constexpr float RangeRespawnSeconds=1.5f;
 static constexpr int32 WinRP=25, LossRP=15;

private:
 void EndRound(bool bWon,EZSEnd Why);
 void BuildBomb();
 void ShowBomb(const FVector& At);
 void UpdateCarry(float Dt);
 void OnPlanted(bool bByPlayer);
 FVector FloorUnder(const FVector& At) const;
 FVector DefenderSpawn() const;
 float DropAge=99;
 double PlantSeenAt=-1;
 bool bPlayerDefusing=false;
 void TickBomb(float Dt);
 void Detonate();
 float BeepIn=0, Blink=0, Blast=0;
 double DefuseSeenAt=-1;
 bool bWasDefusing=false;
 void PlaceForMode();
 void BuildBarrierWalls();
 void SetBarrier(bool bUp);
 void StartOnline();
 // Online Competitive on every machine: the bomb model, light, beeps and blast from the host's
 // match (ZSNetMatch), and the spawn barriers during the buy phase.
 void SyncOnline(float Dt);
 uint8 NetBombShown=255;
 int32 NetBarrier=-1;
 bool bBuilt=false;
};
