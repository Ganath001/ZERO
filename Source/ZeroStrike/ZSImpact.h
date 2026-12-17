#pragma once

// Slot 0 is the player. Sentinel indices 0..4 map to 1..5, even after halftime.
struct FZSImpact {
 static constexpr int Seats=10;
 static bool Friendly(int I){return I==0||I>=6;}
 struct FRow {
  int Kills=0, Assists=0, Deaths=0, FirstKills=0, FirstDeaths=0;
  int Utility=0, Plants=0, Defuses=0, Score=0, Pending=0;
 };
 FRow Rows[Seats]{};
 bool Alive[Seats]{}, Tagged[Seats][Seats]{};
 int Uses[Seats]{};
 bool Active=false, Opened=false, Planted=false, Defused=false;

 static bool Valid(int I){return I>=0&&I<Seats;}
 void Begin(){
  Active=true; Opened=Planted=Defused=false;
  for(int I=0;I<Seats;++I){
   Alive[I]=true; Uses[I]=Rows[I].Pending=0;
   for(bool& Hit:Tagged[I]) Hit=false;
  }
 }
 void Use(int I){
  if(!Active||!Valid(I)||!Alive[I]||Uses[I]>=3)return;
  ++Uses[I]; ++Rows[I].Utility; Rows[I].Score+=5;
 }
 void Objective(int I,bool IsDefuse){
  bool& Done=IsDefuse?Defused:Planted;
  if(!Active||!Valid(I)||!Alive[I]||Done)return;
  Done=true;
  if(IsDefuse) ++Rows[I].Defuses; else ++Rows[I].Plants;
  Rows[I].Score+=40;
 }
 void Hit(int Source,int Victim,bool Fatal){
  if(!Active||!Valid(Victim)||!Alive[Victim])return;
  const bool Hostile=Valid(Source)&&((Friendly(Source))!=(Friendly(Victim)));
  if(Hostile)Tagged[Victim][Source]=true;
  if(!Fatal)return;
  Alive[Victim]=false;
  auto& D=Rows[Victim]; ++D.Deaths; D.Score-=30;
  if(!Opened){++D.FirstDeaths;D.Score-=15;}
  if(Hostile){
   auto& K=Rows[Source];++K.Kills;
   if(!Opened)++K.FirstKills;
   int Standing=0;
   for(int I=0;I<Seats;++I){
    if(Alive[I]&&((Friendly(I))==(Friendly(Source))))++Standing;
    if(I!=Source&&Tagged[Victim][I]){++Rows[I].Assists;Rows[I].Score+=50;}
   }
   // Never pay out solo cleanup or its opening bonus until a win is confirmed.
   const int Points=Opened?100:125;
   if(Standing==1)K.Pending+=Points;else K.Score+=Points;
  }
  Opened=true;
 }
 void Finish(bool PlayerWon){
  if(!Active)return;
  Active=false;
  for(int I=0;I<Seats;++I){
   auto& R=Rows[I];
   R.Score+=((Friendly(I))==PlayerWon)?20+R.Pending:-5;
   R.Pending=0;
  }
 }
};
