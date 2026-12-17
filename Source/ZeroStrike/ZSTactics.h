#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ZSNavGrid.h"
#include "ZSBrain.h"
#include "ZSTactics.generated.h"

class AZSSentinel;
class AZSMode;
class AZSEcho;
class AZSRunner;

// Per-bot and squad memory for UZSTactics (plain C++, not reflected).
struct FZSIntel {
 bool bValid=false;
 FZSNavPoint Pos;
 double Time=-1e9;  // world seconds
};

struct FZSBotRun {
 bool bReady=false;
 FZSBotMind Mind;
 FZSNavPoint Post;           // where it holds
 FVector WatchDir=FVector::ForwardVector;
 FZSIntel Intel;               // own sightings, sounds and hits
 double ArrivedIntelTime=-1; // the intel time it already searched
 std::vector<FZSNavPoint> Path;
 int32 PathStep=0;
 FZSNavPoint PathGoal;
 bool bAtGoal=false;         // reached PathGoal (or found it unreachable)
 float RepathIn=0;
 double TradeUntil=-1;
 FZSNavPoint TradeSpot,ReloadCover;
 bool bReloadCover=false;
 float HuntIn=0;             // online: seconds until it picks a new enemy area to push
 float StepDistance=0, ReloadLeft=0;
 int32 Magazine=30;
 float ThinkIn=0;
 float StuckFor=0;
 float StrafeDir=1, StrafeFor=0;
 FZSNavPoint Cover; bool bHasCover=false; float CoverCheckIn=0;
 FZSNavPoint PatrolGoal; bool bHasPatrol=false;
 FVector LastLocation=FVector::ZeroVector;
 int32 LastLife=100;
 float Speed=0;              // actual speed last frame, cm/s
 bool bHurt=false;
 TWeakObjectPtr<AActor> Foe;  // who it's shooting at
 FZSNavPoint HurtFrom; double HurtFromTime=-1e9;  // where the last hit came from
 bool bDirect=false;         // no path found: heading straight for the goal for now
 float JamFor=0;             // seconds without real progress, across replans
};

// A target in sight: the player, the player's second body, or a bot of the other side.
struct FZSFoe {
 AActor* Actor=nullptr;
 AZSRunner* Runner=nullptr;
 AZSEcho* Echo=nullptr;
 AZSSentinel* Bot=nullptr;
 FVector Eye=FVector::ZeroVector, Feet=FVector::ZeroVector;
 FVector Aim=FVector::ZeroVector;  // the visible point: the eyes, or the chest
 float Speed=0;                    // cm/s
};


// Advanced sentinel AI (Claude). One per world, created by the engine automatically.
//
// - Navigation: samples the runtime-built level into a 50 cm grid (ZSNavGrid.h) once per
//   session, then plans A* paths around walls and cover.
// - Perception: a 130 degree view cone with line-of-sight traces, blackout darkness (only
//   6 m sight into a dark circuit), hearing gunshots and sprinting footsteps, and feeling
//   where a hit came from.
// - Squad: bots call out what they see, so the others investigate, rotate or flank.
// - Decisions: per-bot utility scoring (ZSBrain.h) with roles: anchors on the sites, a
//   rotator and a lurker.
// - Bomb, second half (bots attack): one bot carries the bomb to this round's site and plants
//   it while the rest escort; a dropped bomb is picked up by the nearest bot; after the plant
//   they guard it.
// - Bomb, first half: once the player plants, the nearest bot goes to defuse it (it fights instead while it
//   can see the player) and the rest converge on the bomb to cover it.
// - Body swap: every bot places a second body at the start of a round (defending: on the other
//   site; attacking: part way to the target site), warps to rotate to a fight, a retake or the
//   site, or to escape when badly hurt, and falls back into it when killed. Bots also see and
//   shoot the player's body 2.
// - Combat: reaction time (slower for a sighting out of the corner of its eye), rifle bursts
//   with an aim error model (ZSBrain.h: aim settles, lags moving targets, worsens when it moves
//   and climbs with recoil; head or chest aim), real rifle damage (zs.ai.Damage, zs.ai.HeadMul),
//   counter-strafing to a stop for each burst, closing in from long range, turning to where a
//   shot came from, and retreating to real cover when hurt.
// - Teammates (AZSMode::Allies, zs.ai.Allies): the same brain on the player's side. Attacking
//   they move with the player and cover the angles beside them; defending two hold each site;
//   they retake and defuse the sentinels' bomb. The sentinels see and shoot them too.
// - Movement: bots never block each other; a bot with no path heads straight for its goal and
//   one that stays jammed steps through what it's caught on.
//
// AZSSentinel::Tick calls Drive first. When zs.ai.Advanced is 0, Drive returns false and the
// sentinel's own hold/hunt behaviour runs instead.
UCLASS()
class UZSTactics : public UWorldSubsystem {
 GENERATED_BODY()
public:
 // Runs this bot for one frame. Returns true when it handled the bot.
 static bool Drive(AZSSentinel* Bot,float DeltaSeconds);
 // Online: a player's gunshot at At; the bots on the other side hear it.
 static void HearShot(UWorld* World,const FVector& At,int32 ShooterTeam);
 // Squad callouts by side: 0 the sentinels, 1 the player's teammates.
 FZSIntel Squad[2];

