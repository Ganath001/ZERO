// Checks the Competitive money rules in ZSEconomy.h without Unreal:
//   g++ -std=c++20 -ISource/ZeroStrike Tests/Economy/EconomyTest.cpp -o /tmp/econ && /tmp/econ
#include "ZSEconomy.h"
#include <cstdio>
static int Fails=0;
#define CHECK(X) do{if(!(X)){std::printf("FAIL line %d: %s\n",__LINE__,#X);++Fails;}}while(0)

int main(){
 FZSEconomy E; E.NewMatch(); E.BeginRound();
 CHECK(E.PistolRound()); CHECK(E.Credits==800); CHECK(E.Buy==20);
 CHECK(E.Spend(400)); CHECK(E.Credits==400); CHECK(!E.Spend(500)); CHECK(E.Credits==400);

 // Loss bonus grows 1900, 2400, 2900, then stays.
 E.EndRound(false); CHECK(E.LastIncome==1900); CHECK(E.Credits==2300);
 E.BeginRound(); CHECK(!E.PistolRound());
 E.EndRound(false); CHECK(E.LastIncome==2400);
 E.EndRound(false); CHECK(E.LastIncome==2900);
 E.EndRound(false); CHECK(E.LastIncome==2900);
 CHECK(E.Credits==5000);  // capped

 // A win pays 3000 and resets the streak.
 E.Credits=0; E.EndRound(true); CHECK(E.LastIncome==3000); CHECK(E.Credits==3000);
 E.EndRound(false); CHECK(E.LastIncome==1900);

 // Kills pay 200, still capped.
 E.Credits=4900; E.OnKill(); CHECK(E.Credits==5000); E.OnKill(); CHECK(E.Credits==5000);

 // First to 7, then a new match is a fresh pistol round.
 E.NewMatch(); for(int I=0;I<6;++I) E.EndRound(true); CHECK(!E.Complete()); E.EndRound(true); CHECK(E.Complete());
 E.NewMatch(); E.BeginRound(); CHECK(E.PistolRound()&&E.Credits==800&&E.Wins==0);

 std::printf(Fails?"%d FAILED\n":"economy: all checks passed\n",Fails);
 return Fails?1:0;
}
