#pragma once
// Engine-independent navigation grid for the bots (Claude, advanced AI).
//
// The level is built at runtime from cubes, so there is no baked NavMesh. UZSTactics samples
// the world once per session into two layers of 50 cm cells:
//   Blocked - a bot's body can't stand here (walls, crates, anything 1 m or taller)
//   Opaque  - blocks sight at eye height (walls and tall cover, not waist-high crates)
// Everything below works on plain numbers so it compiles and is unit tested without Unreal
// (Tests/AI). Coordinates are world centimetres on the floor plane (X, Y).
#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>

struct FZSNavPoint {
 float X=0,Y=0;
 FZSNavPoint()=default;
 FZSNavPoint(float InX,float InY):X(InX),Y(InY){}
 FZSNavPoint operator+(const FZSNavPoint& O) const {return {X+O.X,Y+O.Y};}
 FZSNavPoint operator-(const FZSNavPoint& O) const {return {X-O.X,Y-O.Y};}
 FZSNavPoint operator*(float S) const {return {X*S,Y*S};}
 float Size() const {return std::sqrt(X*X+Y*Y);}
 static float Dist(const FZSNavPoint& A,const FZSNavPoint& B){return (A-B).Size();}
};

struct FZSNavGrid {
 int W=0,H=0;
 float Cell=50, MinX=0, MinY=0;
 std::vector<uint8_t> Blocked, Opaque;
 std::vector<uint8_t> WallDist;  // cells to the nearest blocked cell, capped at 4

 void Init(float InMinX,float InMinY,float MaxX,float MaxY,float InCell){
  Cell=InCell; MinX=InMinX; MinY=InMinY;
  W=std::max(1,(int)std::ceil((MaxX-MinX)/Cell));
  H=std::max(1,(int)std::ceil((MaxY-MinY)/Cell));
  Blocked.assign(W*H,0); Opaque.assign(W*H,0); WallDist.assign(W*H,4);
 }
 bool Valid() const {return W>0&&H>0&&(int)Blocked.size()==W*H;}
 bool In(int X,int Y) const {return X>=0&&Y>=0&&X<W&&Y<H;}
 int Index(int X,int Y) const {return Y*W+X;}
 int CellX(float Px) const {return (int)std::floor((Px-MinX)/Cell);}
 int CellY(float Py) const {return (int)std::floor((Py-MinY)/Cell);}
 int IndexOf(const FZSNavPoint& P) const {int X=CellX(P.X),Y=CellY(P.Y); return In(X,Y)?Index(X,Y):-1;}
 FZSNavPoint Centre(int I) const {return {MinX+(I%W+.5f)*Cell,MinY+(I/W+.5f)*Cell};}
 bool Walkable(int I) const {return I>=0&&I<W*H&&!Blocked[I];}
 bool Walkable(const FZSNavPoint& P) const {return Walkable(IndexOf(P));}

 // Call after filling Blocked: distance from walls, used to keep paths off the walls.
 void Finish(){
  std::vector<int> Queue; Queue.reserve(W*H);
  WallDist.assign(W*H,4);
  for(int I=0;I<W*H;I++) if(Blocked[I]){WallDist[I]=0;Queue.push_back(I);}
  for(size_t Q=0;Q<Queue.size();Q++){
   int I=Queue[Q],X=I%W,Y=I/W;
   if(WallDist[I]>=3) continue;
   for(int D=0;D<4;D++){
    int NX=X+(D==0)-(D==1), NY=Y+(D==2)-(D==3);
    if(!In(NX,NY)) continue;
    int N=Index(NX,NY);
    if(WallDist[N]>WallDist[I]+1){WallDist[N]=WallDist[I]+1;Queue.push_back(N);}
   }
  }
 }

 // Nearest walkable cell to P within Radius cm, or -1.
 int NearestWalkable(const FZSNavPoint& P,float Radius=400) const {
  int CX=CellX(P.X),CY=CellY(P.Y);
  if(In(CX,CY)&&!Blocked[Index(CX,CY)]) return Index(CX,CY);
  int R=(int)(Radius/Cell), Best=-1; float BestD=1e30f;
  for(int Y=CY-R;Y<=CY+R;Y++) for(int X=CX-R;X<=CX+R;X++){
   if(!In(X,Y)||Blocked[Index(X,Y)]) continue;
   float D=FZSNavPoint::Dist(Centre(Index(X,Y)),P);
   if(D<BestD&&D<=Radius){BestD=D;Best=Index(X,Y);}
  }
  return Best;
 }