 const FZSNavGrid& Grid() const {return Nav;}

private:
 void Setup(AZSMode* Mode);
 void BuildGrid(AZSMode* Mode);
 void ResetBot(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode);
 void Run(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,float Dt);
 void FrameUpdate(AZSMode* Mode);
 // Sight of a target's eyes (the player, or the player's body 2: Ignore is that body's actor).
 bool CanSee(AZSSentinel* Bot,const FZSBotRun& B,const FVector& Target,const AActor* Ignore) const;
 // A burst round at Foe (when it's turned to face it and the shot is clear).
 void Fire(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,const FZSFoe& Foe);
 bool FindFoe(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,FZSFoe& Out) const;
 void Hear(const TArray<TObjectPtr<AZSSentinel>>& Team,const FVector& At,float Range);
 bool RunAlly(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,bool Sees,float Dt);
 bool RunOnlineBomb(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,bool Sees,float Dt);
 bool Go(AZSSentinel* Bot,FZSBotRun& B,const FZSNavPoint& Goal,float Speed,float Dt,const FVector* LookAt=nullptr);
 FZSNavPoint OpenNear(const FZSNavPoint& P,const FZSNavPoint& Fallback) const;
 // Body swap (ZSSplit.h): places the bot's body 2 at the start of the round, and warps when the
 // fight or the bomb is much closer to its other body, or to escape when badly hurt.
 void RunSplit(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,bool Sees,AZSEcho* Target);
 bool EchoSpot(AZSSentinel* Bot,const FZSBotRun& B,AZSMode* Mode,FVector& Feet,float& Yaw) const;
 FZSIntel Known(const FZSBotRun& B,int32 Team) const;
 bool MoveTo(AZSSentinel* Bot,FZSBotRun& B,const FZSNavPoint& Goal,float Speed,float Dt,const std::vector<float>* Extra=nullptr);
 void Step(AZSSentinel* Bot,FZSBotRun& B,const FVector& Move,float Dt);
 void Face(AZSSentinel* Bot,const FVector& Dir,float Dt,float DegPerSec);
 FZSNavPoint SiteNear(const FZSNavPoint& P) const;
 void DrawDebug(AZSSentinel* Bot,const FZSBotRun& B) const;

 FZSNavGrid Nav;
 bool bGridReady=false;
 std::vector<FZSBotRun> Bots;      // by sentinel Index (std::vector: FBot holds std::vectors)
 uint64 LastFrame=0;
 FZSNavPoint Sites[2];
 bool bSitesReady=false;
 int32 LastAttempts=0;
 float LastClock=0;
 std::vector<float> FlankField;
 FZSNavPoint FlankFieldAt; double FlankFieldTime=-1e9;
 int32 DefuserIndex=-1;  // the bot sent to defuse a planted bomb, -1 when none
 int32 PickupIndex=-1;   // attacking: the bot sent to pick up a dropped bomb, -1 when none
 int32 AllyDefuserIndex=-1;  // the teammate sent to defuse the sentinels' bomb, -1 when none
 bool RunAttack(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,bool Sees,float Dt);
};
