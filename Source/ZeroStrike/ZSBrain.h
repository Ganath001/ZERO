#pragma once
// Engine-independent decision making for one bot (Claude, advanced AI).
//
// Each bot has a role and a mind. Several times a second the mind scores every behaviour
// (utility AI) from what the bot senses and what its squad has called out, and picks the
// best one, with a little stickiness so bots don't flicker between plans. UZSTactics turns
// the chosen behaviour into movement, aiming and shots. No Unreal types here, so it is
// unit tested in Tests/AI.
#include <cstdint>
#include <algorithm>
#include <cmath>

enum class EZSBotState : uint8_t {
 Hold,        // stand on its post and watch the angle attackers come from
 Patrol,      // walk between points of interest
 Investigate, // go to where the player was last seen or heard
 Engage,      // fight: strafe, stop to shoot, close to fighting range
 Flank,       // reach the player's last known spot by a route out of their sight
 Retreat,     // hurt and under fire: break line of sight into cover
 Rotate,      // run to reinforce the site the player was called out on
 Count
};
inline const char* ZSBotStateName(EZSBotState S){
 static const char* Names[]={"Hold","Patrol","Investigate","Engage","Flank","Retreat","Rotate"};
 return S<EZSBotState::Count?Names[(int)S]:"?";
}

enum class EZSBotRole : uint8_t {
 Anchor,   // holds a site, leaves it only for nearby trouble
 Rotator,  // starts back, reinforces whichever site is hit
 Lurker,   // roams and flanks
};

// Difficulty knobs. Skill 0..1 scales reaction time and accuracy.
struct FZSBotTuning {
 float Skill=.5f;
 float ReactionMin=.30f, ReactionMax=.55f;  // seconds from first sight to first shot, at Skill 0
 float FireMin=.60f, FireMax=1.0f;          // seconds between shots
 int RetreatHealth=35;                      // below this a bot under fire looks for cover
 float RetreatCooldown=6;                   // seconds before it will retreat again
 float IntelMemory=12;                      // seconds a callout stays useful
 float AnchorLeash=2200;                    // cm an anchor will move from its post to investigate
 float Reaction(float Roll01) const {
  float Scale=1.f-.45f*Skill;
  return (ReactionMin+(ReactionMax-ReactionMin)*Roll01)*Scale;
 }
};

// What the bot knows this think. Distances in cm, times in seconds.
struct FZSSenses {
 bool SeesPlayer=false;
 float PlayerDist=0;
 bool HasIntel=false;      // a recent last-known player position (own sight, sound or squad)
 float IntelAge=0;
 float IntelDist=0;        // from the bot
 float IntelFromPost=0;    // from the bot's post
 bool IntelNearSite=false; // the last-known position is on or near a site
 bool Hurt=false;          // took damage since the last think
 int Health=100;
 bool CoverAvailable=false;
 bool AtPost=true;
 bool ArrivedAtIntel=false;
};

struct FZSBotMind {
 EZSBotRole Role=EZSBotRole::Anchor;
 FZSBotTuning Tune;
 EZSBotState State=EZSBotState::Hold;
 float StateTime=0;     // seconds in the current state
 float SinceRetreat=99; // seconds since the last retreat started
 float SinceHurt=99;
 float SearchLeft=0;    // seconds left looking around a spot after arriving
 float Score[(int)EZSBotState::Count]={};
 uint32_t Seed=1;

 // Targeting. Visible counts how long the player has been in sight without a break.
 float Visible=0, ReactLeft=0, FireWait=0;

 float Rand(){Seed=Seed*1664525u+1013904223u;return (Seed>>8)*(1.f/16777216.f);}
 void Reset(EZSBotRole InRole,uint32_t InSeed){
  float Skill=Tune.Skill; *this=FZSBotMind{}; Tune.Skill=Skill;
  Role=InRole; Seed=InSeed?InSeed:1;
  State=Role==EZSBotRole::Anchor?EZSBotState::Hold:EZSBotState::Patrol;
  for(int I=0;I<3;I++) Rand();
 }

 // Ticks timers and targeting every frame.
 void Tick(float Dt,bool SeesPlayer){
  StateTime+=Dt; SinceRetreat+=Dt; SinceHurt+=Dt;
  FireWait=std::max(0.f,FireWait-Dt);
  if(SearchLeft>0) SearchLeft=std::max(0.f,SearchLeft-Dt);
  if(SeesPlayer){
   if(Visible<=0) ReactLeft=Tune.Reaction(Rand());  // fresh sighting: react first
   Visible+=Dt; ReactLeft=std::max(0.f,ReactLeft-Dt);
  }else Visible=0;
 }

