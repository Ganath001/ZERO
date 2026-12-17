// Unit tests for the engine-independent AI core: ZSNavGrid.h and ZSBrain.h.
// Build and run from the repo root:
//   g++ -std=c++17 -O2 Tests/AI/NavBrainTest.cpp -o aitest && ./aitest
//   (Windows: cl /std:c++17 /EHsc /O2 Tests\\AI\\NavBrainTest.cpp && NavBrainTest.exe)
// It also plans routes across the real Stillpoint layout and writes stillpoint.grid and
// stillpoint.paths, which render_paths.py draws to stillpoint-ai.png.
#include "../../Source/ZeroStrike/ZSNavGrid.h"
#include "../../Source/ZeroStrike/ZSBrain.h"
#include "../../Source/ZeroStrike/ZSNav.h"  // Stillpoint layout and its standable test
#include <cassert>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

static int Checks=0;
#define CHECK(c) do{ if(!(c)){std::printf("FAIL line %d: %s\n",__LINE__,#c);return 1;} ++Checks; }while(0)

// A 20 x 10 room of 100 cm cells with a wall down the middle and a gap at the top.
static FZSNavGrid Room(){
 FZSNavGrid G; G.Init(0,0,2000,1000,100);
 for(int Y=0;Y<10;Y++) if(Y<8){G.Blocked[G.Index(10,Y)]=1;G.Opaque[G.Index(10,Y)]=1;}
 G.Finish();
 return G;
}

static float Length(const FZSNavPoint& From,const std::vector<FZSNavPoint>& P){
 float L=0; FZSNavPoint A=From;
 for(auto& B:P){L+=FZSNavPoint::Dist(A,B);A=B;}
 return L;
}

static int GridTests(){
 FZSNavGrid G=Room();
 std::vector<FZSNavPoint> P;
 FZSNavPoint L(150,150), R(1850,150);
 CHECK(G.FindPath(L,R,P));
 CHECK(!P.empty());
 for(auto& Pt:P) CHECK(G.Walkable(Pt));
 // Must go round through the gap (y >= 800) and never cut through the wall.
 bool WentRound=false; FZSNavPoint A=L;
 for(auto& B:P){CHECK(G.CanWalkStraight(A,B)); if(B.Y>=800) WentRound=true; A=B;}
 CHECK(WentRound);
 CHECK(FZSNavPoint::Dist(P.back(),R)<1);
 // Smoothed: a handful of corners, not one point per cell.
 CHECK(P.size()<=6);
 CHECK(Length(L,P)<1.25f*(1700+2*700));
 // Sight: the wall blocks it, the gap doesn't.
 CHECK(!G.CanSee(L,R));
 CHECK(G.CanSee(FZSNavPoint(150,900),FZSNavPoint(1850,900)));
 // Sealing the gap makes the far side unreachable.
 FZSNavGrid Sealed=G; Sealed.Blocked[Sealed.Index(10,8)]=Sealed.Blocked[Sealed.Index(10,9)]=1; Sealed.Finish();
 CHECK(!Sealed.FindPath(L,R,P));
 CHECK(Sealed.CountReachable(L)<G.CountReachable(L));
 // Start inside a wall snaps to the nearest open cell.
 CHECK(G.FindPath(FZSNavPoint(1050,300),R,P));
 // Cover from a threat on the right side: the left side of the wall.
 int C=G.FindCover(FZSNavPoint(1300,300),R,2000);
 CHECK(C>=0);
 CHECK(!G.CanSee(R,G.Centre(C)));
 // No corner cutting past a single blocked cell.
 FZSNavGrid D; D.Init(0,0,300,300,100); D.Blocked[D.Index(1,1)]=1; D.Finish();
 CHECK(D.FindPath(FZSNavPoint(50,50),FZSNavPoint(250,250),P));
 A=FZSNavPoint(50,50); for(auto& B:P){CHECK(D.CanWalkStraight(A,B));A=B;}
 // A flank path avoids the threat's sight lines when there's a way round. The threat looks
 // down through a gap in a long wall; a low corridor behind a second wall stays out of view.
 FZSNavGrid O; O.Init(0,0,3000,3000,100);
 for(int X=0;X<30;X++) if(X<14||X>15){O.Blocked[O.Index(X,10)]=O.Opaque[O.Index(X,10)]=1;}
 for(int X=8;X<=22;X++){O.Blocked[O.Index(X,4)]=O.Opaque[O.Index(X,4)]=1;}
 O.Finish();
 FZSNavPoint Threat(1500,2500), From(300,700), Goal(2700,700);
 std::vector<float> Field; O.ExposureField(Threat,3000,6,Field);
 std::vector<FZSNavPoint> Direct,Flank;
 CHECK(O.FindPath(From,Goal,Direct));
 CHECK(O.FindPath(From,Goal,Flank,&Field));
 auto Exposed=[&](const std::vector<FZSNavPoint>& Path){
  float N=0; FZSNavPoint A=From;  // centimetres of the route the threat can see
  for(auto& B:Path){int Steps=std::max(1,(int)(FZSNavPoint::Dist(A,B)/25)); for(int S=0;S<Steps;S++){FZSNavPoint Q=A+(B-A)*(float(S)/Steps); if(O.CanSee(Threat,Q)) N+=FZSNavPoint::Dist(A,B)/Steps;} A=B;}
  return N;
 };
 CHECK(Exposed(Direct)>200);
 CHECK(Exposed(Flank)<.25f*Exposed(Direct));
 CHECK(Length(From,Flank)>Length(From,Direct));  // it takes the longer, hidden way
 return 0;
}

