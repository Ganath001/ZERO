#pragma once
// Engine-independent single-player first-to-three objective drill.
struct FZSDrill {
 int Wins=0,Losses=0,Credits=800,Shield=0,Site=0;
 float Buy=0,Hold=0,Link=0;
 bool Won=false;
 bool Complete() const {return Wins>=3||Losses>=3;}
 void Begin(){Buy=25; Hold=Link=0; Shield=Site=0; Won=false;}
 void Shop(bool Purchase,bool Ready,float Dt){
  if(Buy<=0)return;
  if(Purchase&&Credits>=400&&!Shield){Shield=50;Credits-=400;}
  Buy=Ready||Dt>=Buy?0:Buy-Dt;
 }
 int Absorb(int Amount){
  int Used=Amount<Shield?Amount:Shield;
  Shield-=Used;
  return Amount-Used;
 }
 // Zone 0 is outside, 1 and 2 are A and B. Returns true exactly at round end.
 bool Step(float Dt,float& Seconds,int HP,int Remaining,int Zone,bool Interact){
  if(Buy>0||Complete())return false;
  Seconds=Seconds>Dt?Seconds-Dt:0;
  if(HP<=0) Won=false;
  else if(Remaining<=0) Won=true;
  else if(Link>0){
   Link-=Dt;
   if(Link>0)return false;
   Link=0; Won=true;
  }else if(Seconds<=0) Won=false;
  else{
   if(!Interact||Zone==0||Zone!=Site)Hold=0;
   Site=Zone;
   if(Interact&&Site)Hold+=Dt;
   if(Hold>=3){Link=12;Hold=0;}
   return false;
  }
  if(Won)++Wins;else ++Losses;
  Credits+=Won?800:500;
  return true;
 }
};
