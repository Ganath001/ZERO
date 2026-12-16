#include "ZSArena.h"
#include "ZSInstancer.h"
#include "ZSBaked.h"
#include "ZSKit.h"
#include "ZSLights.h"
#include "ZSRender.h"
#include "ZSNav.h"
#include "ZSSentinel.h"
#include "ZSStillpointLayout.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PointLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarKitPropCollision(TEXT("zs.kit.PropCollision"),1,
 TEXT("1: shelter props along the walls (lockers, consoles, barrels, shelves) block movement. 0: they don't. Applies on the next level build."));

namespace ZSStillpoint {
using namespace ZSStillpointLayout;

constexpr float LightCandela=160;   // brightness of each ceiling light
constexpr float LightRadius=1800;   // cm

// Colours, 0xRRGGBB.
constexpr uint32 Concrete=0x8a8681, ConcreteLow=0x6e6a65, Seam=0x4a4845, Pillar=0x6f6c68, Floor=0xb5b0a8,
 FloorSeam=0x8f8a83, Ceiling=0x2e2c2a, Beam=0x3a3835, Trim=0x3b3a38, Crate=0x7b7771, CrateLid=0x5d5a55,
 CrateBand=0xe0a020, SitePaint=0xff6a10, BPaint=0x3d5566, SpawnPaint=0xd8d8d2, Barrier=0x3aa0ff,
 Fixture=0xf4f4f0, Alarm=0xff2020, SpawnPad=0x2b2b2d, PipeSteel=0x4a4f55, PipeCopper=0x7a5a3c, Panel=0x3c4248;

FVector2D ToWorld(FPx P){
 return FVector2D(-(P.Y-MapCentre.Y)*PxToCm,(P.X-MapCentre.X)*PxToCm);
}
FPx ToPixel(const FVector& V){
 return {float(V.Y/PxToCm+MapCentre.X),float(-V.X/PxToCm+MapCentre.Y)};
}

const FZSNav& Nav(){
 static FZSNav N=[]{FZSNav B; B.Build(); return B;}();
 return N;
}

struct FBuilder {
 UWorld* W=nullptr;
 // When true (baked meshes imported), shapes are collision only: solid ones spawn hidden and
 // decorative ones are skipped (Shape returns nullptr), because ZSBaked draws the map.
 bool Baked=false;
 UStaticMesh* Cube=nullptr;
 UStaticMesh* Cylinder=nullptr;
 UMaterialInterface* Mat=nullptr;
 TMap<uint32,UMaterialInstanceDynamic*> Palette;

 UMaterialInstanceDynamic* Paint(uint32 Tint){
  if(!Mat) return nullptr;
  auto*& M=Palette.FindOrAdd(Tint);
  if(!M){
   M=UMaterialInstanceDynamic::Create(Mat,W);
   M->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(FColor(Tint>>16,Tint>>8,Tint,255)));
  }
  return M;
 }

 // Spawns a coloured shape. Centre and sizes are in cm, world space.
 template<class T=AStaticMeshActor>
 T* Shape(UStaticMesh* Mesh,const TCHAR* Label,const FVector& Centre,const FVector& Size,const FRotator& Rot,uint32 Tint,bool Solid){
  if(Baked&&!Solid) return nullptr;
  T* A=W->SpawnActor<T>(Centre,Rot);
  auto* C=A->GetStaticMeshComponent();
  C->SetMobility(EComponentMobility::Movable);
  C->SetStaticMesh(Mesh);
  A->SetActorScale3D(Size/100);
  C->SetCollisionProfileName(Solid?TEXT("BlockAll"):TEXT("NoCollision"));
  if(!Solid) C->SetCastShadow(false);
  if(auto* M=Paint(Tint)) C->SetMaterial(0,M);
  A->Tags.Add(FName(Label));
  if(Baked){A->SetActorHiddenInGame(true); C->SetCastShadow(false);}
#if WITH_EDITOR
  A->SetActorLabel(Label);
#endif
  return A;
 }
 template<class T=AStaticMeshActor>
 T* Box(const TCHAR* Label,const FVector& Centre,const FVector& Size,double Yaw,uint32 Tint,bool Solid=true){
  return Shape<T>(Cube,Label,Centre,Size,FRotator(0,Yaw,0),Tint,Solid);
 }