static int BrainTests(){
 FZSBotMind M; M.Reset(EZSBotRole::Anchor,7);
 FZSSenses S;
 // Quiet: anchors hold.
 M.Tick(1,false); M.Think(S); CHECK(M.State==EZSBotState::Hold);
 // Seeing the player switches to Engage at once.
 S.SeesPlayer=true; S.PlayerDist=1200; M.Tick(.05f,true); CHECK(M.Think(S)); CHECK(M.State==EZSBotState::Engage);
 // Reaction time: no shot on the first frame, a shot once it has elapsed.
 CHECK(!M.TryFire());
 for(int I=0;I<20;I++) M.Tick(.05f,true);
 CHECK(M.TryFire()); CHECK(!M.TryFire());  // then a cooldown
 // Badly hurt and under fire with cover nearby: retreat, but not again straight away.
 S.Health=20; S.Hurt=true; S.CoverAvailable=true; M.Tick(.1f,true); M.Think(S); CHECK(M.State==EZSBotState::Retreat);
 S.Hurt=false; S.SeesPlayer=false; M.Tick(1,false); M.Think(S); CHECK(M.State==EZSBotState::Retreat);  // keeps going to cover
 M.Tick(2,false); M.Think(S); CHECK(M.State==EZSBotState::Hold);  // then holds the angle from cover
 S.SeesPlayer=true; S.Hurt=true; M.Tick(.1f,true); M.Think(S); CHECK(M.State==EZSBotState::Engage);  // retreat on cooldown
 // Anchors only chase intel near their post.
 FZSBotMind A; A.Reset(EZSBotRole::Anchor,3); FZSSenses I;
 I.HasIntel=true; I.IntelAge=1; I.IntelDist=1500; I.IntelFromPost=1500;
 A.Tick(1,false); A.Think(I); CHECK(A.State==EZSBotState::Investigate);
 A.Reset(EZSBotRole::Anchor,3); I.IntelFromPost=4000; A.Tick(1,false); A.Think(I); CHECK(A.State==EZSBotState::Hold);
 // Lurkers flank, rotators rotate to a called-out site, both patrol otherwise.
 FZSBotMind Lk; Lk.Reset(EZSBotRole::Lurker,5); Lk.Tick(1,false); Lk.Think(FZSSenses{}); CHECK(Lk.State==EZSBotState::Patrol);
 Lk.Tick(1,false); Lk.Think(I); CHECK(Lk.State==EZSBotState::Flank);
 I.ArrivedAtIntel=true; Lk.Tick(1,false); Lk.Think(I); CHECK(Lk.State!=EZSBotState::Flank);
 FZSBotMind Rt; Rt.Reset(EZSBotRole::Rotator,9); FZSSenses R=I; R.ArrivedAtIntel=false; R.IntelNearSite=true; R.IntelDist=3000;
 Rt.Tick(1,false); Rt.Think(R); CHECK(Rt.State==EZSBotState::Rotate);
 // Stale intel is ignored.
 R.IntelAge=30; Rt.Reset(EZSBotRole::Rotator,9); Rt.Tick(1,false); Rt.Think(R); CHECK(Rt.State==EZSBotState::Patrol);
 // Non-urgent switches wait out the 0.6 s minimum.
 FZSBotMind St; St.Reset(EZSBotRole::Anchor,1); St.Tick(.1f,false); FZSSenses Q=I; Q.IntelFromPost=100; Q.ArrivedAtIntel=false;
 CHECK(!St.Think(Q)); St.Tick(.6f,false); CHECK(St.Think(Q));
 // Accuracy: closer, slower and settled is better; always within bounds.
 float Near=FZSBotMind::HitChance(500,0,0,1,.5f,false), Far=FZSBotMind::HitChance(2500,0,0,1,.5f,false);
 float Moving=FZSBotMind::HitChance(500,600,0,1,.5f,false), Running=FZSBotMind::HitChance(500,0,250,1,.5f,false);
 float Snap=FZSBotMind::HitChance(500,0,0,0,.5f,false), Flinch=FZSBotMind::HitChance(500,0,0,1,.5f,true);
 CHECK(Near>Far&&Near>Moving&&Near>Running&&Near>Snap&&Near>Flinch);
 CHECK(FZSBotMind::HitChance(1e6f,1e6f,1e6f,0,0,true)>=.03f&&FZSBotMind::HitChance(0,0,0,9,1,false)<=.95f);
 // Bursts: rounds a rifle-rate gap apart, then a longer pause; longer bursts up close.
 FZSBotMind Bu; Bu.Reset(EZSBotRole::Anchor,11);
 for(int I=0;I<20;I++) Bu.Tick(.05f,true);
 CHECK(Bu.TryFire(500)); CHECK(Bu.BurstLeft>=3); CHECK(Bu.FireWait<.12f); CHECK(Bu.Settling());
 int Rounds=1; while(Bu.BurstLeft>0){Bu.Tick(Bu.FireWait,true); CHECK(Bu.TryFire(500)); Rounds++;}
 CHECK(Rounds>=4&&Bu.ShotInBurst==Rounds-1&&Bu.FireWait>.15f);
 // Aim model: head odds fall with range and recoil; a hit anywhere is likely up close once settled.
 FZSShotOdds O5=FZSBotMind::ShotOdds(500,0,0,1,.65f,false,0,true), O25=FZSBotMind::ShotOdds(2500,0,0,1,.65f,false,0,true);
 FZSShotOdds Kick=FZSBotMind::ShotOdds(1000,0,0,1,.65f,false,5,true), Calm=FZSBotMind::ShotOdds(1000,0,0,1,.65f,false,0,true);
 CHECK(O5.Hit()>.85f&&O5.Head>O25.Head&&O5.Hit()>O25.Hit()&&Kick.Hit()<Calm.Hit());
 std::printf("Bot rounds land: %.0f%% (%.0f%% head) at 5 m, %.0f%% (%.0f%% head) at 25 m, settled\n",O5.Hit()*100,O5.Head*100,O25.Hit()*100,O25.Head*100);
 // Higher skill reacts faster.
 FZSBotTuning Lo,Hi; Lo.Skill=0; Hi.Skill=1; CHECK(Hi.Reaction(.5f)<Lo.Reaction(.5f));
 std::printf("Typical hit chance: %.0f%% at 5 m, %.0f%% at 25 m, %.0f%% at 5 m on a sprinting target\n",Near*100,Far*100,Moving*100);
 return 0;
}

