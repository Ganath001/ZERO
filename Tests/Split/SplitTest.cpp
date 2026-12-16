// Checks the body swap rules in ZSSplitRules.h without Unreal:
//   g++ -std=c++20 -ISource/ZeroStrike Tests/Split/SplitTest.cpp -o /tmp/split && /tmp/split
#include "ZSSplitRules.h"
#include <cstdio>
static int Fails=0;
#define CHECK(X) do{if(!(X)){std::printf("FAIL line %d: %s\n",__LINE__,#X);++Fails;}}while(0)
using A=EZSSplitAct;

// Presses X for Hold seconds then lets go; returns the action on release.
static A Press(FZSSplitRules& R,float Hold,bool Allowed=true){
 R.Key(true,0,Allowed);
 A Last=A::None;
 for(float T=0;T<Hold;T+=.05f) Last=R.Key(true,.05f,Allowed);
 (void)Last;
 return R.Key(false,.016f,Allowed);
}

int main(){
 FZSSplitRules R;
 // Tap with no body 2: throw. In flight: tapping does nothing useful.
 CHECK(Press(R,.05f)==A::Throw); R.OnThrown(true);
 CHECK(R.Echo==EZSEcho::Flying);
 CHECK(Press(R,.05f)==A::Denied);
 // Lands, forms, then a tap swaps.
 R.OnLanded(); CHECK(!R.CanSwap());
 bool Formed=false; for(int I=0;I<20;I++) Formed|=R.Tick(.05f);
 CHECK(Formed); CHECK(R.Echo==EZSEcho::Standing);
 CHECK(Press(R,.05f)==A::Swap);
 // Swap: wind-up, jump trades health, arrival, cooldown.
 R.EchoHP=80; R.BeginSwap(); CHECK(R.IsWarping()); CHECK(R.WarpAmount()==0);
 for(int I=0;I<5;I++) R.Tick(.05f);
 CHECK(R.WindUpDone()); CHECK(R.WarpAmount()==1.f);
 CHECK(R.Jump(55)==80); CHECK(R.EchoHP==55);
 CHECK(!R.CanSwap());
 for(int I=0;I<8;I++) R.Tick(.05f);
 CHECK(R.ArrivalDone()); R.EndWarp(); CHECK(R.WarpAmount()==0);
 CHECK(!R.CanSwap());                // cooldown
 for(int I=0;I<40;I++) R.Tick(.05f);
 CHECK(R.CanSwap());
 // Holding X aims; releasing re-throws (after the throw cooldown).
 for(int I=0;I<60;I++) R.Tick(.05f);
 CHECK(R.CanThrow());
 R.Key(true,0,true); CHECK(R.Key(true,.3f,true)==A::Aim); CHECK(R.bAiming);
 CHECK(R.Key(false,.016f,true)==A::Throw);
 // Not allowed (menu, planting): nothing happens and the hold is forgotten.
 R.Key(true,0,true); CHECK(R.Key(true,.1f,false)==A::None); CHECK(R.Key(false,.1f,true)==A::None);

 // Death with body 2 standing: warp into it, body 2 is gone for the round.
 FZSSplitRules D; D.OnThrown(true); D.OnLanded(); for(int I=0;I<20;I++) D.Tick(.05f);
 D.EchoHP=64; CHECK(D.CanEscapeDeath());
 CHECK(D.DeathWarp()==64); CHECK(D.Echo==EZSEcho::Lost); CHECK(!D.CanEscapeDeath());
 CHECK(D.bForced); CHECK(D.WarpAmount()>.99f);
 CHECK(Press(D,.05f)==A::Denied);    // nothing left to throw this round
 CHECK(!D.CanThrow());
 D.ResetRound(); CHECK(D.Echo==EZSEcho::Ready); CHECK(D.EchoHP==100);

 // Body 2 shot down while you're elsewhere; a swap winding up is cancelled.
 FZSSplitRules K; K.OnThrown(false); K.OnLanded(); for(int I=0;I<20;I++) K.Tick(.05f);
 K.BeginSwap();
 CHECK(!K.EchoHurt(60)); CHECK(K.EchoHP==40);
 CHECK(K.EchoHurt(60)); CHECK(K.Echo==EZSEcho::Lost); CHECK(!K.IsWarping());
 CHECK(!K.CanEscapeDeath());
 // Head on: no body 2, no escape.
 FZSSplitRules N; CHECK(!N.CanEscapeDeath());
 // A fizzled throw refunds it quickly.
 FZSSplitRules F; F.OnThrown(true); F.OnFizzled(); CHECK(F.Echo==EZSEcho::Ready);
 for(int I=0;I<21;I++) F.Tick(.05f);
 CHECK(F.CanThrow());
 // Buy phase throws have almost no cooldown.
 FZSSplitRules B; B.OnThrown(false); B.OnLanded(); for(int I=0;I<12;I++) B.Tick(.05f); CHECK(B.CanThrow());

 std::printf(Fails?"%d FAILED\n":"split rules: all passed\n",Fails);
 return Fails?1:0;
}
