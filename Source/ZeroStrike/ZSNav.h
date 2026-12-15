#pragma once
// Engine-independent path finding over the Stillpoint layout. Works in image pixels.
// A grid marks where a bot can stand (inside the outer wall, outside rock, walls and cover,
// with clearance for its body). A* finds a path over the grid, then the path is shortened
// to straight runs wherever a bot can walk directly. Tests: Tests/NavTest.cpp.
#include "ZSStillpointLayout.h"
#include <vector>
#include <queue>
#include <cmath>
#include <functional>

struct FZSNav {
 using FPx=ZSStillpointLayout::FPx;
 static constexpr float CellPx=10;       // grid spacing, 90 cm
 static constexpr float ClearPx=11;      // keep the bot's centre this far from wall centrelines
 static constexpr float PillarPx=13;     // and this far from corner pillar centres
 static constexpr float CoverPx=6;       // and this far from cover edges

 int W=0,H=0; float X0=0,Y0=0;
 std::vector<unsigned char> Open;

 static float SegDist2(FPx P,FPx A,FPx B){
  float DX=B.X-A.X,DY=B.Y-A.Y,L=DX*DX+DY*DY;
  float T=L>0?((P.X-A.X)*DX+(P.Y-A.Y)*DY)/L:0; T=T<0?0:T>1?1:T;
  float X=A.X+T*DX-P.X,Y=A.Y+T*DY-P.Y; return X*X+Y*Y;
 }
 static bool InPoly(FPx P,const FPx* V,int N){
  bool In=false;
  for(int I=0,J=N-1;I<N;J=I++)
   if((V[I].Y>P.Y)!=(V[J].Y>P.Y)&&P.X<(V[J].X-V[I].X)*(P.Y-V[I].Y)/(V[J].Y-V[I].Y)+V[I].X) In=!In;
  return In;
 }
 // True if a bot centred at P fits there.
 static bool Standable(FPx P){
  using namespace ZSStillpointLayout;
  if(!InPoly(P,Outer,Count(Outer))) return false;
  for(const FZSLayoutPolygon& Wall:Walls){
   if(Wall.Closed&&Wall.P!=Outer&&InPoly(P,Wall.P,Wall.N)) return false;
   int Segs=Wall.Closed?Wall.N:Wall.N-1;
   for(int I=0;I<Segs;I++) if(SegDist2(P,Wall.P[I],Wall.P[(I+1)%Wall.N])<ClearPx*ClearPx) return false;
   for(int I=0;I<Wall.N;I++){float X=P.X-Wall.P[I].X,Y=P.Y-Wall.P[I].Y; if(X*X+Y*Y<PillarPx*PillarPx) return false;}
  }
  for(const FBlock& K:Blocks)
   if(P.X>K.L-CoverPx&&P.X<K.R+CoverPx&&P.Y>K.T-CoverPx&&P.Y<K.B+CoverPx) return false;
  return true;
 }
 // True if a bot can walk in a straight line from A to B (sampled every 3 pixels).
 static bool Clear(FPx A,FPx B){
  float DX=B.X-A.X,DY=B.Y-A.Y; int Steps=int(std::sqrt(DX*DX+DY*DY)/3)+1;
  for(int I=0;I<=Steps;I++) if(!Standable({A.X+DX*I/Steps,A.Y+DY*I/Steps})) return false;
  return true;
 }

 void Build(){
  X0=20; Y0=20; W=int((1110-X0)/CellPx)+1; H=int((880-Y0)/CellPx)+1;
  Open.assign(W*H,0);
  for(int Y=0;Y<H;Y++) for(int X=0;X<W;X++) Open[Y*W+X]=Standable(CellAt(X,Y));
 }
 FPx CellAt(int X,int Y) const {return {X0+X*CellPx,Y0+Y*CellPx};}
 // The open cell nearest to P, or -1.
 int Nearest(FPx P) const {
  int CX=int((P.X-X0)/CellPx+.5f),CY=int((P.Y-Y0)/CellPx+.5f);
  for(int R=0;R<6;R++){
   int Best=-1; float BestD=1e9f;
   for(int Y=CY-R;Y<=CY+R;Y++) for(int X=CX-R;X<=CX+R;X++){
    if(X<0||Y<0||X>=W||Y>=H||!Open[Y*W+X]) continue;
    FPx C=CellAt(X,Y); float D=(C.X-P.X)*(C.X-P.X)+(C.Y-P.Y)*(C.Y-P.Y);
    if(D<BestD){BestD=D;Best=Y*W+X;}
   }
   if(Best>=0) return Best;
  }
  return -1;
 }
 // Path from A to B as a list of pixel points ending at B. Empty if there is none.
 std::vector<FPx> FindPath(FPx A,FPx B) const {
  std::vector<FPx> Out;
  if(Clear(A,B)){Out.push_back(B); return Out;}
  int S=Nearest(A),G=Nearest(B);
  if(S<0||G<0) return Out;
  std::vector<float> Cost(W*H,1e30f); std::vector<int> From(W*H,-1);
  using FItem=std::pair<float,int>;
  std::priority_queue<FItem,std::vector<FItem>,std::greater<FItem>> Q;
  auto Guess=[&](int I){FPx C=CellAt(I%W,I/W),T=CellAt(G%W,G/W); return std::sqrt((C.X-T.X)*(C.X-T.X)+(C.Y-T.Y)*(C.Y-T.Y));};
  Cost[S]=0; Q.push({Guess(S),S});
  static const int DX[]={1,-1,0,0,1,1,-1,-1},DY[]={0,0,1,-1,1,-1,1,-1};
  while(!Q.empty()){
   int I=Q.top().second; Q.pop();
   if(I==G) break;
   int X=I%W,Y=I/W;
   for(int K=0;K<8;K++){
    int NX=X+DX[K],NY=Y+DY[K];
    if(NX<0||NY<0||NX>=W||NY>=H||!Open[NY*W+NX]) continue;
    if(K>=4&&(!Open[Y*W+NX]||!Open[NY*W+X])) continue;  // no corner cutting
    int N=NY*W+NX; float C=Cost[I]+(K<4?1.f:1.4142f)*CellPx;
    if(C<Cost[N]){Cost[N]=C; From[N]=I; Q.push({C+Guess(N),N});}
   }
  }
  if(From[G]<0&&G!=S) return Out;
  std::vector<FPx> Raw;
  for(int I=G;I!=S;I=From[I]) Raw.push_back(CellAt(I%W,I/W));
  Raw.push_back(CellAt(S%W,S/W));
  std::vector<FPx> Fwd(Raw.rbegin(),Raw.rend()); Fwd.push_back(B);
  // Shorten: from each point, jump to the farthest later point in a straight clear line.
  FPx Cur=A; size_t I=0;
  while(I<Fwd.size()){
   size_t Far=I;
   for(size_t J=Fwd.size();J-->I;) if(Clear(Cur,Fwd[J])){Far=J;break;}
   Out.push_back(Fwd[Far]); Cur=Fwd[Far]; I=Far+1;
  }
  return Out;
 }
};