 // Walks the straight line A-B in steps of a third of a cell. Layer is Blocked or Opaque.
 bool LineClear(const FZSNavPoint& A,const FZSNavPoint& B,const std::vector<uint8_t>& Layer) const {
  float Len=FZSNavPoint::Dist(A,B);
  int Steps=std::max(1,(int)std::ceil(Len/(Cell/3)));
  for(int S=0;S<=Steps;S++){
   FZSNavPoint P=A+(B-A)*(float(S)/Steps);
   int I=IndexOf(P);
   if(I<0||Layer[I]) return false;
  }
  return true;
 }
 bool CanWalkStraight(const FZSNavPoint& A,const FZSNavPoint& B) const {return LineClear(A,B,Blocked);}
 bool CanSee(const FZSNavPoint& A,const FZSNavPoint& B) const {return LineClear(A,B,Opaque);}

 // Extra cost per cell, in cells' worth of distance, for cells within Radius of Threat that
 // Threat can see. Paths through this field stay out of the threat's sight lines (flanking).
 void ExposureField(const FZSNavPoint& Threat,float Radius,float Penalty,std::vector<float>& Out) const {
  Out.assign(W*H,0.f);
  int R=(int)(Radius/Cell), CX=CellX(Threat.X), CY=CellY(Threat.Y);
  for(int Y=std::max(0,CY-R);Y<=std::min(H-1,CY+R);Y++)
   for(int X=std::max(0,CX-R);X<=std::min(W-1,CX+R);X++){
    int I=Index(X,Y);
    if(Blocked[I]) continue;
    FZSNavPoint C=Centre(I);
    float D=FZSNavPoint::Dist(C,Threat);
    if(D<=Radius&&CanSee(Threat,C)) Out[I]=Penalty*(1.f-.5f*D/Radius);
   }
 }

 // A* over 8 neighbours, no corner cutting, then shortened with straight-line checks.
 // Returns false when the goal can't be reached. Extra (optional) adds per-cell cost.
 bool FindPath(const FZSNavPoint& From,const FZSNavPoint& To,std::vector<FZSNavPoint>& Out,const std::vector<float>* Extra=nullptr) const {
  Out.clear();
  int S=NearestWalkable(From), G=NearestWalkable(To);
  if(S<0||G<0) return false;
  if(S==G){Out.push_back(To);return true;}
  Prepare();
  const float Diag=1.41421356f;
  auto Heur=[&](int I){
   int DX=std::abs(I%W-G%W), DY=std::abs(I/W-G/W);
   return (float)std::max(DX,DY)+(Diag-1)*(float)std::min(DX,DY);
  };
  Touch(S); Cost[S]=0; Parent[S]=-1; Push(S,Heur(S));
  bool Found=false;
  while(!Heap.empty()){
   int I=Pop();
   if(Closed[I]==Stamp) continue;
   Closed[I]=Stamp;
   if(I==G){Found=true;break;}
   int X=I%W,Y=I/W;
   for(int DY=-1;DY<=1;DY++) for(int DX=-1;DX<=1;DX++){
    if(!DX&&!DY) continue;
    int NX=X+DX,NY=Y+DY;
    if(!In(NX,NY)) continue;
    int N=Index(NX,NY);
    if(Blocked[N]) continue;
    if(DX&&DY&&(Blocked[Index(X+DX,Y)]||Blocked[Index(X,Y+DY)])) continue;  // no corner cutting
    float Step=(DX&&DY)?Diag:1.f;
    Step+=WallDist[N]<=1?1.5f:(WallDist[N]==2?.4f:0.f);  // prefer the middle of corridors
    if(Extra) Step+=(*Extra)[N];
    Touch(N);
    float NC=Cost[I]+Step;
    if(Closed[N]!=Stamp&&NC<Cost[N]){Cost[N]=NC;Parent[N]=I;Push(N,NC+Heur(N));}
   }
  }
  if(!Found) return false;
  std::vector<int> Cells;
  for(int I=G;I!=-1;I=Parent[I]) Cells.push_back(I);
  std::reverse(Cells.begin(),Cells.end());
  // String pulling. With an exposure field, only shortcut when the shortcut isn't more exposed.
  FZSNavPoint Anchor=From; size_t K=0;
  while(K+1<Cells.size()){
   size_t Far=K+1;
   for(size_t J=Cells.size()-1;J>K+1;J--){
    if(J-K>40) continue;  // keep each check short
    if(CanWalkStraight(Anchor,Centre(Cells[J]))&&(!Extra||!MoreExposed(Anchor,Centre(Cells[J]),*Extra))){Far=J;break;}
   }
   Anchor=Centre(Cells[Far]);
   Out.push_back(Anchor);
   K=Far;
  }
  if(!Out.empty()&&CanWalkStraight(Out.back(),To)) Out.back()=To;
  return true;
 }