 // Kit versions: same shapes, dressed in a shelter-kit material when the kit is imported
 // (ZSKit.h), otherwise in that look's flat fallback colour.
 template<class T>
 T* Skin(T* A,EZSKit Look){
  if(A) if(UMaterialInterface* M=ZSKit::Get(Look)) A->GetStaticMeshComponent()->SetMaterial(0,M);
  return A;
 }
 template<class T=AStaticMeshActor>
 T* KBox(const TCHAR* Label,const FVector& Centre,const FVector& Size,double Yaw,EZSKit Look,bool Solid=true){
  return Skin(Box<T>(Label,Centre,Size,Yaw,ZSKit::Fallback(Look),Solid),Look);
 }
 AStaticMeshActor* KShape(UStaticMesh* Mesh,const TCHAR* Label,const FVector& Centre,const FVector& Size,const FRotator& Rot,EZSKit Look,bool Solid){
  return Skin(Shape(Mesh,Label,Centre,Size,Rot,ZSKit::Fallback(Look),Solid),Look);
 }
 // A box whose vertical edges are rounded with radius R: two crossed boxes and four corner
 // cylinders. When Solid, collision stays an exact invisible box of the full size, so
 // movement, cover and bot navigation are the same as a plain box. Returns the collision box
 // (or the first visual piece when not solid).
 AStaticMeshActor* KRounded(const TCHAR* Label,const FVector& Centre,const FVector& Size,double Yaw,EZSKit Look,double R,bool Solid=true){
  R=FMath::Clamp(R,1.0,FMath::Min(Size.X,Size.Y)*.5-1);
  const FRotator Rot(0,Yaw,0);
  AStaticMeshActor* First=nullptr;
  if(Solid){
   First=Box(Label,Centre,Size,Yaw,ZSKit::Fallback(Look),true);
   First->SetActorHiddenInGame(true);
   First->GetStaticMeshComponent()->SetCastShadow(false);
  }
  auto* V1=KBox(TEXT("RoundedFill"),Centre,FVector(Size.X-2*R,Size.Y,Size.Z),Yaw,Look,false);
  KBox(TEXT("RoundedFill"),Centre,FVector(Size.X,Size.Y-2*R,Size.Z),Yaw,Look,false);
  for(int32 K=0;K<4;K++){
   const FVector Local((K&1?1:-1)*(Size.X*.5-R),(K&2?1:-1)*(Size.Y*.5-R),0);
   KShape(Cylinder,TEXT("RoundedEdge"),Centre+Rot.RotateVector(Local),FVector(2*R,2*R,Size.Z),Rot,Look,false);
  }
  // Visual pieces still cast shadows (Shape turns shadows off for non-solid pieces).
  return First?First:V1;
 }
 // A cylinder laid horizontally from A to B (world cm, same height), diameter D.
 AStaticMeshActor* KRod(const TCHAR* Label,FVector2D A,FVector2D B,double Z,double D,EZSKit Look,double Extra=0){
  FVector2D Dl=B-A; const double Len=Dl.Size(); if(Len<1) return nullptr;
  const FVector2D M=(A+B)/2;
  return KShape(Cylinder,Label,FVector(M.X,M.Y,Z),FVector(D,D,Len+Extra),FRotator(90,FMath::RadiansToDegrees(FMath::Atan2(Dl.Y,Dl.X)),0),Look,false);
 }

 // A box stretched between two pixels. Bottom and Height in cm; Width across the run.
 // Offset slides it sideways (cm, to the right of the A->B direction in world space).
 AStaticMeshActor* Run(const TCHAR* Label,FPx PA,FPx PB,double Bottom,double Height,double Width,uint32 Tint,bool Solid,double Overhang=0,double Offset=0){
  FVector2D A=ToWorld(PA), B=ToWorld(PB), D=B-A;
  double Len=D.Size();
  if(Len<1) return nullptr;
  FVector2D Dir=D/Len, Right(-Dir.Y,Dir.X), Mid=(A+B)/2+Right*Offset;
  double Yaw=FMath::RadiansToDegrees(FMath::Atan2(D.Y,D.X));
  return Box(Label,FVector(Mid.X,Mid.Y,Bottom+Height/2),FVector(Len+Overhang,Width,Height),Yaw,Tint,Solid);
 }
 AStaticMeshActor* KRun(const TCHAR* Label,FPx PA,FPx PB,double Bottom,double Height,double Width,EZSKit Look,bool Solid,double Overhang=0,double Offset=0){
  return Skin(Run(Label,PA,PB,Bottom,Height,Width,ZSKit::Fallback(Look),Solid,Overhang,Offset),Look);
 }

 // A pipe along a run, Offset cm to the right of A->B, centre Height cm above the floor.
 void Pipe(FPx PA,FPx PB,double Height,double Offset,double Diameter,EZSKit Look){
  FVector2D A=ToWorld(PA), B=ToWorld(PB), D=B-A;
  double Len=D.Size();
  if(Len<200) return;
  FVector2D Dir=D/Len, Right(-Dir.Y,Dir.X), Mid=(A+B)/2+Right*Offset;
  double Yaw=FMath::RadiansToDegrees(FMath::Atan2(D.Y,D.X));
  // The cylinder's long axis is its local Z; pitching it 90 degrees lays it along X.
  KShape(Cylinder,TEXT("Pipe"),FVector(Mid.X,Mid.Y,Height),FVector(Diameter,Diameter,Len-160),FRotator(90,Yaw,0),Look,false);
  for(double T=120;T<Len-120;T+=300){  // clamps
   FVector2D C=A+Dir*T+Right*Offset;
   KBox(TEXT("PipeClamp"),FVector(C.X,C.Y,Height),FVector(8,Diameter+8,Diameter+8),Yaw,EZSKit::Titanium,false);
  }
 }

