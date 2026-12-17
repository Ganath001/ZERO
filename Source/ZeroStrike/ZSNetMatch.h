#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/NetSerialization.h"
#include "ZSBomb.h"
#include "ZSEconomy.h"
#include "ZSNetMatch.generated.h"

class AZSSentinel;
class AZSRunner;
class AZSMode;

// One bot as the host sees it, sent to every guest. Guests build the same bots locally (the
// level is built on every machine), so a bot is identified by its Index and only its state
// travels: where it is, its health, and a counter that ticks once per shot.
USTRUCT()
struct FZSBotNet {
 GENERATED_BODY()
 UPROPERTY() uint8 Index=0;
 UPROPERTY() int8 Life=0;      // 0 down, -1 not playing (a friend has its slot)
 UPROPERTY() FVector_NetQuantize Pos=FVector::ZeroVector;
 UPROPERTY() uint16 Yaw=0;     // 0..65535 for 0..360 degrees
 UPROPERTY() uint8 Shots=0;    // counts up once per shot (wraps)
 UPROPERTY() FVector_NetQuantize ShotEnd=FVector::ZeroVector;
 UPROPERTY() bool bShotHit=false;
};

// The online match, made by the host and copied to every guest (one per game).
//
// Teams mode (the default when hosting): Blue against Red, five a side. Friends pick a side;
// bots fill every empty slot (the player's teammates from AZSMode::Allies play Blue, the
// sentinels play Red). Team deathmatch to GoalKills with money: each player earns credits for
// kills (and a little for dying) and buys at the start of each life.
// Competitive mode (bComp, also a Teams game): rounds with the bomb, like offline Competitive.
// A 20 s buy phase behind the barriers, then 100 s to play; no respawns inside a round. The
// attackers (Blue for rounds 1-6, Red after halftime) carry the bomb to site A or B and plant
// it; the defenders stop them or defuse it. A round ends when a whole side is down (after a
// plant the attackers must still stop the defuse), on the clock, the defuse or the blast.
// First to 7 round wins. Money as offline (FZSEconomy): win 3000, loss 1900/2400/2900 by streak,
// kill 200, plant 300; everyone back to 800 and pistols at halftime.
// Free-for-all mode: no bots, no money, everything free.
//
// The host runs the bots' AI (ZSTactics) and sends their state through Bots; guests move their
// copies smoothly toward it and play the shots, hits and deaths.
UCLASS()
class AZSNetMatch : public AActor {
 GENERATED_BODY()
public:
 AZSNetMatch();
 virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
 virtual void Tick(float DeltaSeconds) override;

 // The match on this machine (null until the host made it and it reached this guest).
 static AZSNetMatch* Get(const UObject* Ctx);
 // Host only: makes the match for this game.
 static AZSNetMatch* Create(UWorld* World,bool bTeams,bool bComp=false);

 UPROPERTY(Replicated) bool bTeams=true;
 UPROPERTY(Replicated) int32 Score[2]={0,0};  // team kills: 0 Red, 1 Blue
 UPROPERTY(Replicated) float OverFor=0;       // > 0: the match is won; seconds of banner left
 UPROPERTY(Replicated) int8 Winner=-1;
 UPROPERTY(Replicated) TArray<FZSBotNet> Bots;

 // Competitive (bComp). Score holds round wins there.
 static constexpr uint8 PhaseBuy=0, PhaseLive=1, PhaseOver=2;
 UPROPERTY(Replicated) bool bComp=false;
 // Lobby (Competitive and Teams): before the match, everyone waits in their spawn room, picks a
 // side and readies up; the host picks the mode and bot difficulty and starts (SZSLobby).
 UPROPERTY(Replicated) bool bLobby=false;
 UPROPERTY(Replicated) uint8 BotLevel=1;        // 0 easy, 1 normal, 2 hard (zs.ai.Skill)
 // Host: a lobby pick by the host (SZSLobby actions 25-30).
 void HostLobby(uint8 Action);
 UPROPERTY(Replicated) uint8 Phase=PhaseBuy;
 UPROPERTY(Replicated) float PhaseEnd=0;        // host clock (GetServerWorldTimeSeconds on guests)
 UPROPERTY(Replicated) int32 Round=0;
 UPROPERTY(Replicated) int8 RoundWinner=-1;
 UPROPERTY(Replicated) uint8 RoundWhy=0;        // EZSEnd (ZSMode.h)
 UPROPERTY(Replicated) uint8 BombState=0;       // EZSBomb
 UPROPERTY(Replicated) FVector_NetQuantize BombPos=FVector::ZeroVector;
 UPROPERTY(Replicated) TObjectPtr<AZSRunner> BombRunner;  // carrying person, if any
 UPROPERTY(Replicated) int8 BombBot=-1;         // carrying bot's Index, if any
 UPROPERTY(Replicated) float BombFuse=0;
 UPROPERTY(Replicated) float BombPlant=0;
 UPROPERTY(Replicated) float BombDefuse=0;
 UPROPERTY(Replicated) int8 BombSite=-1;
 UPROPERTY(Replicated) int8 BotSite=0;          // the site attacking bots go for this round
 UPROPERTY(Replicated) TObjectPtr<AZSRunner> UsingRunner;  // the person planting or defusing now

