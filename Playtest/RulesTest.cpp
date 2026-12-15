#include "../Source/ZeroStrike/ZSDrill.h"
#include <cassert>
#include <cstdio>
int main(){
 FZSDrill d;float t=100;
 d.Begin(); d.Shop(true,false,1);d.Shop(true,true,0);
 assert(d.Credits==400&&d.Buy==0&&d.Shield==50);
 assert(d.Absorb(35)==0&&d.Absorb(20)==5);
 auto step=[&](float dt,int z,bool e){return d.Step(dt,t,100,5,z,e);};
 assert(!step(2,1,true)&&!step(1,0,false)&&d.Hold==0);
 assert(!step(2,2,true)&&!step(1,1,true)&&d.Hold==1);
 assert(!step(2,1,true)&&d.Link==12);
 t=1; assert(!step(10,0,false)&&step(2,0,false)&&d.Won);
 d.Begin();d.Shop(false,false,25);
 assert(d.Step(1,t,100,5,0,false)&&!d.Won);
 for(int i=0;i<2;i++){d.Begin();d.Shop(false,true,0);t=100;assert(d.Step(.1f,t,100,0,0,false));}
 assert(d.Complete()&&d.Wins==3&&d.Losses==1);
 puts("PASS shop, armor, interruptions, switch, overtime, timeout, eliminations and match");
}
