#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/NetSerialization.h"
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
 static AZSNetMatch* Create(UWorld* World,bool bTeams);

 UPROPERTY(Replicated) bool bTeams=true;
 UPROPERTY(Replicated) int32 Score[2]={0,0};  // team kills: 0 Red, 1 Blue
 UPROPERTY(Replicated) float OverFor=0;       // > 0: the match is won; seconds of banner left
 UPROPERTY(Replicated) int8 Winner=-1;
 UPROPERTY(Replicated) TArray<FZSBotNet> Bots;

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
 TArray<float> DownFor;      // host: seconds each bot has been down
 TArray<uint8> SeenShots;    // guest: last shot counter played per bot
 TArray<int8> SeenLife;      // guest: last health applied per bot
 float BalanceIn=0;
};