 // A wall along a polyline, shelter style: painted concrete (cinder block on the rock masses)
 // over a teal lower band, a steel kick strip and cornice, riveted steel ribs every 3 m, and
 // a concrete pillar at each corner with a hazard-striped bumper and a steel cap.
 void WallLine(const FZSPoly& P,bool Rock){
  int32 Segs=P.Closed?P.N:P.N-1;
  for(int32 I=0;I<Segs;I++){
   FPx A=P.P[I], B=P.P[(I+1)%P.N];
   KRun(TEXT("Wall"),A,B,0,WallHeight,WallThick,Rock?EZSKit::ConcreteRaw:EZSKit::ConcreteWarm,true,WallThick);
   KRun(TEXT("WallLow"),A,B,0,120,WallThick+4,EZSKit::Graphite,false,WallThick-30);
   FVector2D WA=ToWorld(A), WB=ToWorld(B);
   double Len=(WB-WA).Size();
   // Rounded junctions instead of hard corners: a round skirting at the floor, a rounded
   // steel rail on the band, and a big concrete cove where the wall meets the ceiling. Each
   // is a cylinder on the wall's centreline, so it shows as a quarter round on both faces.
   KRod(TEXT("Skirting"),WA,WB,0,WallThick+28,EZSKit::Titanium,-WallThick*.3);
   KRod(TEXT("BandRail"),WA,WB,121,WallThick+12,EZSKit::Titanium,-WallThick*.3);
   KRod(TEXT("Cove"),WA,WB,WallHeight,WallThick+70,Rock?EZSKit::ConcreteRaw:EZSKit::ConcreteWarm,-WallThick*.3);
   // Half-round riveted pilasters every 3 m.
   FVector2D Dir=(WB-WA)/FMath::Max(Len,1.0);
   for(double T=300;T<Len-150;T+=300){
    FVector2D C=WA+Dir*T;
    KShape(Cylinder,TEXT("WallRib"),FVector(C.X,C.Y,WallHeight/2),FVector(WallThick+26,WallThick+26,WallHeight),FRotator::ZeroRotator,EZSKit::Titanium,false);
   }
  }
  for(int32 I=0;I<P.N;I++){
   FVector2D C=ToWorld(P.P[I]);
   // Round columns at every corner (collision stays the old square, hidden, so nothing
   // about movement changes), with a hazard-striped bumper ring, a flared base and capital.
   // (Baked: the modelled column is round, so its collision is a matching cylinder.)
   auto* Col=Shape(Baked?Cylinder:Cube,TEXT("Pillar"),FVector(C.X,C.Y,WallHeight/2),FVector(PillarSize,PillarSize,WallHeight),FRotator::ZeroRotator,Pillar,true);
   Col->SetActorHiddenInGame(true); Col->GetStaticMeshComponent()->SetCastShadow(false);
   KShape(Cylinder,TEXT("Column"),FVector(C.X,C.Y,WallHeight/2),FVector(PillarSize*1.15,PillarSize*1.15,WallHeight),FRotator::ZeroRotator,EZSKit::ConcreteWarm,false);
   KShape(Cylinder,TEXT("ColumnBumper"),FVector(C.X,C.Y,45),FVector(PillarSize*1.15+10,PillarSize*1.15+10,90),FRotator::ZeroRotator,EZSKit::Hazard,false);
   KShape(Cylinder,TEXT("ColumnBase"),FVector(C.X,C.Y,4),FVector(PillarSize*1.15+24,PillarSize*1.15+24,8),FRotator::ZeroRotator,EZSKit::Titanium,false);
   KShape(Cylinder,TEXT("ColumnCap"),FVector(C.X,C.Y,WallHeight-40),FVector(PillarSize*1.15+22,PillarSize*1.15+22,24),FRotator::ZeroRotator,EZSKit::Titanium,false);
  }
 }

 // +1 if the room is to the right of segment I (A->B, world space), -1 if to the left.
 // Inside=true for the outer wall (the room is inside the loop), false for rock masses.
 static double RoomSide(const FZSPoly& P,int32 I,bool Inside){
  FPx A=P.P[I], B=P.P[(I+1)%P.N];
  FVector2D D=ToWorld(B)-ToWorld(A); double Len=D.Size(); if(Len<1) return 1;
  FVector2D Right=FVector2D(-D.Y,D.X)/Len;
  FVector2D Probe=(ToWorld(A)+ToWorld(B))/2+Right*150;
  bool RightIsIn=FZSNav::InPoly(ToPixel(FVector(Probe.X,Probe.Y,0)),P.P,P.N);
  return (RightIsIn==Inside)?1:-1;
 }

 // Pipes along the inside face of a closed polygon. Inside=true for the outer wall (the
 // room is inside the loop), false for rock masses (the room is outside the loop).
 void PipesAlong(const FZSPoly& P,bool Inside,bool Two){
  for(int32 I=0;I<P.N;I++){
   FPx A=P.P[I], B=P.P[(I+1)%P.N];
   if((ToWorld(B)-ToWorld(A)).Size()<1) continue;
   double Side=RoomSide(P,I,Inside);
   Pipe(A,B,520,Side*(WallThick/2+20),22,EZSKit::Rust);
   if(Two) Pipe(A,B,478,Side*(WallThick/2+16),14,EZSKit::Copper);
  }
 }

 void Stroke(FPx A,FPx B,double Width,uint32 Tint){
  Run(TEXT("FloorPaint"),A,B,0,1.2,Width,Tint,false,Width);
 }
};

