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
 float Skill=.65f;
 float ReactionMin=.24f, ReactionMax=.45f;  // seconds from first sight to first shot, at Skill 0
 // Rifle fire in bursts: ShotGap between the rounds of a burst (about the Gold Striker's rate),
 // then a pause to reset the aim before the next burst.
 float ShotGap=.11f;
 float PauseMin=.20f, PauseMax=.42f;
 int RetreatHealth=35;                      // below this a bot under fire looks for cover
 float RetreatCooldown=6;                   // seconds before it will retreat again
 float IntelMemory=12;                      // seconds a callout stays useful
 float AnchorLeash=2200;                    // cm an anchor will move from its post to investigate
 float Reaction(float Roll01) const {
  float Scale=1.f-.45f*Skill;
  return (ReactionMin+(ReactionMax-ReactionMin)*Roll01)*Scale;
 }
 // Rounds in the next burst: long sprays up close, taps far away.
 int Burst(float Dist,float Roll01) const {
  if(Dist<900) return 4+(int)(Roll01*2.99f);
  if(Dist<1800) return 3+(int)(Roll01*1.99f);
  if(Dist<3000) return 2+(int)(Roll01*1.99f);
  return 1+(int)(Roll01*1.99f);
 }
};

// Odds that one bullet hits the head or the body.
struct FZSShotOdds {
 float Head=0, Body=0;
 float Hit() const {return Head+Body;}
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

 // Targeting. Visible counts how long the target has been in sight without a break.
 float Visible=0, ReactLeft=0, FireWait=0;
 int BurstLeft=0;     // rounds left in the current burst
 int ShotInBurst=0;   // index in its burst of the shot TryFire just allowed (recoil climbs with it)
 bool AimHead=true;   // this burst aims at the head (else the chest)

 float Rand(){Seed=Seed*1664525u+1013904223u;return (Seed>>8)*(1.f/16777216.f);}
 void Reset(EZSBotRole InRole,uint32_t InSeed){
  float Skill=Tune.Skill; *this=FZSBotMind{}; Tune.Skill=Skill;
  Role=InRole; Seed=InSeed?InSeed:1;
  State=Role==EZSBotRole::Anchor?EZSBotState::Hold:EZSBotState::Patrol;
  for(int I=0;I<3;I++) Rand();
 }

 // Ticks timers and targeting every frame.
 // ReactExtra: added to a fresh sighting's reaction time (seen out of the corner of its eye).
 void Tick(float Dt,bool SeesPlayer,float ReactExtra=0){
  StateTime+=Dt; SinceRetreat+=Dt; SinceHurt+=Dt;
  FireWait=std::max(0.f,FireWait-Dt);
  if(SearchLeft>0) SearchLeft=std::max(0.f,SearchLeft-Dt);
  if(SeesPlayer){
   if(Visible<=0) ReactLeft=Tune.Reaction(Rand())+ReactExtra;  // fresh sighting: react first
   Visible+=Dt; ReactLeft=std::max(0.f,ReactLeft-Dt);
  }else{Visible=0; BurstLeft=0;}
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

 // True when the bot may take a shot this frame (Dist to the target in cm picks the burst
 // length). Sets ShotInBurst and the wait for the next round or the next burst.
 bool TryFire(float Dist=1000){
  if(Visible<=0||ReactLeft>0||FireWait>0) return false;
  if(BurstLeft<=0){
   BurstLeft=Tune.Burst(Dist,Rand()); ShotInBurst=0;
   AimHead=Rand()<.35f+.55f*std::clamp(Tune.Skill,0.f,1.f);
  }else ShotInBurst++;
  BurstLeft--;
  const float Lazy=(1.f-std::clamp(Tune.Skill,0.f,1.f))*.15f;
  FireWait=BurstLeft>0?Tune.ShotGap:Tune.PauseMin+Lazy+(Tune.PauseMax-Tune.PauseMin)*Rand();
  return true;
 }
 // About to shoot or mid-burst: stand still (counter-strafe) so the shots land.
 bool Settling() const {return Visible>0&&(BurstLeft>0||(FireWait<.15f&&ReactLeft<.15f));}

 // Aim error model. The bot's aim is off by an angle that starts wide on a fresh sighting and
 // settles over about a quarter of a second, plus lag on a moving target, its own movement,
 // recoil climbing through a burst, and a flinch when it has just been hit. Bullets land in a
 // 2D normal spread of that angle round the aim point, so the odds of hitting a head (10 cm)
 // or a torso (about 24 cm) follow from the spread at that range (Rayleigh distribution).
 // Distance in cm, speeds in cm/s, AimTime in seconds on target.
 static float AimError(float Dist,float TargetSpeed,float OwnSpeed,float AimTime,float Skill,bool Flinching,int BurstShot){
  const float Sk=std::clamp(Skill,0.f,1.f);
  const float Settled=1.1f-.75f*Sk, First=5.5f-2.5f*Sk;  // degrees
  float Err=Settled+(First-Settled)*std::exp(-std::max(0.f,AimTime)/.28f);
  Err+=std::atan(TargetSpeed*.045f*(1.f-.5f*Sk)/std::max(Dist,100.f))*57.2958f;  // tracking lag
  Err+=2.2f*std::clamp(OwnSpeed/250.f,0.f,1.f);                                  // running and gunning
  Err+=.28f*(1.f-.4f*Sk)*(float)std::max(0,BurstShot);                            // recoil
  if(Flinching) Err*=1.6f;
  return Err;
 }
 static FZSShotOdds ShotOdds(float Dist,float TargetSpeed,float OwnSpeed,float AimTime,float Skill,bool Flinching,int BurstShot,bool HeadAim){
  const float Deg=AimError(Dist,TargetSpeed,OwnSpeed,AimTime,Skill,Flinching,BurstShot);
  const float Sigma=std::max(Dist,50.f)*std::tan(Deg/57.2958f);
  auto Within=[&](float R){return 1.f-std::exp(-R*R/(2*Sigma*Sigma));};
  FZSShotOdds O;
  if(HeadAim){O.Head=Within(10); O.Body=.75f*(Within(38)-O.Head);}  // misses over the shoulders mostly go wide
  else{O.Body=Within(24); O.Head=.08f*(Within(45)-O.Body);}
  const float T=O.Hit();
  if(T>.97f){O.Head*=.97f/T; O.Body*=.97f/T;}
  return O;
 }
 // Chance that one shot hits anywhere (head aim, first round of a burst).
 static float HitChance(float Dist,float TargetSpeed,float OwnSpeed,float AimTime,float Skill,bool Flinching){
  return std::clamp(ShotOdds(Dist,TargetSpeed,OwnSpeed,AimTime,Skill,Flinching,0,true).Hit(),.03f,.95f);
 }
 bool RollHit(float Chance){return Rand()<Chance;}
};