// Stillpoint in world cm, from the layout data the map is built from (ZSStillpointLayout.h).
// In the game UZSTactics samples the built level instead; this mirrors it without Unreal.
using namespace ZSStillpointLayout;
static FZSNavPoint World(FPx P){return {-(P.Y-MapCentre.Y)*PxToCm,(P.X-MapCentre.X)*PxToCm};}
static FPx Pixel(FZSNavPoint W){return {W.Y/PxToCm+MapCentre.X,MapCentre.Y-W.X/PxToCm};}
static bool SightBlocked(FPx P){
 const float Half=(WallThick/2+25)/PxToCm;  // wall half-thickness plus half a cell
 if(!FZSNav::InPoly(P,Outer,Count(Outer))) return true;
 for(const FZSPoly& Wall:Walls){
  if(Wall.Closed&&Wall.P!=Outer&&FZSNav::InPoly(P,Wall.P,Wall.N)) return true;
  int Segs=Wall.Closed?Wall.N:Wall.N-1;
  for(int I=0;I<Segs;I++) if(FZSNav::SegDist2(P,Wall.P[I],Wall.P[(I+1)%Wall.N])<Half*Half) return true;
 }
 for(const FBlock& K:Blocks) if(K.H>=1.5f&&P.X>K.L&&P.X<K.R&&P.Y>K.T&&P.Y<K.B) return true;
 return false;
}