// Floor glyphs drawn as strokes in pixel space around C. Size is the half-height in pixels.
void Glyph(FBuilder& B,FPx C,char G,float Size,double Width,uint32 Tint){
 auto S=[&](float X1,float Y1,float X2,float Y2){B.Stroke({C.X+X1*Size,C.Y+Y1*Size},{C.X+X2*Size,C.Y+Y2*Size},Width,Tint);};
 switch(G){
  case 'A': S(-.75f,1,0,-1); S(0,-1,.75f,1); S(-.4f,.3f,.4f,.3f); break;
  case 'B': S(-.6f,-1,-.6f,1); S(-.6f,-1,.4f,-1); S(-.6f,0,.4f,0); S(-.6f,1,.4f,1); S(.55f,-.85f,.55f,-.15f); S(.55f,.15f,.55f,.85f); break;
  case '0': S(-.5f,-1,.5f,-1); S(-.5f,1,.5f,1); S(-.5f,-1,-.5f,1); S(.5f,-1,.5f,1); break;
  case '1': S(0,-1,0,1); S(-.3f,-.7f,0,-1); break;
  case '2': S(-.5f,-1,.5f,-1); S(.5f,-1,.5f,0); S(.5f,0,-.5f,0); S(-.5f,0,-.5f,1); S(-.5f,1,.5f,1); break;
 }
}

// ---- Shelter props (ZSKit looks). Every prop stands against a wall, at most about 32 cm
// deep, so the lanes, cover and sightlines stay as they were. ----
struct FWallSpot {
 FVector2D Face;   // point on the wall's room-side face, world cm
 FVector2D Along;  // unit, along the wall
 FVector2D Out;    // unit, from the wall into the room
 double Yaw;       // degrees, facing into the room
 FVector At(double A,double O,double Z) const {FVector2D P=Face+Along*A+Out*O; return FVector(P.X,P.Y,Z);}
};

void Lockers(FBuilder& B,const FWallSpot& S,bool Solid,int32 N){
 for(int32 K=0;K<N;K++){
  double A=(K-(N-1)*.5)*52;
  B.KBox(TEXT("Locker"),S.At(A,15,99),FVector(30,50,182),S.Yaw,EZSKit::GraphiteDark,Solid);
  for(int32 V=0;V<3;V++) B.Box(TEXT("LockerVent"),S.At(A,30.5,170-V*7),FVector(2,30,3),S.Yaw,0x1a1c1d,false);
  B.KBox(TEXT("LockerHandle"),S.At(A+17,31,110),FVector(3,3,16),S.Yaw,EZSKit::Titanium,false);
 }
 B.KBox(TEXT("LockerPlinth"),S.At(0,16,4),FVector(32,N*52+4,8),S.Yaw,EZSKit::Titanium,false);
}

void Console(FBuilder& B,const FWallSpot& S,bool Solid){
 B.KBox(TEXT("ConsoleCabinet"),S.At(0,14,58),FVector(28,140,116),S.Yaw,EZSKit::Titanium,Solid);
 B.KShape(B.Cube,TEXT("ConsoleDesk"),S.At(0,20,121),FVector(26,140,8),FRotator(-20,S.Yaw,0),EZSKit::GraphiteDark,false);
 B.KBox(TEXT("ConsoleMonitor"),S.At(0,16,168),FVector(30,64,50),S.Yaw,EZSKit::GraphiteDark,false);
 B.KBox(TEXT("ConsoleScreen"),S.At(0,31.5,170),FVector(2,50,36),S.Yaw,EZSKit::Screen,false);
 const uint32 Keys[]={0xd03a2a,0x3ad06a,0xe0b030,0x3a8ad0};
 for(int32 K=0;K<4;K++) B.Box(TEXT("ConsoleKey"),S.At(-45+K*30,27,126),FVector(6,10,4),S.Yaw,Keys[K],false);
}

void Barrels(FBuilder& B,const FWallSpot& S,bool Solid,int32 Seed){
 const int32 N=2+Seed%2;
 for(int32 K=0;K<N;K++){
  FVector C=S.At((K-(N-1)*.5)*56,27,0);
  EZSKit Body=(Seed+K)%3==0?EZSKit::Graphite:((Seed+K)%3==1?EZSKit::Rust:EZSKit::TealAccent);
  B.KShape(B.Cylinder,TEXT("Barrel"),C+FVector(0,0,45),FVector(50,50,90),FRotator::ZeroRotator,Body,Solid);
  for(double Z:{28.0,62.0}) B.KShape(B.Cylinder,TEXT("BarrelRing"),C+FVector(0,0,Z),FVector(53,53,4),FRotator::ZeroRotator,EZSKit::Titanium,false);
  B.KShape(B.Cylinder,TEXT("BarrelLid"),C+FVector(0,0,91),FVector(46,46,2),FRotator::ZeroRotator,EZSKit::Titanium,false);
 }
}

void Shelf(FBuilder& B,const FWallSpot& S,bool Solid,int32 Seed){
 for(double A:{-92.0,92.0}) for(double O:{3.0,29.0})
  B.KBox(TEXT("ShelfPost"),S.At(A,O,100),FVector(4,4,200),S.Yaw,EZSKit::Titanium,Solid);
 for(int32 L=0;L<3;L++){
  double Z=40+L*60;
  B.KBox(TEXT("ShelfBoard"),S.At(0,16,Z),FVector(30,188,4),S.Yaw,EZSKit::Wood,Solid);
  // a few supply boxes and tins on each board
  for(int32 K=0;K<3;K++){
   int32 H=(Seed*7+L*5+K*3)%5;
   if(H==0) continue;
   double W=24+H*3, Ht=18+H*4;
   B.KBox(TEXT("ShelfBox"),S.At(-60+K*60+(H-2)*4,15,Z+2+Ht/2),FVector(24,W,Ht),S.Yaw+(H-2)*4,H%2?EZSKit::Wood:EZSKit::Graphite,false);
  }
 }
}

