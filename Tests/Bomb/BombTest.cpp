// Checks the plant / defuse rules in ZSBomb.h and the plant bonus in ZSEconomy.h without Unreal:
//   g++ -std=c++20 -ISource/ZeroStrike Tests/Bomb/BombTest.cpp -o /tmp/bomb && /tmp/bomb
#include "ZSBomb.h"
#include "ZSEconomy.h"
#include <cstdio>
static int Fails=0;
#define CHECK(X) do{if(!(X)){std::printf("FAIL line %d: %s\n",__LINE__,#X);++Fails;}}while(0)

int main(){
 // Sites: the floor letters are inside their own site; attacker spawn is in neither.
 float AX,AY,BX,BY; FZSBomb::SiteCentre(0,AX,AY); FZSBomb::SiteCentre(1,BX,BY);
 CHECK(FZSBomb::SiteAt(AX,AY)==0); CHECK(FZSBomb::SiteAt(BX,BY)==1);
 CHECK(FZSBomb::SiteAt(-1710,-3890)==-1);  // ZSArena::PlayerStart

 // Plant: 4 s held on a site; letting go or stepping off resets.
 FZSBomb Bm;
 for(int I=0;I<30;I++) CHECK(!Bm.TickPlant(.1f,true,0));
 CHECK(Bm.TickPlant(.1f,false,0)==false); CHECK(Bm.Plant==0);
 for(int I=0;I<20;I++) Bm.TickPlant(.1f,true,0);
 Bm.TickPlant(.1f,true,-1); CHECK(Bm.Plant==0);
 bool Done=false; for(int I=0;I<41&&!Done;I++) Done=Bm.TickPlant(.1f,true,1);
 CHECK(Done); CHECK(Bm.IsPlanted()); CHECK(Bm.Site==1); CHECK(Bm.Fuse==40);

 // Defuse with the half checkpoint: broken after 3.5 s resumes from 3.5, before it from 0.
 for(int I=0;I<20;I++) Bm.TickDefuse(.1f,true);
 Bm.TickDefuse(.1f,false); CHECK(Bm.Defuse==0); CHECK(!Bm.bHalf);
 for(int I=0;I<40;I++) Bm.TickDefuse(.1f,true);
 CHECK(Bm.bHalf); Bm.TickDefuse(.1f,false); CHECK(Bm.Defuse==3.5f);
 Done=false; for(int I=0;I<40&&!Done;I++) Done=Bm.TickDefuse(.1f,true);
 CHECK(Done); CHECK(Bm.State==EZSBomb::Defused);
 CHECK(!Bm.TickFuse(100));  // a defused bomb never goes off

 // Fuse: detonates after 40 s; beeps speed up.
 Bm.Reset(); Bm.TickPlant(5,true,0); CHECK(Bm.IsPlanted());
 const float Slow=Bm.BeepInterval();
 CHECK(!Bm.TickFuse(39)); CHECK(Bm.BeepInterval()<Slow); CHECK(!Bm.DefuseInTime());
 CHECK(Bm.TickFuse(1.01f)); CHECK(Bm.State==EZSBomb::Exploded);
 CHECK(!Bm.TickDefuse(10,true));

 // Drop and pick up: a dropped bomb can't be planted; picking it up changes the carrier.
 Bm.Reset(-1); Bm.Drop(); CHECK(Bm.State==EZSBomb::Dropped);
 CHECK(!Bm.TickPlant(10,true,0));
 Bm.PickUp(3); CHECK(Bm.State==EZSBomb::Carried); CHECK(Bm.Carrier==3);
 CHECK(Bm.TickPlant(5,true,1));

 // Halftime: round 7 switches sides, resets money and is a pistol round.
 FZSEconomy H; H.NewMatch();
 for(int R=1;R<=6;R++){H.BeginRound(); CHECK(H.PlayerAttacks()); H.EndRound(true);}
 H.BeginRound(); CHECK(!H.PlayerAttacks()); CHECK(H.Halftime()); CHECK(H.PistolRound()); CHECK(H.Credits==800);

 // Economy: planting pays the attacker the plant bonus.
 FZSEconomy E; E.NewMatch(); E.OnPlant(); CHECK(E.Credits==800+FZSEconomy::PlantBonus);

 std::printf(Fails?"%d FAILED\n":"bomb rules OK\n",Fails);
 return Fails?1:0;
}