 // Cheapest-to-reach cell within MaxCost cm of From that Threat can't see and that is at
 // least MinRange cm from Threat. Returns -1 when there's no such cell.
 int FindCover(const FZSNavPoint& From,const FZSNavPoint& Threat,float MaxCost,float MinRange=400) const {
  int S=NearestWalkable(From);
  if(S<0) return -1;
  Prepare();
  Touch(S); Cost[S]=0; Push(S,0);
  float Limit=MaxCost/Cell;
  while(!Heap.empty()){
   int I=Pop();
   if(Closed[I]==Stamp) continue;
   Closed[I]=Stamp;
   if(Cost[I]>Limit) break;
   FZSNavPoint C=Centre(I);
   if(WallDist[I]>=2&&FZSNavPoint::Dist(C,Threat)>=MinRange&&!CanSee(Threat,C)) return I;
   int X=I%W,Y=I/W;
   for(int DY=-1;DY<=1;DY++) for(int DX=-1;DX<=1;DX++){
    if(!DX&&!DY) continue;
    int NX=X+DX,NY=Y+DY;
    if(!In(NX,NY)) continue;
    int N=Index(NX,NY);
    if(Blocked[N]||(DX&&DY&&(Blocked[Index(X+DX,Y)]||Blocked[Index(X,Y+DY)]))) continue;
    Touch(N);
    float NC=Cost[I]+((DX&&DY)?1.41421356f:1.f);
    if(Closed[N]!=Stamp&&NC<Cost[N]){Cost[N]=NC;Push(N,NC);}
   }
  }
  return -1;
 }

 // Walkable cells reachable from From, for connectivity checks.
 int CountReachable(const FZSNavPoint& From) const {
  int S=NearestWalkable(From);
  if(S<0) return 0;
  std::vector<uint8_t> FloodVisited(W*H,0); std::vector<int> Q{S}; FloodVisited[S]=1;
  for(size_t K=0;K<Q.size();K++){
   int I=Q[K],X=I%W,Y=I/W;
   for(int D=0;D<4;D++){
    int NX=X+(D==0)-(D==1), NY=Y+(D==2)-(D==3);
    if(!In(NX,NY)) continue;
    int N=Index(NX,NY);
    if(!FloodVisited[N]&&!Blocked[N]){FloodVisited[N]=1;Q.push_back(N);}
   }
  }
  return (int)Q.size();
 }

private:
 // Search scratch space, reused between searches. Stamp avoids clearing it each time.
 mutable std::vector<float> Cost;
 mutable std::vector<int> Parent;
 mutable std::vector<uint32_t> Seen, Closed;
 mutable std::vector<std::pair<float,int>> Heap;
 mutable uint32_t Stamp=0;

 void Prepare() const {
  if((int)Cost.size()!=W*H){Cost.assign(W*H,0);Parent.assign(W*H,-1);Seen.assign(W*H,0);Closed.assign(W*H,0);Stamp=0;}
  if(++Stamp==0){std::fill(Seen.begin(),Seen.end(),0);std::fill(Closed.begin(),Closed.end(),0);Stamp=1;}
  Heap.clear();
 }
 void Touch(int I) const {if(Seen[I]!=Stamp){Seen[I]=Stamp;Cost[I]=1e30f;Parent[I]=-1;}}
 void Push(int I,float F) const {Heap.push_back({-F,I});std::push_heap(Heap.begin(),Heap.end());}
 int Pop() const {std::pop_heap(Heap.begin(),Heap.end());int I=Heap.back().second;Heap.pop_back();return I;}
 bool MoreExposed(const FZSNavPoint& A,const FZSNavPoint& B,const std::vector<float>& Extra) const {
  float Len=FZSNavPoint::Dist(A,B); int Steps=std::max(1,(int)(Len/Cell));
  for(int S=0;S<=Steps;S++){int I=IndexOf(A+(B-A)*(float(S)/Steps)); if(I>=0&&Extra[I]>0) return true;}
  return false;
 }
};