// A round shelter vault door set into the wall, facing Out. Decorative: the wall stays solid.
void VaultDoor(FBuilder& B,const FWallSpot& S,EZSKit Door){
 const double Z=235;
 const FRotator Axis(90,S.Yaw,0);   // cylinder axis (local Z) laid along Out
 B.KShape(B.Cylinder,TEXT("VaultFrame"),S.At(0,6,Z),FVector(470,470,12),Axis,EZSKit::Rust,false);
 B.KShape(B.Cylinder,TEXT("VaultRim"),S.At(0,10,Z),FVector(420,420,8),Axis,EZSKit::Titanium,false);
 B.KShape(B.Cylinder,TEXT("VaultDoor"),S.At(0,20,Z),FVector(390,390,20),Axis,Door,false);
 B.KShape(B.Cylinder,TEXT("VaultHub"),S.At(0,34,Z),FVector(110,110,14),Axis,EZSKit::Titanium,false);
 for(int32 K=0;K<3;K++)
  B.KShape(B.Cube,TEXT("VaultSpoke"),S.At(0,32,Z),FVector(8,300,16),FRotator(0,S.Yaw,K*60),EZSKit::Titanium,false);
 for(int32 K=0;K<12;K++){
  double R=FMath::DegreesToRadians(K*30.0);
  B.KShape(B.Cylinder,TEXT("VaultBolt"),S.At(FMath::Cos(R)*170,32,Z+FMath::Sin(R)*170),FVector(20,20,8),Axis,EZSKit::Titanium,false);
 }
 for(double H:{-110.0,110.0}) B.KBox(TEXT("VaultHinge"),S.At(232,22,Z+H),FVector(36,40,60),S.Yaw,EZSKit::Titanium,false);
 B.KBox(TEXT("VaultSill"),S.At(0,14,4),FVector(28,480,8),S.Yaw,EZSKit::Hazard,false);
}

// A spot on the room-side face of segment I of closed wall P, T cm from its start.
FWallSpot SpotOn(const FZSPoly& P,int32 I,bool Inside,double T){
 FVector2D A=ToWorld(P.P[I]), D=ToWorld(P.P[(I+1)%P.N])-A;
 FWallSpot S; S.Along=D.GetSafeNormal();
 S.Out=FVector2D(-S.Along.Y,S.Along.X)*FBuilder::RoomSide(P,I,Inside);
 S.Face=A+S.Along*T+S.Out*(WallThick/2);
 S.Yaw=FMath::RadiansToDegrees(FMath::Atan2(S.Out.Y,S.Out.X));
 return S;
}

// Props along the outer wall and the rock masses, kept clear of alarms, breakers, spawn
// barriers and the vault doors.
void Dress(FBuilder& B){
 const bool Solid=CVarKitPropCollision.GetValueOnGameThread()!=0;
 TArray<FVector2D> Keep;
 for(const FPx& A:Alarms) Keep.Add(ToWorld(A));
 for(const FBreaker& K:Breakers) Keep.Add(ToWorld(K.At));
 for(const auto& Bar:Barriers) for(const FPx& E:Bar) Keep.Add(ToWorld(E));
 Keep.Add(ToWorld(SpawnAttack)); Keep.Add(ToWorld(SpawnDefend));
 Keep.Add(ToWorld({125,730})); Keep.Add(ToWorld({1022,265}));  // blast doors
 Keep.Add(ToWorld({800,850})); Keep.Add(ToWorld({315,45}));    // observation windows (baked)
 auto Clear=[&](FVector2D P){for(const FVector2D& K:Keep) if((K-P).SizeSquared()<450.0*450.0) return false; return true;};

 int32 Spots=0;
 for(int32 WI=0;WI<=5;WI++){
  const FZSPoly& P=Walls[WI];
  for(int32 I=0;I<P.N;I++){
   double Len=(ToWorld(P.P[(I+1)%P.N])-ToWorld(P.P[I])).Size();
   if(Len<900) continue;
   for(double T=380;T<Len-380;T+=720){
    FWallSpot S=SpotOn(P,I,WI==0,T);
    if(!Clear(S.Face)) continue;
    int32 H=(WI*131+I*37+int32(T)/7)%7;
    switch(H){
     case 0: case 4: Lockers(B,S,Solid,3); break;
     case 1: Console(B,S,Solid); break;
     case 2: case 5: Barrels(B,S,Solid,H+I); break;
     case 3: Shelf(B,S,Solid,I+WI); break;
     default: break;  // leave some wall bare
    }
    Spots++;
   }
  }
 }
 UE_LOG(LogTemp,Log,TEXT("Stillpoint: %d shelter prop spots, kit materials %s"),Spots,ZSKit::Available()?TEXT("on"):TEXT("not imported yet (flat colours)"));
}

}

FVector ZSArena::SentinelStart(int32 Index){
 using namespace ZSStillpointLayout; using namespace ZSStillpoint;
 FVector2D C=ToWorld(SentinelSpots[FMath::Clamp(Index,0,Count(SentinelSpots)-1)]);
 return FVector(C.X,C.Y,86);  // 1 cm above the floor, so the sliding sweep doesn't snag
}

