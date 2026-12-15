// Checks Stillpoint's layout and bot navigation without Unreal.
// Build and run:  g++ -std=c++17 -O2 Tests/NavTest.cpp -o navtest && ./navtest
// (Windows: cl /std:c++17 /EHsc /O2 Tests\NavTest.cpp && NavTest.exe)
#include "../Source/ZeroStrike/ZSNav.h"
#include <cstdio>
using namespace ZSStillpointLayout;
int Fails=0;
void Check(bool Ok,const char* What){if(!Ok){std::printf("FAIL %s\n",What);Fails++;}}
int main(){
 FZSNav Nav; Nav.Build();
 int OpenCells=0; for(unsigned char C:Nav.Open) OpenCells+=C;
 std::printf("%d x %d grid, %d open cells\n",Nav.W,Nav.H,OpenCells);
 struct {FPx P; const char* Name;} Spots[]={
  {SpawnAttack,"attacker spawn"},{SpawnDefend,"defender spawn"},{LetterA,"site A"},{LetterB,"site B"},
  {SentinelSpots[0],"sentinel 0"},{SentinelSpots[1],"sentinel 1"},{SentinelSpots[2],"sentinel 2"},
  {SentinelSpots[3],"sentinel 3"},{SentinelSpots[4],"sentinel 4"},{{520,460},"mid"},{{440,640},"chevron lane"},
  {{330,725},"south corridor"},{{490,712},"under the block"},{{1040,550},"A long"},{{700,180},"top corridor"},{{100,470},"west corridor"}};
 for(auto& S:Spots){char B[96]; std::snprintf(B,96,"%s is standable",S.Name); Check(FZSNav::Standable(S.P),B);}
 for(const FPx& L:Lights){
  bool Ok=FZSNav::InPoly(L,Outer,Count(Outer));
  for(const FZSPoly& W:Walls) if(W.Closed&&W.P!=Outer&&FZSNav::InPoly(L,W.P,W.N)) Ok=false;
  Check(Ok,"ceiling light is inside the facility, not over rock");
 }
 // Every spot reaches every other spot, every leg of the path is walkable, and no path is absurdly long.
 for(auto& A:Spots) for(auto& B:Spots){
  if(&A==&B) continue;
  auto Path=Nav.FindPath(A.P,B.P);
  char Msg[160]; std::snprintf(Msg,160,"path %s -> %s",A.Name,B.Name);
  Check(!Path.empty(),Msg);
  if(Path.empty()) continue;
  FPx Cur=A.P; float Len=0; bool Legs=true;
  for(const FPx& P:Path){Legs&=FZSNav::Clear(Cur,P); Len+=std::sqrt((P.X-Cur.X)*(P.X-Cur.X)+(P.Y-Cur.Y)*(P.Y-Cur.Y)); Cur=P;}
  Check(Legs,Msg);
  Check(Len<3000,Msg);
 }
 // Breakers sit against a wall: just off the wall face, and the spot in front is open floor.
 for(const FBreaker& K:Breakers){
  FPx Front={K.At.X+K.Facing.X*20,K.At.Y+K.Facing.Y*20};
  Check(FZSNav::Standable(Front),K.Name);
 }
 auto P=Nav.FindPath(SentinelSpots[0],SpawnAttack);
 std::printf("defender spawn -> attacker spawn: %d legs\n",(int)P.size());
 for(auto& Q:P) std::printf("  %.0f,%.0f\n",Q.X,Q.Y);
 std::printf(Fails?"%d FAILED\n":"all passed\n",Fails);
 return Fails?1:0;
}
