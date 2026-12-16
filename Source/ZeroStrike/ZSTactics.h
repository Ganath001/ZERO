#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ZSNavGrid.h"
#include "ZSBrain.h"
#include "ZSTactics.generated.h"

class AZSSentinel;
class AZSMode;
class AZSEcho;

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
 float ThinkIn=0;
 float StuckFor=0;
 float StrafeDir=1, StrafeFor=0;
 FZSNavPoint Cover; bool bHasCover=false; float CoverCheckIn=0;
 FZSNavPoint PatrolGoal; bool bHasPatrol=false;
 FVector LastLocation=FVector::ZeroVector;
 int32 LastLife=100;
 float Speed=0;              // actual speed last frame, cm/s
 bool bHurt=false;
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
// - Combat: reaction time, aim that settles, accuracy that drops with range and movement,
//   strafing that stops to shoot, and retreating to real cover when hurt.
//
// AZSSentinel::Tick calls Drive first. When zs.ai.Advanced is 0, Drive returns false and the
// sentinel's own hold/hunt behaviour runs instead.
UCLASS()
class UZSTactics : public UWorldSubsystem {
 GENERATED_BODY()
public:
 // Runs this bot for one frame. Returns true when it handled the bot.
 static bool Drive(AZSSentinel* Bot,float DeltaSeconds);

 const FZSNavGrid& Grid() const {return Nav;}

private:
 void Setup(AZSMode* Mode);
 void BuildGrid(AZSMode* Mode);
 void ResetBot(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode);
 void Run(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,float Dt);
 void FrameUpdate(AZSMode* Mode);
 // Sight of a target's eyes (the player, or the player's body 2: Ignore is that body's actor).
 bool CanSee(AZSSentinel* Bot,const FZSBotRun& B,const FVector& Target,const AActor* Ignore) const;
 // Fires at the player, or at the player's body 2 when AtEcho is set.
 void Fire(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,AZSEcho* AtEcho);
 // Body swap (ZSSplit.h): places the bot's body 2 at the start of the round, and warps when the
 // fight or the bomb is much closer to its other body, or to escape when badly hurt.
 void RunSplit(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,bool Sees,AZSEcho* Target);
 bool EchoSpot(AZSSentinel* Bot,const FZSBotRun& B,AZSMode* Mode,FVector& Feet,float& Yaw) const;
 FZSIntel Known(const FZSBotRun& B) const;
 bool MoveTo(AZSSentinel* Bot,FZSBotRun& B,const FZSNavPoint& Goal,float Speed,float Dt,const std::vector<float>* Extra=nullptr);
 void Step(AZSSentinel* Bot,FZSBotRun& B,const FVector& Move,float Dt);
 void Face(AZSSentinel* Bot,const FVector& Dir,float Dt,float DegPerSec);
 FZSNavPoint SiteNear(const FZSNavPoint& P) const;
 void DrawDebug(AZSSentinel* Bot,const FZSBotRun& B) const;

 FZSNavGrid Nav;
 bool bGridReady=false;
 std::vector<FZSBotRun> Bots;      // by sentinel Index (std::vector: FBot holds std::vectors)
 uint64 LastFrame=0;
 FZSIntel Squad;                 // the freshest callout
 FZSNavPoint Sites[2];
 bool bSitesReady=false;
 int32 LastAttempts=0;
 float LastClock=0;
 std::vector<float> FlankField;
 FZSNavPoint FlankFieldAt; double FlankFieldTime=-1e9;
 int32 DefuserIndex=-1;  // the bot sent to defuse a planted bomb, -1 when none
 int32 PickupIndex=-1;   // attacking: the bot sent to pick up a dropped bomb, -1 when none
 bool RunAttack(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,bool Sees,float Dt);
};