 static constexpr float CompBuySeconds=20, CompRoundSeconds=100, CompOverSeconds=5;
 int32 AttackTeam() const {return Round<=FZSEconomy::HalfRounds?1:0;}
 // Seconds left in this phase, on any machine.
 float PhaseLeft() const;
 bool IsLive() const {return !bLobby&&(!bComp||Phase==PhaseLive);}
 bool IsCarrier(const AZSRunner* R) const {return bComp&&R&&BombState==uint8(EZSBomb::Carried)&&BombRunner.Get()==R;}
 // Money for a kill, the cap, and the consolation for dying, by mode.
 int32 KillMoney(bool bHead) const {return bComp?FZSEconomy::Kill:KillReward+(bHead?HeadBonus:0);}
 int32 MoneyCap() const {return bComp?FZSEconomy::Cap:MaxCredits;}
 int32 DeathMoney() const {return bComp?0:DeathBonus;}
 // Host: called every frame by a bot planting (it carries the bomb, on a site) or defusing.
 static void NoteBotPlanting(AZSSentinel* Bot);
 static void NoteBotDefusing(AZSSentinel* Bot);
 // Host: a person drops the bomb (G).
 void HostDropBomb(AZSRunner* R);

 static constexpr int32 TeamSize=5;
 static constexpr int32 GoalKills=40;
 static constexpr float OverSeconds=8;
 static constexpr float BotRespawnSeconds=5;
 // Money (Teams mode).
 static constexpr int32 StartCredits=800, KillReward=300, HeadBonus=100, DeathBonus=250, MaxCredits=9000;
 // Buying is open this long after each spawn.
 static constexpr float BuySeconds=20;

 static const TCHAR* TeamName(int32 Team){return Team==1?TEXT("BLUE"):TEXT("RED");}
 static FLinearColor TeamColor(int32 Team){return Team==1?FLinearColor(.25f,.62f,1.f):FLinearColor(1.f,.3f,.3f);}
 static int32 TeamOf(const AZSSentinel* Bot);
 static FString BotName(const AZSSentinel* Bot);

 // Host: a kill by Team (credits the team score; ends the match at GoalKills).
 void NoteKill(int32 Team);
 // A kill feed line for everyone (bot against bot).
 UFUNCTION(NetMulticast,Reliable) void MulticastFeed(const FString& Line);
 // Host: a bot fired (ZSTactics); guests see the shot.
 static void NoteBotShot(AZSSentinel* Bot,const FVector& End,bool bHit);
 // Host: where a player of Team (re)spawns, away from enemies.
 FVector SpawnFor(int32 Team,const AZSRunner* Who) const;
 // Host: the team with fewer players (Blue first).
 int32 PickTeam() const;
 // Humans on Team.
 int32 Humans(int32 Team) const;
 // A bot by its Index on this machine.
 static AZSSentinel* BotByIndex(const AZSMode* Mode,int32 Index);

private:
 void HostTick(float Dt);
 void GuestTick(float Dt);
 void RestartMatch();
 // Competitive.
 FZSBomb Bomb;               // host: the real bomb (mirrored into the Bomb* properties)
 int32 LossStreak[2]={0,0};
 bool bBotPlanting=false, bBotDefusing=false;
 void CompTick(float Dt);
 void StartRound();
 void AssignBomb();
 void EndRound(int32 Winner,uint8 Why);
 void DropBombAt(const FVector& At);
 void Detonate();
 void MirrorBomb();
 TArray<float> DownFor;      // host: seconds each bot has been down
 TArray<uint8> SeenShots;    // guest: last shot counter played per bot
 TArray<int8> SeenLife;      // guest: last health applied per bot
 float BalanceIn=0;
};
