#pragma once
// Body swap rules ("Split"): plain C++ with no Unreal types, so Tests/Split checks them with g++.
//
// You own two identical bodies each round. Body 1 is the one you spawn in. Body 2, the echo,
// is thrown out like a grenade (or dropped at your feet by looking down). Once it has formed
// you can warp between the two at any time; the one you leave stands where it is and can be
// shot. If the body you're in dies while the other is standing, you warp into it on the spot
// and the dead one is gone until the next round. Each body has its own health.
//
// One key (X) does everything:
//   tap X, no body 2 out     -> throw body 2 where you're looking
//   tap X, body 2 standing   -> swap into it
//   hold X                   -> show the throw arc; let go to throw (re-throwing moves body 2)
#include <cstdint>
#include <algorithm>

enum class EZSEcho : uint8_t {
 Ready,     // body 2 not deployed yet: can be thrown
 Flying,    // thrown, in the air
 Forming,   // landed, materialising (can't swap in yet, but can be shot)
 Standing,  // formed: can swap into it
 Lost,      // dead (or its throw fizzled out of the map): gone until next round
};

enum class EZSSplitAct : uint8_t {None, Aim, Throw, Swap, Denied};

struct FZSSplitRules {
 // Timings in seconds.
 static constexpr float TapSeconds=.2f;        // held longer than this, X aims instead
 static constexpr float FormSeconds=.45f;      // body 2 materialising after landing
 static constexpr float WarpOutSeconds=.24f;   // swap wind-up before the jump
 static constexpr float WarpInSeconds=.38f;    // arrival: the screen settles
 static constexpr float SwapCooldown=1.75f;    // after arriving, before the next swap
 static constexpr float RethrowCooldown=6.f;   // between throws during a live round
 static constexpr float MaxFlightSeconds=2.5f; // longer than this the throw fizzles
 static constexpr float MinSwapDistance=120.f; // cm; closer than this a swap is pointless
 static constexpr int32_t BodyHealth=100;

 EZSEcho Echo=EZSEcho::Ready;
 int32_t EchoHP=BodyHealth;   // body 2's health while you're not in it
 float Form=0;                // seconds into forming
 float SwapWait=0;            // seconds until a swap is allowed
 float ThrowWait=0;           // seconds until another throw is allowed
 float Held=-1;               // seconds X has been held, -1 when up
 bool bAiming=false;          // X held long enough: showing the arc
 // Warp: Phase 0 idle, 1 winding up (WarpOut), 2 arriving (WarpIn). Time counts up per phase.
 int32_t Phase=0; float PhaseTime=0; bool bForced=false;

 bool CanSwap() const {return Echo==EZSEcho::Standing&&SwapWait<=0&&Phase==0;}
 bool CanThrow() const {
  return ThrowWait<=0&&Phase==0&&(Echo==EZSEcho::Ready||Echo==EZSEcho::Standing||Echo==EZSEcho::Forming);
 }
 bool IsWarping() const {return Phase!=0;}
 // A lethal hit lands on the body you're in: is there a body to fall back to?
 bool CanEscapeDeath() const {return Echo==EZSEcho::Standing||Echo==EZSEcho::Forming;}

 void ResetRound(){*this=FZSSplitRules{};}

 // Timers; call every frame. Returns true on the frame body 2 finishes forming.
 bool Tick(float Dt){
  SwapWait=std::max(0.f,SwapWait-Dt);
  ThrowWait=std::max(0.f,ThrowWait-Dt);
  if(Phase){PhaseTime+=Dt;}
  if(Echo==EZSEcho::Forming&&(Form+=Dt)>=FormSeconds){Echo=EZSEcho::Standing; return true;}
  return false;
 }

 // The X key. bDown: held this frame; bAllowed: the player is free to act (alive, round not
 // over, not planting or in a menu). Returns what to do this frame.
 EZSSplitAct Key(bool bDown,float Dt,bool bAllowed){
  if(!bAllowed){Held=-1; bAiming=false; return EZSSplitAct::None;}
  if(bDown){
   if(Held<0){Held=0; return EZSSplitAct::None;}
   Held+=Dt;
   if(!bAiming&&Held>=TapSeconds&&CanThrow()) bAiming=true;
   return bAiming?EZSSplitAct::Aim:EZSSplitAct::None;
  }
  if(Held<0) return EZSSplitAct::None;
  const bool bWasAiming=bAiming;
  Held=-1; bAiming=false;
  if(bWasAiming) return CanThrow()?EZSSplitAct::Throw:EZSSplitAct::Denied;
  // A tap.
  if(Echo==EZSEcho::Standing) return CanSwap()?EZSSplitAct::Swap:EZSSplitAct::Denied;
  if(Echo==EZSEcho::Ready) return CanThrow()?EZSSplitAct::Throw:EZSSplitAct::Denied;
  return EZSSplitAct::Denied;  // flying, forming or lost
 }

 // A throw left the hand. bLive: a live round (re-throws have a cooldown; buy phase is free).
 void OnThrown(bool bLive){Echo=EZSEcho::Flying; Form=0; ThrowWait=bLive?RethrowCooldown:.5f;}
 void OnLanded(){Echo=EZSEcho::Forming; Form=0;}
 // The throw found no floor (out of the map, or no room to stand): the throw is refunded.
 void OnFizzled(){Echo=EZSEcho::Ready; ThrowWait=std::min(ThrowWait,1.f);}

 void BeginSwap(){Phase=1; PhaseTime=0; bForced=false;}
 // Wind-up finished: the bodies trade places now. Returns the health of the body you arrive
 // in; MyHP is the health of the one you leave (it becomes body 2's).
 int32_t Jump(int32_t MyHP){
  const int32_t Arrive=EchoHP; EchoHP=MyHP;
  Phase=2; PhaseTime=0; SwapWait=SwapCooldown;
  return Arrive;
 }
 bool WindUpDone() const {return Phase==1&&PhaseTime>=WarpOutSeconds;}
 bool ArrivalDone() const {return Phase==2&&PhaseTime>=WarpInSeconds;}
 void EndWarp(){Phase=0; PhaseTime=0; bForced=false;}

 // The body you're in took a lethal hit with body 2 up: you're thrown into body 2 at once and
 // the dead body is gone for the round. Returns the health you arrive with.
 int32_t DeathWarp(){
  const int32_t Arrive=std::max<int32_t>(1,EchoHP);
  Echo=EZSEcho::Lost; EchoHP=0;
  Phase=2; PhaseTime=0; bForced=true; SwapWait=0; bAiming=false; Held=-1;
  return Arrive;
 }
 // Body 2 was shot while you were elsewhere. Returns true if it died.
 bool EchoHurt(int32_t Damage){
  if(Echo!=EZSEcho::Standing&&Echo!=EZSEcho::Forming) return false;
  EchoHP=std::max<int32_t>(0,EchoHP-Damage);
  if(EchoHP>0) return false;
  Echo=EZSEcho::Lost;
  if(Phase==1) EndWarp();  // it died during the wind-up: the swap is off
  return true;
 }

 // 0..1 strength of the warp screen effect (rises through the wind-up, peaks at the jump,
 // fades through the arrival).
 float WarpAmount() const {
  if(Phase==1) return std::min(1.f,PhaseTime/WarpOutSeconds);
  if(Phase==2){float U=std::min(1.f,PhaseTime/WarpInSeconds); return (1-U)*(1-U);}
  return 0;
 }
};