bool ZSArena::FindPath(const FVector& From, const FVector& To, TArray<FVector>& OutPath){
 using namespace ZSStillpointLayout; using namespace ZSStillpoint;
 OutPath.Reset();
 for(const FPx& P:Nav().FindPath(ToPixel(From),ToPixel(To))){
  FVector2D C=ToWorld(P);
  OutPath.Add(FVector(C.X,C.Y,From.Z));
 }
 if(OutPath.Num()) OutPath.Last()=FVector(To.X,To.Y,From.Z);
 return OutPath.Num()>0;
}

bool ZSArena::IsWalkableLine(const FVector& From, const FVector& To){
 using namespace ZSStillpointLayout; using namespace ZSStillpoint;
 return FZSNav::Clear(ToPixel(From),ToPixel(To));
}

void ZSArena::Build(UWorld* W, TArray<TObjectPtr<AZSSentinel>>& OutSentinels){
 using namespace ZSStillpointLayout; using namespace ZSStillpoint;
 FBuilder B;
 B.W=W;
 B.Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
 B.Cylinder=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
 B.Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 Nav();  // build the navigation grid now rather than on the first bot's first step

 // Floor and ceiling slabs over the whole map, and riveted steel ceiling beams. With the
 // shelter kit imported the floor is poured concrete (its texture carries the slab joints),
 // the spawn rooms and sites get worn two-tone vinyl tile, and the ceiling is dark concrete.
 ZSKit::Rescan();
 // With the baked meshes imported, everything from here to the dressing is collision only.
 B.Baked=ZSBaked::Available();
 FVector2D Lo=ToWorld({30,870}), Hi=ToWorld({1100,30});
 FVector Mid((Lo.X+Hi.X)/2,(Lo.Y+Hi.Y)/2,0), Span(Hi.X-Lo.X,Hi.Y-Lo.Y,0);
 B.Skin(B.Box(TEXT("Floor"),FVector(Mid.X,Mid.Y,-25),FVector(Span.X,Span.Y,50),0,Floor),EZSKit::ConcreteWarm);
 B.Skin(B.Box(TEXT("Ceiling"),FVector(Mid.X,Mid.Y,WallHeight+25),FVector(Span.X,Span.Y,50),0,Ceiling),EZSKit::ConcreteCeiling);
 if(!ZSKit::Available()){  // flat-colour fallback still needs drawn seams
  for(double X=Lo.X;X<=Hi.X;X+=200) B.Box(TEXT("FloorSeam"),FVector(X,Mid.Y,.6),FVector(3,Span.Y,1),0,FloorSeam,false);
  for(double Y=Lo.Y;Y<=Hi.Y;Y+=200) B.Box(TEXT("FloorSeam"),FVector(Mid.X,Y,.6),FVector(Span.X,3,1),0,FloorSeam,false);
 }
 // Round ventilation ducts across the ceiling instead of square beams, with collar rings.
 for(double X=Lo.X+250;X<=Hi.X;X+=500){
  B.KRod(TEXT("Duct"),FVector2D(X,Lo.Y),FVector2D(X,Hi.Y),WallHeight-34,46,EZSKit::Titanium);
  for(double Y=Lo.Y+300;Y<Hi.Y;Y+=600) B.KRod(TEXT("DuctCollar"),FVector2D(X-5,Y),FVector2D(X+5,Y),WallHeight-34,54,EZSKit::Rust);
 }
 // Vinyl tile over each site: two overlapping rectangles fill the octagon (same material and
 // height, so the overlap doesn't flicker).
 auto TileRect=[&](float L,float T,float R,float Bt){
  FVector2D C=ToWorld({(L+R)/2,(T+Bt)/2});
  B.KBox(TEXT("SiteTile"),FVector(C.X,C.Y,.5),FVector((Bt-T)*PxToCm,(R-L)*PxToCm,1),0,EZSKit::FloorPlate,false);
 };
 TileRect(285,70,440,305); TileRect(240,105,490,260);   // B
 TileRect(745,625,900,850); TileRect(710,680,955,800);  // A

 // Walls (cinder block on the rock masses), and pipes along the outer wall and the big
 // rock faces.
 for(int32 I=0;I<Count(Walls);I++) B.WallLine(Walls[I],I>=1&&I<=5);
 // (No wall pipes: ganath found them cluttered. PipesAlong is kept for later use.)

 // Cover, same footprints and heights as before, dressed by size: small blocks are wooden
 // supply crates with steel corners, medium ones riveted steel supply lockers, and the big
 // ones poured concrete barriers with a hazard-striped top edge.
 int32 CoverIndex=0;
 for(const FBlock& D:Blocks){
  FVector2D C=ToWorld({(D.L+D.R)/2,(D.T+D.B)/2});
  FVector Size((D.B-D.T)*PxToCm,(D.R-D.L)*PxToCm,D.H*100);
  const double Long=FMath::Max(Size.X,Size.Y);
  const EZSKit Steel[]={EZSKit::Graphite,EZSKit::GraphiteDark,EZSKit::TealAccent};
  if(Long<=320){
   B.KRounded(TEXT("Cover"),FVector(C.X,C.Y,Size.Z/2),Size,0,EZSKit::Wood,8);
   for(int32 K=0;K<4;K++){
    FVector Corner(C.X+(K&1?1:-1)*(Size.X/2-8),C.Y+(K&2?1:-1)*(Size.Y/2-8),Size.Z/2);
    B.KShape(B.Cylinder,TEXT("CoverCorner"),Corner,FVector(18,18,Size.Z+2),FRotator::ZeroRotator,EZSKit::Titanium,false);
   }
   B.KRounded(TEXT("CoverStrap"),FVector(C.X,C.Y,Size.Z*.5),FVector(Size.X+3,Size.Y+3,10),0,EZSKit::Titanium,9,false);
  }else if(Long<=600){
   B.KRounded(TEXT("Cover"),FVector(C.X,C.Y,Size.Z/2),Size,0,Steel[CoverIndex%3],22);
   B.KRounded(TEXT("CoverLid"),FVector(C.X,C.Y,Size.Z+2),FVector(Size.X+6,Size.Y+6,6),0,EZSKit::Titanium,25,false);
   B.KRounded(TEXT("CoverBand"),FVector(C.X,C.Y,10),FVector(Size.X+4,Size.Y+4,20),0,EZSKit::Hazard,24,false);
  }else{
   B.KRounded(TEXT("Cover"),FVector(C.X,C.Y,Size.Z/2),Size,0,EZSKit::ConcreteWarm,60);
   B.KRounded(TEXT("CoverLid"),FVector(C.X,C.Y,Size.Z-10),FVector(Size.X+4,Size.Y+4,20),0,EZSKit::Hazard,62,false);
  }
  if(D.Top>0){
   // A crate stacked on the left/top half (the long axis), for the jump-up peek.
   const bool AlongX=Size.X>=Size.Y;
   FVector TopSize(AlongX?Size.X/2:Size.X,AlongX?Size.Y:Size.Y/2,D.Top*100);
   // Pixel left/top maps to world +X (top) and -Y (left), see ToWorld.
   FVector TopC(C.X+(AlongX?Size.X/4:0),C.Y-(AlongX?0:Size.Y/4),Size.Z+TopSize.Z/2);
   B.KRounded(TEXT("Cover"),TopC,TopSize-FVector(10,10,0),0,EZSKit::Wood,8);
  }
  CoverIndex++;
 }

 // Shelter dressing: a round vault door on the back wall of each spawn room, and lockers,
 // consoles, barrels and supply shelves along the walls.
 {
  FWallSpot Atk; Atk.Face=ToWorld({125,730}); Atk.Out=FVector2D(1,0); Atk.Along=FVector2D(0,1); Atk.Yaw=0;
  Atk.Face+=Atk.Out*(WallThick/2);
  VaultDoor(B,Atk,EZSKit::TealAccent);
  FWallSpot Def; Def.Face=ToWorld({1022,265}); Def.Out=FVector2D(-1,0); Def.Along=FVector2D(0,-1); Def.Yaw=180;
  Def.Face+=Def.Out*(WallThick/2);
  VaultDoor(B,Def,EZSKit::Graphite);
 }
 Dress(B);
 B.Baked=false;
 ZSBaked::Spawn(W);

 // Sites: orange boundary, big letters, and hidden markers for the objective rules.
 for(const FZSPoly& Site:{FZSPoly{SiteB,Count(SiteB),true},FZSPoly{SiteA,Count(SiteA),true}})
  for(int32 I=0;I<Site.N;I++) B.Stroke(Site.P[I],Site.P[(I+1)%Site.N],12,SitePaint);
 Glyph(B,LetterB,'B',40,110,BPaint);
 Glyph(B,LetterA,'A',40,110,SitePaint);
 for(int32 I=0;I<2;I++){
  FVector2D C=ToWorld(I?LetterB:LetterA);
  auto* M=B.Box(TEXT("SiteMarker"),FVector(C.X,C.Y,1),FVector(10,10,2),0,SitePaint,false);
  M->Tags.Add(I?FName(TEXT("ZS.SiteB")):FName(TEXT("ZS.SiteA")));
  M->SetActorHiddenInGame(true);
 }

 // Spawn rooms: dark floor pads with their numbers, and the blue barrier curtains. The
 // game mode shows and hides actors tagged SpawnBarrier during the buy phase.
 FPx Pads[]={SpawnAttack,SpawnDefend};
 for(int32 I=0;I<2;I++){
  FVector2D C=ToWorld(Pads[I]);
  B.Skin(B.Box(TEXT("SpawnPad"),FVector(C.X,C.Y,.8),FVector(1000,1000,1.2),0,SpawnPad,false),EZSKit::FloorPlate);
  Glyph(B,{Pads[I].X-14,Pads[I].Y},'0',14,40,SpawnPaint);
  Glyph(B,{Pads[I].X+14,Pads[I].Y},I?'2':'1',14,40,SpawnPaint);
 }
 for(const auto& Bar:Barriers){
  for(int32 H=0;H<=6;H++) B.Run(TEXT("SpawnBarrier"),Bar[0],Bar[1],H*50,4,6,Barrier,false);
  float Len=FMath::Sqrt(FMath::Square(Bar[1].X-Bar[0].X)+FMath::Square(Bar[1].Y-Bar[0].Y));
  int32 Cols=FMath::Max(1,FMath::RoundToInt(Len*PxToCm/100));
  for(int32 I=0;I<=Cols;I++){
   float T=float(I)/Cols;
   FVector2D C=ToWorld({Bar[0].X+(Bar[1].X-Bar[0].X)*T,Bar[0].Y+(Bar[1].Y-Bar[0].Y)*T});
   B.Box(TEXT("SpawnBarrier"),FVector(C.X,C.Y,150),FVector(4,4,300),0,Barrier,false);
  }
  for(const FPx& End:Bar){
   FVector2D C=ToWorld(End);
   B.Box(TEXT("BarrierPost"),FVector(C.X,C.Y,160),FVector(25,25,320),0,CrateBand);
  }
 }

 // Lights, alarms, emergency lamps and breakers, all handed to the light rig, which runs
 // the alert pulse and blackouts (ZSLights.h).
 auto* Rig=W->SpawnActor<AZSLightRig>();
 auto Light=[&](FVector At,float Candela,float Radius,FLinearColor Color,bool Shadows){
  auto* PL=W->SpawnActor<APointLight>(At,FRotator::ZeroRotator);
  auto* L=CastChecked<UPointLightComponent>(PL->GetLightComponent());
  L->SetMobility(EComponentMobility::Movable);
  L->SetIntensityUnits(ELightUnits::Candelas);
  L->SetIntensity(Candela);
  L->SetAttenuationRadius(Radius);
  L->SetLightColor(Color);
  L->SetCastShadows(Shadows);
  return L;
 };
 for(int32 I=0;I<Count(Lights);I++){
  FVector2D C=ToWorld(Lights[I]);
  B.KBox(TEXT("LightHousing"),FVector(C.X,C.Y,WallHeight-6),FVector(44,200,10),0,EZSKit::Titanium,false);
  auto* Tube=B.Box(TEXT("LightTube"),FVector(C.X,C.Y,WallHeight-13),FVector(26,180,5),0,Fixture,false);
  // Only the two spawn lights cast shadows, to keep the cost down.
  auto* L=Light(FVector(C.X,C.Y,WallHeight-45),LightCandela,LightRadius,FLinearColor(1,.96,.9),I<2);
  Tube->Tags.Add(TEXT("ZS.NoInstance"));  // the rig changes it, so it must stay its own actor
  Rig->AddCeilingLight(L,Tube->GetStaticMeshComponent());
 }
 for(const FPx& A:Alarms){
  FVector2D C=ToWorld(A);
  auto* Lamp=B.Box(TEXT("AlarmLamp"),FVector(C.X,C.Y,320),FVector(40,40,40),0,Alarm,false);
  Lamp->Tags.Add(TEXT("ZS.NoInstance"));
  Rig->AddAlarm(Light(FVector(C.X,C.Y,320),25,600,FLinearColor(1,.08,.05),false),Lamp->GetStaticMeshComponent());
  // Amber emergency lamp low on the wall below each alarm, dark until a blackout.
  B.Box(TEXT("EmergencyLamp"),FVector(C.X,C.Y,45),FVector(24,24,14),0,CrateBand,false);
  Rig->AddEmergencyLight(Light(FVector(C.X,C.Y,55),0,700,FLinearColor(1,.55,.15),false));
 }
 for(const FBreaker& K:Breakers){
  FVector2D C=ToWorld(K.At);
  FVector2D Face=ToWorld({K.At.X+K.Facing.X,K.At.Y+K.Facing.Y})-C; Face.Normalize();
  double Yaw=FMath::RadiansToDegrees(FMath::Atan2(Face.Y,Face.X));
  auto* BreakerBox=B.KBox(TEXT("Breaker"),FVector(C.X,C.Y,150),FVector(20,90,120),Yaw,EZSKit::Titanium);
  FVector2D LampAt=C+Face*12;
  auto* Lamp=B.Box(TEXT("BreakerLamp"),FVector(LampAt.X,LampAt.Y,195),FVector(6,20,12),Yaw,0x30ff60,false);
  BreakerBox->Tags.Add(TEXT("ZS.NoInstance")); Lamp->Tags.Add(TEXT("ZS.NoInstance"));
  FVector2D Front=C+Face*120;
  Rig->AddBreaker(BreakerBox,Lamp->GetStaticMeshComponent(),FVector(Front.X,Front.Y,100),FString(ANSI_TO_TCHAR(K.Name)));
 }
 Rig->Finish(CircuitRadiusPx*PxToCm);
 // Build runs inside the player's BeginPlay, before the world has finished starting play,
 // so make sure the actors that need to tick have begun play (it's a no-op if they have).
 if(!Rig->HasActorBegunPlay()) Rig->DispatchBeginPlay();

 // Sentinels. AZSMode::ResetRound moves them to their start spots.
 for(int32 I=0;I<SentinelCount;I++){
  auto* Bot=B.Box<AZSSentinel>(TEXT("Sentinel"),FVector(0,0,85),FVector(55,75,170),0,0xca3345);
  Bot->Index=I;
  OutSentinels.Add(Bot);
  auto* V=B.Box(TEXT("Visor"),FVector(-28,0,148),FVector(8,65,22),0,0xffbf37,false);
  V->AttachToActor(Bot,FAttachmentTransformRules::KeepWorldTransform);
  if(!Bot->HasActorBegunPlay()) Bot->DispatchBeginPlay();
 }
 // Fill light, fixture tones, haze and camera look live in ZSRender (rendering thread's file).
 ZSRender::SetupEnvironment(W);
 // Merge the hundreds of repeated pieces into instanced meshes. Keep this last.
 ZSInstancer::Consolidate(W);
}
