#pragma once
// Bomb rules for Competitive, CS / Valorant style. Engine-free so Tests/Bomb can check them
// with plain g++.
//
// - Sides switch at halftime (FZSEconomy::PlayerAttacks): first half you carry and plant and
//   the sentinels defuse; second half a sentinel carries it, they plant and you defuse.
// - The carrier can drop it (G for you; a sentinel drops it when it goes down). Any attacker
//   walking over a dropped bomb picks it up.
// - The attacker carries the bomb. Hold E inside site A or B for 4 s to plant;
//   letting go, leaving the site or leaving the ground starts the plant over.
// - Once planted it ticks for 40 s, beeping faster as it runs down, then detonates: the
//   attackers win the round, and anyone within BlastRadius dies.
// - A defender (a sentinel) defuses by standing at the bomb for 7 s. Reaching 3.5 s is the
//   half-defuse checkpoint: if the defuse is broken after that, it resumes from 3.5 s.
// - Finishing the defuse wins the round for the defenders, even with 0.1 s on the fuse.
#include "ZSStillpointLayout.h"

enum class EZSBomb : unsigned char {Carried, Dropped, Planted, Defused, Exploded};

struct FZSBomb {
 static constexpr float PlantSeconds=4, FuseSeconds=40, DefuseSeconds=7, HalfDefuse=3.5f;
 static constexpr float DefuseReach=120;   // cm: how close a defender must stand
 static constexpr float BlastRadius=1500;  // cm: deadly inside this
 static constexpr float PickupReach=110;   // cm: walk this close to a dropped bomb to take it

 EZSBomb State=EZSBomb::Carried;
 float Plant=0;      // seconds of plant progress (while E is held on a site)
 float Fuse=0;       // seconds until detonation, once planted
 float Defuse=0;     // seconds of defuse progress
 bool bHalf=false;   // the half-defuse checkpoint has been reached
 int Site=-1;        // 0 = A, 1 = B once planted
 int Carrier=-1;     // who has it while Carried: -1 the player, 0+ a sentinel's index
 float X=0,Y=0,Z=0;  // world position once planted, cm

 void Reset(int InCarrier=-1){State=EZSBomb::Carried; Plant=Fuse=Defuse=0; bHalf=false; Site=-1; Carrier=InCarrier; X=Y=Z=0;}
 // Drops the bomb where it lies (X, Y, Z set by the caller).
 void Drop(){if(State==EZSBomb::Carried){State=EZSBomb::Dropped; Plant=0;}}
 void PickUp(int Who){if(State==EZSBomb::Dropped){State=EZSBomb::Carried; Carrier=Who;}}
 bool IsPlanted() const {return State==EZSBomb::Planted;}

 // Plant progress for one frame. OnSite is SiteAt() of the planter (-1 off site). Returns
 // true on the frame the plant completes; the caller then sets X, Y, Z.
 bool TickPlant(float Dt,bool bHolding,int OnSite){
  if(State!=EZSBomb::Carried) return false;
  if(!bHolding||OnSite<0){Plant=0; return false;}
  Plant+=Dt;
  if(Plant<PlantSeconds) return false;
  State=EZSBomb::Planted; Site=OnSite; Fuse=FuseSeconds; Plant=0;
  return true;
 }
 // Defuse progress for one frame. Returns true on the frame the bomb is defused.
 bool TickDefuse(float Dt,bool bDefusing){
  if(State!=EZSBomb::Planted) return false;
  if(!bDefusing){Defuse=bHalf?HalfDefuse:0; return false;}
  Defuse+=Dt;
  if(Defuse>=HalfDefuse) bHalf=true;
  if(Defuse<DefuseSeconds) return false;
  State=EZSBomb::Defused;
  return true;
 }
 // Fuse for one frame (call after TickDefuse). Returns true on the frame it detonates.
 bool TickFuse(float Dt){
  if(State!=EZSBomb::Planted) return false;
  Fuse-=Dt;
  if(Fuse>0) return false;
  Fuse=0; State=EZSBomb::Exploded;
  return true;
 }
 // Seconds between beeps: slow at first, frantic in the last seconds.
 float BeepInterval() const {return Fuse>20?1.f:Fuse>10?.7f:Fuse>5?.4f:Fuse>2?.22f:.11f;}
 // Whether a defuse started now could still finish in time.
 bool DefuseInTime() const {return Fuse>DefuseSeconds-Defuse;}

 // Which site a world position is in: 0 = A, 1 = B, -1 = neither (Stillpoint's orange
 // painted boundaries, ZSStillpointLayout::SiteA / SiteB).
 static int SiteAt(float WX,float WY){
  using namespace ZSStillpointLayout;
  const FPx P={WY/PxToCm+MapCentre.X,-WX/PxToCm+MapCentre.Y};
  if(Inside(SiteA,Count(SiteA),P)) return 0;
  if(Inside(SiteB,Count(SiteB),P)) return 1;
  return -1;
 }
 // Site centre (the floor letter) in world cm.
 // Any Stillpoint pixel to world cm.
 static void PxToWorld(ZSStillpointLayout::FPx P,float& WX,float& WY){
  using namespace ZSStillpointLayout;
  WX=-(P.Y-MapCentre.Y)*PxToCm; WY=(P.X-MapCentre.X)*PxToCm;
 }
 static void SiteCentre(int Site,float& WX,float& WY){
  using namespace ZSStillpointLayout;
  const FPx L=Site==0?LetterA:LetterB;
  WX=-(L.Y-MapCentre.Y)*PxToCm; WY=(L.X-MapCentre.X)*PxToCm;
 }

private:
 static bool Inside(const ZSStillpointLayout::FPx* Poly,int N,ZSStillpointLayout::FPx P){
  bool In=false;
  for(int I=0,J=N-1;I<N;J=I++){
   if((Poly[I].Y>P.Y)!=(Poly[J].Y>P.Y)&&P.X<(Poly[J].X-Poly[I].X)*(P.Y-Poly[I].Y)/(Poly[J].Y-Poly[I].Y)+Poly[I].X) In=!In;
  }
  return In;
 }
};