static int StillpointTests(){
 FZSNavGrid G;
 FZSNavPoint Lo=World({30,870}), Hi=World({1100,30});
 G.Init(Lo.X,Lo.Y,Hi.X,Hi.Y,50);
 for(int I=0;I<G.W*G.H;I++){FPx P=Pixel(G.Centre(I)); G.Opaque[I]=SightBlocked(P); G.Blocked[I]=G.Opaque[I]||!FZSNav::Standable(P);}
 G.Finish();
 std::vector<FZSNavPoint> Spots; for(const FPx& S:SentinelSpots) Spots.push_back(World(S));
 FZSNavPoint Player=World(SpawnAttack);
 int W=G.W,H=G.H;
 { std::ofstream Grid("stillpoint.grid"); Grid<<W<<' '<<H<<' '<<G.MinX<<' '<<G.MinY<<' '<<G.Cell<<'\n';
   for(int Y=0;Y<H;Y++){for(int X=0;X<W;X++){int I=G.Index(X,Y); Grid<<(G.Opaque[I]?'#':(G.Blocked[I]?'x':'.'));} Grid<<'\n';} }
 CHECK(Spots.size()==5);
 CHECK(G.Walkable(Player));
 int Area=G.CountReachable(Player);
 std::printf("Stillpoint: %d x %d cells, %d reachable from attacker spawn\n",W,H,Area);
 std::ofstream Out("stillpoint.paths");
 for(size_t I=0;I<Spots.size();I++){
  // A start spot can sit hard against cover, in a blocked cell; the bot steps to the nearest open one.
  int Open=G.NearestWalkable(Spots[I],400); CHECK(Open>=0);
  if(!G.Walkable(Spots[I])) std::printf("  sentinel %zu starts against cover, %.0f cm from open floor\n",I,FZSNavPoint::Dist(Spots[I],G.Centre(Open)));
  if(!G.Walkable(Spots[I])) Spots[I]=G.Centre(Open);  // as UZSTactics::ResetBot does
  CHECK(G.CountReachable(Spots[I])==Area);  // one connected map
  std::vector<FZSNavPoint> P;
  CHECK(G.FindPath(Spots[I],Player,P));
  FZSNavPoint A=Spots[I]; for(auto& B:P){CHECK(G.CanWalkStraight(A,B)); A=B;}
  float Len=Length(Spots[I],P), Straight=FZSNavPoint::Dist(Spots[I],Player);
  std::printf("  sentinel %zu -> attacker spawn: %.0f m path, %.0f m straight, %zu corners\n",I,Len/100,Straight/100,P.size());
  Out<<"PATH "<<Spots[I].X<<' '<<Spots[I].Y; for(auto& B:P) Out<<' '<<B.X<<' '<<B.Y; Out<<'\n';
  // Cover from the player at the spot.
  int C=G.FindCover(Spots[I],Player,1600);
  if(C>=0) Out<<"COVER "<<G.Centre(C).X<<' '<<G.Centre(C).Y<<'\n';
 }
 // Lurker-style flank from defender spawn to site A, out of sight of a player in mid.
 FZSNavPoint Mid(0,0); int MC=G.NearestWalkable(Mid,800); CHECK(MC>=0); Mid=G.Centre(MC);
 std::vector<float> Field; G.ExposureField(Mid,2800,6,Field);
 std::vector<FZSNavPoint> F;
 CHECK(G.FindPath(Spots[0],Spots[2],F,&Field));
 Out<<"FLANK "<<Spots[0].X<<' '<<Spots[0].Y; for(auto& B:F) Out<<' '<<B.X<<' '<<B.Y; Out<<'\n';
 Out<<"THREAT "<<Mid.X<<' '<<Mid.Y<<'\n';
 return 0;
}

int main(){
 if(GridTests()||BrainTests()||StillpointTests()) return 1;
 std::printf("PASS %d checks: pathfinding, sight, cover, flanking, decisions, reaction, accuracy, Stillpoint routes\n",Checks);
 return 0;
}