 // Scores each behaviour and switches to the best. Returns true when the state changed.
 bool Think(const FZSSenses& S){
  if(S.Hurt) SinceHurt=0;
  for(float& V:Score) V=0;
  auto Set=[&](EZSBotState St,float V){Score[(int)St]=V;};
  bool Anchor=Role==EZSBotRole::Anchor, Lurker=Role==EZSBotRole::Lurker, Rotator=Role==EZSBotRole::Rotator;
  bool Fresh=S.HasIntel&&S.IntelAge<Tune.IntelMemory;
  float Recency=Fresh?1.f-S.IntelAge/Tune.IntelMemory:0.f;

  Set(EZSBotState::Hold,Anchor?.40f:.22f);
  Set(EZSBotState::Patrol,Lurker?.30f:(Rotator?.25f:0.f));
  if(S.SeesPlayer) Set(EZSBotState::Engage,.90f);
  bool UnderFire=S.SeesPlayer||SinceHurt<1.5f;
  if(S.Health<Tune.RetreatHealth&&UnderFire&&S.CoverAvailable&&SinceRetreat>Tune.RetreatCooldown)
   Set(EZSBotState::Retreat,1.2f);  // beats Engage even with its stickiness
  if(State==EZSBotState::Retreat&&StateTime<2.5f&&!S.SeesPlayer) Set(EZSBotState::Retreat,.95f);  // finish getting to cover
  if(Fresh&&!S.SeesPlayer){
   bool InLeash=!Anchor||S.IntelFromPost<Tune.AnchorLeash;
   if(InLeash&&!S.ArrivedAtIntel) Set(EZSBotState::Investigate,.35f+.35f*Recency+(SinceHurt<3?.15f:0.f));
   if(Lurker&&S.IntelDist>700&&!S.ArrivedAtIntel) Set(EZSBotState::Flank,.45f+.35f*Recency);
   if(Rotator&&S.IntelNearSite&&S.IntelDist>900) Set(EZSBotState::Rotate,.50f+.35f*Recency);
  }
  if(SearchLeft>0) Set(EZSBotState::Investigate,std::max(Score[(int)EZSBotState::Investigate],.60f));
  // Hurt and alone after a retreat: hold the cover angle rather than push.
  if(S.Health<Tune.RetreatHealth&&!S.SeesPlayer&&State==EZSBotState::Retreat&&StateTime>=2.5f)
   Set(EZSBotState::Hold,.70f);

  // Stickiness: the current plan gets a bonus, and non-urgent switches wait 0.6 s.
  Score[(int)State]+=.10f;
  int Best=0;
  for(int I=1;I<(int)EZSBotState::Count;I++) if(Score[I]>Score[Best]) Best=I;
  EZSBotState Next=(EZSBotState)Best;
  bool Urgent=Next==EZSBotState::Engage||Next==EZSBotState::Retreat;
  if(Next==State||(!Urgent&&StateTime<.6f)) return false;
  if(Next==EZSBotState::Retreat) SinceRetreat=0;
  State=Next; StateTime=0;
  return true;
 }

 // Call on arriving at an investigate spot: look around for a few seconds.
 void BeginSearch(){SearchLeft=2.f+Rand()*1.5f;}

 // True when the bot may take a shot this frame. Starts the cooldown.
 bool TryFire(){
  if(Visible<=0||ReactLeft>0||FireWait>0) return false;
  FireWait=Tune.FireMin+(Tune.FireMax-Tune.FireMin)*Rand();
  return true;
 }

 // Chance that one shot hits. Distance in cm, speeds in cm/s, AimTime in seconds on target.
 static float HitChance(float Dist,float TargetSpeed,float OwnSpeed,float AimTime,float Skill,bool Flinching){
  float Range=std::clamp(Dist/2500.f,0.f,1.f);
  float P=.88f-.50f*Range;                                       // 88% point blank, 38% at 25 m
  P*=std::min(1.f,.55f+AimTime/1.4f);                             // settles over ~0.6 s
  P*=1.f-.40f*std::clamp(TargetSpeed/650.f,0.f,1.f);              // moving targets are harder
  P*=1.f-.45f*std::clamp(OwnSpeed/250.f,0.f,1.f);                 // running and gunning is worse
  P*=.70f+.45f*std::clamp(Skill,0.f,1.f);
  if(Flinching) P*=.6f;
  return std::clamp(P,.03f,.95f);
 }
 bool RollHit(float Chance){return Rand()<Chance;}
};
