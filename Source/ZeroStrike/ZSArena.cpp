#include "ZSArena.h"
#include "Components/TextRenderComponent.h"
#include "ZSAssets.h"
#include "ZSInstancer.h"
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

constexpr float LightCandela=215;   // brightness of each ceiling light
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
 UStaticMesh* Cube=nullptr;
 UStaticMesh* Cylinder=nullptr;
 UMaterialInterface* Mat=nullptr;
 TMap<uint32,UMaterialInstanceDynamic*> Palette;
 UStaticMesh *FanBank=nullptr,*Brace=nullptr,*Frame=nullptr;
 UMaterialInterface* Enamel=nullptr;
 // Bevel kit (Tools/Bevel): chamfered stand-ins for the engine cube and cylinder, baked per
 // size bucket so the 2.5 cm chamfer keeps its width however far a shape is stretched.
 UStaticMesh* BevelBox[4][4][4]={};
 UStaticMesh* BevelCyl[4][4]={};
 UStaticMesh *IBeam=nullptr,*WallPanel=nullptr,*PipeClamp=nullptr;

 static int32 Bucket(double Cm){ Cm=FMath::Abs(Cm); return Cm<25?0:Cm<135?1:Cm<670?2:3; }
 void LoadBevel(){
  auto Find=[](const FString& Id)->UStaticMesh*{
   return LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Environment/Kit/Bevel/%s.%s"),*Id,*Id),nullptr,LOAD_NoWarn|LOAD_Quiet);
  };
  int32 N=0;
  for(int32 A=0;A<4;++A) for(int32 B=0;B<4;++B){
   N+=!!(BevelCyl[A][B]=Find(FString::Printf(TEXT("SM_BCyl_%d%d"),A,B)));
   for(int32 C=0;C<4;++C) N+=!!(BevelBox[A][B][C]=Find(FString::Printf(TEXT("SM_BBox_%d%d%d"),A,B,C)));
  }
  IBeam=Find(TEXT("SM_IBeam")); WallPanel=Find(TEXT("SM_WallPanel")); PipeClamp=Find(TEXT("SM_PipeClamp"));
  UE_LOG(LogTemp,Display,TEXT("Stillpoint bevel kit: %d of 80 shapes"),N);
 }
 // The bevelled variant of an engine cube or cylinder at this size, else the mesh itself.
 UStaticMesh* Rounded(UStaticMesh* Mesh,const FVector& Size) const {
  UStaticMesh* R=nullptr;
  if(Mesh && Mesh==Cube) R=BevelBox[Bucket(Size.X)][Bucket(Size.Y)][Bucket(Size.Z)];
  else if(Mesh && Mesh==Cylinder) R=BevelCyl[Bucket(FMath::Max(Size.X,Size.Y))][Bucket(Size.Z)];
  return R?R:Mesh;
 }

 void LoadArchitecture(){
  auto Find=[](const TCHAR* Id)->UStaticMesh*{
   const FString Path=FString::Printf(TEXT("/Game/Environment/Kit/Architecture/%s.%s"),Id,Id);
   return LoadObject<UStaticMesh>(nullptr,*Path,nullptr,LOAD_NoWarn|LOAD_Quiet);
  };
  FanBank=Find(TEXT("SM_ShelterExhaust"));
  Brace=Find(TEXT("SM_ArcBrace"));
  Frame=Find(TEXT("SM_LinearFrame"));
  Enamel=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Kit/Architecture/M_Enamel.M_Enamel"),nullptr,LOAD_NoWarn|LOAD_Quiet);
  UE_LOG(LogTemp,Display,TEXT("Stillpoint architecture: fan %d brace %d frame %d enamel %d"),!!FanBank,!!Brace,!!Frame,!!Enamel);
 }

 bool Detail(UStaticMesh* Mesh,const TCHAR* Label,FVector Where,double Yaw){
  if(!Mesh || !Enamel)return false;
  auto* Part=Shape(Mesh,Label,Where,FVector(100),FRotator(0,Yaw,0),0,false);
  Part->GetStaticMeshComponent()->SetMaterial(0,Enamel);
  return true;
 }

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
  T* A=W->SpawnActor<T>(Centre,Rot);
  auto* C=A->GetStaticMeshComponent();
  C->SetMobility(EComponentMobility::Movable);
  C->SetStaticMesh(Rounded(Mesh,Size));
  A->SetActorScale3D(Size/100);
  C->SetCollisionProfileName(Solid?TEXT("BlockAll"):TEXT("NoCollision"));
  if(!Solid) C->SetCastShadow(false);
  if(auto* M=Paint(Tint)) C->SetMaterial(0,M);
  A->Tags.Add(FName(Label));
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

 // A real modeled prop (Poly Haven, imported by Tools/FreeAssets) fitted into a box. Mode:
 // 0 stretch to fill the box, 1 uniform scale standing on the box's bottom, 2 uniform hanging
 // from its top. The prop's long side is turned to the box's long side. No collision: callers
 // keep an invisible box for that. Returns null if the prop isn't imported.
 AStaticMeshActor* Prop(const TCHAR* Id,const TCHAR* Label,const FVector& Centre,const FVector& Size,double Yaw,int32 Mode){
  UStaticMesh* M=ZSAssets::Prop(Id);
  if(!M) return nullptr;
  const FBox Bx=M->GetBoundingBox();
  const FVector E=Bx.GetSize().ComponentMax(FVector(.1));
  const bool Turn=(Size.X>=Size.Y)!=(E.X>=E.Y);
  const FVector Target=Turn?FVector(Size.Y,Size.X,Size.Z):Size;  // in the prop's own axes
  FVector Sc=Target/E;
  if(Mode!=0) Sc=FVector(Sc.GetMin());
  const FQuat Q=FRotator(0,Yaw+(Turn?90:0),0).Quaternion();
  FVector Anchor=Bx.GetCenter(), At=Centre;
  if(Mode==1){Anchor.Z=Bx.Min.Z; At.Z-=Size.Z/2;}
  if(Mode==2){Anchor.Z=Bx.Max.Z; At.Z+=Size.Z/2;}
  AStaticMeshActor* A=W->SpawnActor<AStaticMeshActor>(At-Q.RotateVector(Anchor*Sc),Q.Rotator());
  auto* C=A->GetStaticMeshComponent();
  C->SetMobility(EComponentMobility::Movable);
  C->SetStaticMesh(M);
  A->SetActorScale3D(Sc);
  C->SetCollisionProfileName(TEXT("NoCollision"));
  A->Tags.Add(FName(Label));
#if WITH_EDITOR
  A->SetActorLabel(Label);
#endif
  return A;
 }
 // An invisible box that only blocks (keeps the old collision where a prop now stands).
 AStaticMeshActor* Blocker(const TCHAR* Label,const FVector& Centre,const FVector& Size,double Yaw){
  AStaticMeshActor* A=Box(Label,Centre,Size,Yaw,0x808080,true);
  A->SetActorHiddenInGame(true);
  return A;
 }
 // Fills a box with a neat stack of crates (Ids alternate per crate), for cover.
 bool CrateStack(const TCHAR* const* Ids,int32 NumIds,const FVector& Centre,const FVector& Size,int32 Seed){
  UStaticMesh* First=ZSAssets::Prop(Ids[0]);
  if(!First) return false;
  const FVector E=First->GetBoundingBox().GetSize().ComponentMax(FVector(1));
  const double CLong=FMath::Max(E.X,E.Y), CShort=FMath::Min(E.X,E.Y);
  const bool XLong=Size.X>=Size.Y;
  const int32 NX=FMath::Clamp(FMath::RoundToInt((XLong?Size.X/CLong:Size.X/CShort)),1,4);
  const int32 NY=FMath::Clamp(FMath::RoundToInt((XLong?Size.Y/CShort:Size.Y/CLong)),1,4);
  const int32 NZ=FMath::Clamp(FMath::RoundToInt(Size.Z/E.Z),1,4);
  const FVector Cell(Size.X/NX,Size.Y/NY,Size.Z/NZ);
  int32 K=Seed;
  for(int32 Z=0;Z<NZ;Z++) for(int32 Y=0;Y<NY;Y++) for(int32 X=0;X<NX;X++,K++){
   const FVector C=Centre-Size/2+Cell*FVector(X+.5,Y+.5,Z+.5);
   const double Jitter=((K*37)%7-3)*.8;  // a degree or two, so stacks look hand-placed
   Prop(Ids[K%NumIds],TEXT("Crate"),C,Cell*FVector(.98,.98,1),Jitter,0);
  }
  return true;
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
   KBox(TEXT("PipeClamp"),FVector(C.X,C.Y,Height),FVector(8,Diameter+8,Diameter+8),Yaw,EZSKit::SteelGrey,false);
  }
 }

 // A wall along a polyline, shelter style: painted concrete (cinder block on the rock masses)
 // over a teal lower band, a steel kick strip and cornice, riveted steel ribs every 3 m, and
 // a concrete pillar at each corner with a hazard-striped bumper and a steel cap.
 void WallLine(const FZSPoly& P,bool Rock){
  int32 Segs=P.Closed?P.N:P.N-1;
  for(int32 I=0;I<Segs;I++){
   FPx A=P.P[I], B=P.P[(I+1)%P.N];
   KRun(TEXT("Wall"),A,B,0,WallHeight,WallThick,Rock&&I%3==0?EZSKit::CinderBlock:EZSKit::Concrete,true,WallThick);
   KRun(TEXT("WallLow"),A,B,0,120,WallThick+4,Rock?EZSKit::SteelBlue:EZSKit::WallBand,false,WallThick-30);
   KRun(TEXT("Datum"),A,B,106,5,WallThick+6,Rock?EZSKit::SteelMint:EZSKit::SteelYellow,false,WallThick-30);
   KRun(TEXT("Kick"),A,B,0,18,WallThick+10,EZSKit::SteelGrey,false,WallThick-30);
   KRun(TEXT("BandTrim"),A,B,118,6,WallThick+8,EZSKit::SteelGrey,false,WallThick-30);
   KRun(TEXT("Cornice"),A,B,WallHeight-35,14,WallThick+10,EZSKit::SteelGrey,false,WallThick-30);
   FVector2D WA=ToWorld(A), WB=ToWorld(B);
   double Len=(WB-WA).Size();
   // Cast-concrete lift joints and tie recesses. Span both faces with one
   // non-colliding piece so the existing instancer can batch each finish.
   if(Len>510 && !(Rock&&I%3==0)){
    const FVector2D Along=(WB-WA)/Len;
    const double Angle=FMath::RadiansToDegrees(FMath::Atan2(Along.Y,Along.X));
    const int32 Bays=FMath::Clamp(FMath::RoundToInt(Len/375.),2,12);
    const double Depth=WallThick+1.2;
    KBox(TEXT("PourJoint"),FVector((WA+WB)*.5,411),FVector(Len-48,Depth,2.2),Angle,EZSKit::ConcreteDark,false);
    for(int32 Bay=1;Bay<Bays;++Bay){
     const FVector2D Joint=WA+Along*(Len*Bay/Bays);
     KBox(TEXT("PanelJoint"),FVector(Joint,342),FVector(2.3,Depth,560-124),Angle,EZSKit::ConcreteDark,false);
     if(Cylinder){
      for(double Z:{156.,385.,441.}){
       KShape(Cylinder,TEXT("FormTie"),FVector(Joint+Along*17,Z),FVector(6,6,Depth+.2),
        FRotator(90,Angle+90,0),EZSKit::ConcreteDark,false);
      }
     }
     if((Bay+I)%3==0){
      KBox(TEXT("PatchedSkirt"),FVector(Joint,62),FVector(84,WallThick+5,84),Angle,EZSKit::SteelBlue,false);
      KBox(TEXT("OxideEdge"),FVector(Joint,21),FVector(82,WallThick+5.5,3),Angle,EZSKit::Rust,false);
     }
    }
   }
   // Recessed extractor banks above head height, offset from the structural bays.
   if(Len>740 && (I%3!=1 || Len>1800)){
    const FVector2D Axis=(WB-WA)/Len;
    const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(Axis.Y,Axis.X));
    for(int Side:{-1,1}){
     const FVector2D Normal(-Axis.Y*Side,Axis.X*Side);
     const FVector2D Center=WA+Axis*(Len*(Side>0?.32:.66));
     auto At=[&](double Depth,double Z){
      const FVector2D V=Center+Normal*(WallThick*.5+Depth);
      return FVector(V.X,V.Y,Z);
     };
     if(Detail(FanBank,TEXT("Exhaust"),At(0,364),Yaw+(Side<0?180:0)))continue;
     KBox(TEXT("Intake"),At(4,364),FVector(234,12,116),Yaw,EZSKit::ConcreteDark,false);
     for(int J=-3;J<=3;++J)
      KShape(Cube,TEXT("Louvre"),At(13,364+J*14),FVector(218,15,4),FRotator(0,Yaw,Side*28),EZSKit::SteelGrey,false);
     KBox(TEXT("Hood"),At(14,427),FVector(250,34,10),Yaw,Rock?EZSKit::SteelMint:EZSKit::Copper,false);
    }
   }
   for(double T=420;T<Len-150;T+=520){
    if(Brace && Enamel && P.Closed){
     const FVector2D Axis=(WB-WA)/Len;
     const double Side=RoomSide(P,I,&P==&Walls[0]);
     const double FanT=Len*(Side>0?.32:.66);
     if(Len>740 && (I%3!=1 || Len>1800) && FMath::Abs(T-FanT)<155)continue;
     const FVector2D Center=WA+Axis*T+FVector2D(-Axis.Y,Axis.X)*Side*(WallThick*.5+3);
     Detail(Brace,TEXT("ArcBrace"),FVector(Center,0),FMath::RadiansToDegrees(FMath::Atan2(Axis.Y,Axis.X))+(Side<0?180:0));
     continue;
    }
    FPx S={float(A.X+(B.X-A.X)*T/Len),float(A.Y+(B.Y-A.Y)*T/Len)};
    KRun(TEXT("WallRib"),S,{S.X+(B.X-A.X)/float(Len)*.5f,S.Y+(B.Y-A.Y)/float(Len)*.5f},0,WallHeight,WallThick+12,EZSKit::SteelGrey,false,22);
   }
  }
  for(int32 I=0;I<P.N;I++){
   FVector2D C=ToWorld(P.P[I]);
   // The round column fits the existing corner footprint. Keep the nav grid conservative.
   auto Ring=[&](const TCHAR* Tag,double Z,double D,double H,EZSKit Finish,bool Solid=false){
    KShape(Cylinder,Tag,FVector(C.X,C.Y,Z),FVector(D,D,H),FRotator::ZeroRotator,Finish,Solid);
   };
   Ring(TEXT("Pillar"),WallHeight*.5,PillarSize,WallHeight,EZSKit::Concrete,true);
   Ring(TEXT("Footing"),43,PillarSize+6,86,EZSKit::ConcreteDark);
   Ring(TEXT("Collar"),88,PillarSize+9,9,Rock?EZSKit::SteelMint:EZSKit::SteelYellow);
   Ring(TEXT("Shoe"),9,PillarSize+14,18,EZSKit::SteelGrey);
   Ring(TEXT("Capital"),WallHeight-62,PillarSize+12,56,EZSKit::SteelGrey);
   Ring(TEXT("Flange"),WallHeight-23,PillarSize+40,32,EZSKit::ConcreteDark);
   Ring(TEXT("Gasket"),WallHeight-94,PillarSize+16,7,EZSKit::Copper);
   Ring(TEXT("CapitalTrim"),WallHeight-38,PillarSize+24,6,EZSKit::SteelYellow);
   Ring(TEXT("Halo"),WallHeight-44,PillarSize+22,5,EZSKit::LampAmber);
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
  B.KBox(TEXT("Locker"),S.At(A,15,99),FVector(30,50,182),S.Yaw,EZSKit::SteelMint,Solid);
  for(int32 V=0;V<3;V++) B.Box(TEXT("LockerVent"),S.At(A,30.5,170-V*7),FVector(2,30,3),S.Yaw,0x1a1c1d,false);
  B.KBox(TEXT("LockerHandle"),S.At(A+17,31,110),FVector(3,3,16),S.Yaw,EZSKit::SteelGrey,false);
 }
 B.KBox(TEXT("LockerPlinth"),S.At(0,16,4),FVector(32,N*52+4,8),S.Yaw,EZSKit::SteelGrey,false);
}

void Console(FBuilder& B,const FWallSpot& S,bool Solid){
 B.KBox(TEXT("ConsoleCabinet"),S.At(0,14,58),FVector(28,140,116),S.Yaw,EZSKit::SteelGrey,Solid);
 B.KShape(B.Cube,TEXT("ConsoleDesk"),S.At(0,20,121),FVector(26,140,8),FRotator(-20,S.Yaw,0),EZSKit::SteelMint,false);
 B.KBox(TEXT("ConsoleMonitor"),S.At(0,16,168),FVector(30,64,50),S.Yaw,EZSKit::SteelMint,false);
 B.KBox(TEXT("ConsoleScreen"),S.At(0,31.5,170),FVector(2,50,36),S.Yaw,EZSKit::Screen,false);
 const uint32 Keys[]={0xd03a2a,0x3ad06a,0xe0b030,0x3a8ad0};
 for(int32 K=0;K<4;K++) B.Box(TEXT("ConsoleKey"),S.At(-45+K*30,27,126),FVector(6,10,4),S.Yaw,Keys[K],false);
}

void Barrels(FBuilder& B,const FWallSpot& S,bool Solid,int32 Seed){
 const int32 N=2+Seed%2;
 for(int32 K=0;K<N;K++){
  FVector C=S.At((K-(N-1)*.5)*56,27,0);
  EZSKit Body=(Seed+K)%3==0?EZSKit::SteelBlue:((Seed+K)%3==1?EZSKit::Rust:EZSKit::SteelYellow);
  if(B.Prop(TEXT("Barrel_01"),TEXT("Barrel"),C+FVector(0,0,45),FVector(50,50,90),(Seed*53+K*97)%360,1)){
   if(Solid) B.KShape(B.Cylinder,TEXT("BarrelBlock"),C+FVector(0,0,45),FVector(50,50,90),FRotator::ZeroRotator,Body,true)->SetActorHiddenInGame(true);
   if(K==N-1) B.Prop(TEXT("metal_jerrycan_green"),TEXT("Jerrycan"),S.At((N*.5)*56+10,20,25),FVector(36,17,50),S.Yaw+90,1);
   continue;
  }
  B.KShape(B.Cylinder,TEXT("Barrel"),C+FVector(0,0,45),FVector(50,50,90),FRotator::ZeroRotator,Body,Solid);
  for(double Z:{28.0,62.0}) B.KShape(B.Cylinder,TEXT("BarrelRing"),C+FVector(0,0,Z),FVector(53,53,4),FRotator::ZeroRotator,EZSKit::SteelGrey,false);
  B.KShape(B.Cylinder,TEXT("BarrelLid"),C+FVector(0,0,91),FVector(46,46,2),FRotator::ZeroRotator,EZSKit::SteelGrey,false);
 }
}

void Shelf(FBuilder& B,const FWallSpot& S,bool Solid,int32 Seed){
 if(B.Prop(TEXT("steel_frame_shelves_01"),TEXT("Shelf"),S.At(0,16,100),FVector(30,192,200),S.Yaw,1)){
  if(Solid) B.Blocker(TEXT("ShelfBlock"),S.At(0,16,100),FVector(30,192,200),S.Yaw);
  return;
 }
 for(double A:{-92.0,92.0}) for(double O:{3.0,29.0})
  B.KBox(TEXT("ShelfPost"),S.At(A,O,100),FVector(4,4,200),S.Yaw,EZSKit::SteelGrey,Solid);
 for(int32 L=0;L<3;L++){
  double Z=40+L*60;
  B.KBox(TEXT("ShelfBoard"),S.At(0,16,Z),FVector(30,188,4),S.Yaw,EZSKit::Wood,Solid);
  // a few supply boxes and tins on each board
  for(int32 K=0;K<3;K++){
   int32 H=(Seed*7+L*5+K*3)%5;
   if(H==0) continue;
   double W=24+H*3, Ht=18+H*4;
   B.KBox(TEXT("ShelfBox"),S.At(-60+K*60+(H-2)*4,15,Z+2+Ht/2),FVector(24,W,Ht),S.Yaw+(H-2)*4,H%2?EZSKit::Wood:EZSKit::SteelBlue,false);
  }
 }
}

// A round shelter vault door set into the wall, facing Out. Decorative: the wall stays solid.
void VaultDoor(FBuilder& B,const FWallSpot& S,EZSKit Door){
 const double Z=235;
 const FRotator Axis(90,S.Yaw,0);   // cylinder axis (local Z) laid along Out
 B.KShape(B.Cylinder,TEXT("VaultFrame"),S.At(0,6,Z),FVector(470,470,12),Axis,EZSKit::Rust,false);
 B.KShape(B.Cylinder,TEXT("VaultRim"),S.At(0,10,Z),FVector(420,420,8),Axis,EZSKit::SteelGrey,false);
 B.KShape(B.Cylinder,TEXT("VaultDoor"),S.At(0,20,Z),FVector(390,390,20),Axis,Door,false);
 B.KShape(B.Cylinder,TEXT("VaultHub"),S.At(0,34,Z),FVector(110,110,14),Axis,EZSKit::SteelGrey,false);
 for(int32 K=0;K<3;K++)
  B.KShape(B.Cube,TEXT("VaultSpoke"),S.At(0,32,Z),FVector(8,300,16),FRotator(0,S.Yaw,K*60),EZSKit::SteelGrey,false);
 for(int32 K=0;K<12;K++){
  double R=FMath::DegreesToRadians(K*30.0);
  B.KShape(B.Cylinder,TEXT("VaultBolt"),S.At(FMath::Cos(R)*170,32,Z+FMath::Sin(R)*170),FVector(20,20,8),Axis,EZSKit::SteelGrey,false);
 }
 for(double H:{-110.0,110.0}) B.KBox(TEXT("VaultHinge"),S.At(232,22,Z+H),FVector(36,40,60),S.Yaw,EZSKit::SteelGrey,false);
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
// Lived-in clutter at the foot of a wall: boxes, bags, crates, bins and litter (Poly Haven CC0
// props, Tools/FreeAssets). No collision: everything stays low or tight to the wall.
void Clutter(FBuilder& B,const FWallSpot& S,int32 Seed){
 struct FBit{const TCHAR* Id; FVector Size; int32 Mode;};
 static const FBit Kit[]={
  {TEXT("cardboard_box_01"),FVector(39,52,34),1},{TEXT("cement_bag"),FVector(46,70,18),1},
  {TEXT("trashbag"),FVector(53,46,57),1},{TEXT("plastic_crate_01"),FVector(30,41,26),1},
  {TEXT("industrial_pastic_container"),FVector(46,63,42),1},{TEXT("propane_tank"),FVector(34,34,55),1},
  {TEXT("old_tyre"),FVector(16,60,60),1},{TEXT("metal_tool_chest"),FVector(41,69,65),1},
 };
 const int32 N=2+Seed%3;
 double A=-60-(Seed%5)*20;
 for(int32 K=0;K<N;K++){
  const FBit& Bit=Kit[(Seed*7+K*5)%UE_ARRAY_COUNT(Kit)];
  const double Depth=FMath::Min(Bit.Size.X,Bit.Size.Y);
  B.Prop(Bit.Id,TEXT("Clutter"),S.At(A,6+Depth/2,Bit.Size.Z/2),Bit.Size,S.Yaw+((Seed+K)%4)*7-10,Bit.Mode);
  // Stack a second box or bag on some.
  if(K==0&&Seed%2==0) B.Prop(TEXT("cardboard_box_01"),TEXT("Clutter"),S.At(A+4,6+Depth/2,Bit.Size.Z+17),FVector(39,52,34),S.Yaw+13,1);
  A+=FMath::Max(Bit.Size.X,Bit.Size.Y)+8+(Seed%3)*9;
 }
 // Litter a little further out.
 for(int32 K=0;K<1+Seed%3;K++)
  B.Prop(TEXT("can_rusted"),TEXT("Litter"),S.At(-140+K*95+(Seed%7)*11,60+(Seed*K%5)*14,7.5),FVector(12,12,15),Seed*37+K*61,1);
}

// Overhead services along a wall: a braced rectangular air duct under the ceiling, two steel
// pipes on clamps and a cable run, like the ducts and conduit in a real plant room.
void Services(FBuilder& B,const FZSPoly& P,int32 I,bool bOuterWall,double Len,bool Duct){
 using namespace ZSStillpointLayout;
 if(Len<400) return;
 const int32 N=FMath::Max(1,int32(Len/120));
 const double Step=(Len-60)/N;
 for(int32 K=0;K<N;K++){
  const FWallSpot S=SpotOn(P,I,bOuterWall,30+Step*(K+.5));
  if(Duct){
   B.Prop(TEXT("duct_straight"),TEXT("Duct"),S.At(0,170,WallHeight-48),FVector(66,Step+.5,51),S.Yaw,0);
   if(K%2==0) B.Prop(TEXT("duct_brace"),TEXT("DuctBrace"),S.At(0,170,WallHeight-76),FVector(69,4,5),S.Yaw,0);
   if(K%5==2) B.Prop(TEXT("duct_vent"),TEXT("DuctVent"),S.At(0,170,WallHeight-74),FVector(55,42,6),S.Yaw,0);
  }
  for(int32 Row=0;Row<2;Row++)
   if(Duct) B.Prop(TEXT("pipe_metal"),TEXT("Pipe"),S.At(0,18+Row*14,438+Row*16),FVector(10,Step+.5,10),S.Yaw,0);
  if(Duct&&K%3==1&&B.PipeClamp)
   B.Shape(B.PipeClamp,TEXT("PipeClamp"),S.At(0,10,438),FVector(100,100,100),FRotator(0,S.Yaw,0),0x50555a,false);
  B.Prop(TEXT("cable_run"),TEXT("Cable"),S.At(0,3,262),FVector(4,Step+.5,3),S.Yaw,0);
 }
}

void Dress(FBuilder& B){
 const bool Solid=CVarKitPropCollision.GetValueOnGameThread()!=0;
 TArray<FVector2D> Keep;
 for(const FPx& A:Alarms) Keep.Add(ToWorld(A));
 for(const FBreaker& K:Breakers) Keep.Add(ToWorld(K.At));
 for(const auto& Bar:Barriers) for(const FPx& E:Bar) Keep.Add(ToWorld(E));
 Keep.Add(ToWorld(SpawnAttack)); Keep.Add(ToWorld(SpawnDefend));
 Keep.Add(ToWorld({125,730})); Keep.Add(ToWorld({1022,265}));  // vault doors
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
     default: Clutter(B,S,WI*17+I*5+int32(T)/13); break;
    }
    // Between the big pieces, a small pile now and then.
    const FWallSpot Gap=SpotOn(P,I,WI==0,T+360);
    if(T+360<Len-200 && Clear(Gap.Face) && (H+I)%2==0) Clutter(B,Gap,WI*29+I*11+H);
    Spots++;
   }
  }
 }
 // Overhead ducts on the outer wall, pipes and cable on every wall.
 for(int32 WI=0;WI<=5;WI++){
  const FZSPoly& P=Walls[WI];
  for(int32 I=0;I<P.N;I++)
   Services(B,P,I,WI==0,(ToWorld(P.P[(I+1)%P.N])-ToWorld(P.P[I])).Size(),WI==0);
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

void ZSArena::Build(UWorld* W, TArray<TObjectPtr<AZSSentinel>>& OutSentinels, TArray<TObjectPtr<AZSSentinel>>* OutAllies){
 using namespace ZSStillpointLayout; using namespace ZSStillpoint;
 FBuilder B;
 B.W=W;
 B.LoadArchitecture();
 B.Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
 B.Cylinder=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
 B.Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 B.LoadBevel();
 Nav();  // build the navigation grid now rather than on the first bot's first step

 // Floor and ceiling slabs over the whole map, and riveted steel ceiling beams. With the
 // imported kit uses a continuous slab with inset maintenance covers.
 ZSKit::Rescan();
 FVector2D Lo=ToWorld({30,870}), Hi=ToWorld({1100,30});
 FVector Mid((Lo.X+Hi.X)/2,(Lo.Y+Hi.Y)/2,0), Span(Hi.X-Lo.X,Hi.Y-Lo.Y,0);
 auto* Slab=B.KBox(TEXT("Floor"),FVector(Mid.X,Mid.Y,-25),FVector(Span.X,Span.Y,50),0,EZSKit::Concrete);
 if(auto* Base=ZSKit::Get(EZSKit::Concrete)){
  auto* Finish=UMaterialInstanceDynamic::Create(Base,Slab);
  Finish->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.57f,.61f,.60f));
  Finish->SetScalarParameterValue(TEXT("TileSize"),445.f);
  Finish->SetScalarParameterValue(TEXT("NormalStrength"),.72f);
  Slab->GetStaticMeshComponent()->SetMaterial(0,Finish);
 }
 // Flush pump service hatches. All details sit below the site paint and are non-solid.
 for(FPx Hatch:{FPx{332,242},FPx{392,167},FPx{790,754},FPx{858,711},FPx{450,473},FPx{123,621}}){
  const FVector2D P=ToWorld(Hatch);
  auto Disc=[&](double Diameter,double Z,EZSKit Skin){
   B.KShape(B.Cylinder,TEXT("ServiceHatch"),FVector(P.X,P.Y,Z),FVector(Diameter,Diameter,.24),FRotator::ZeroRotator,Skin,false);
  };
  Disc(156,.12,EZSKit::SteelGrey);
  Disc(143,.26,EZSKit::Copper);
  Disc(137,.4,EZSKit::SteelBlue);
  Disc(120,.54,EZSKit::SteelGrey);
  for(int N=0;N<12;N++){
   const double Angle=N*PI/6;
   const FVector At(P.X+65*FMath::Cos(Angle),P.Y+65*FMath::Sin(Angle),.67);
   B.KShape(B.Cylinder,TEXT("Stud"),At,FVector(4,4,.35),FRotator::ZeroRotator,EZSKit::Copper,false);
  }
  for(int Row=-4;Row<=4;Row++){
   B.KBox(TEXT("DrainSlot"),FVector(P.X+Row*10,P.Y,.75),FVector(4,94-Row*Row*2,.15),0,EZSKit::ConcreteDark,false);
  }
 }
 B.Skin(B.Box(TEXT("Ceiling"),FVector(Mid.X,Mid.Y,WallHeight+25),FVector(Span.X,Span.Y,50),0,Ceiling),EZSKit::ConcreteDark);
 if(!ZSKit::Available()){  // flat-colour fallback still needs drawn seams
  for(double X=Lo.X;X<=Hi.X;X+=200) B.Box(TEXT("FloorSeam"),FVector(X,Mid.Y,.6),FVector(3,Span.Y,1),0,FloorSeam,false);
  for(double Y=Lo.Y;Y<=Hi.Y;Y+=200) B.Box(TEXT("FloorSeam"),FVector(Mid.X,Y,.6),FVector(Span.X,3,1),0,FloorSeam,false);
 }
 for(double X=Lo.X+250;X<=Hi.X;X+=900) {
  // Steel I-beams (Tools/Bevel) carry the slab; plain boxes if the kit isn't imported.
  if(B.IBeam) B.KShape(B.IBeam,TEXT("Beam"),FVector(X,Mid.Y,WallHeight-22),FVector(Span.Y,140,150),FRotator(0,90,0),EZSKit::SteelGrey,false);
  else B.KBox(TEXT("Beam"),FVector(X,Mid.Y,WallHeight-22),FVector(35,Span.Y,45),0,EZSKit::SteelGrey,false);
 }
 // Lighter secondary joists between the main beams.
 if(B.IBeam) for(double Y=Lo.Y+300;Y<=Hi.Y;Y+=450)
  B.KShape(B.IBeam,TEXT("Joist"),FVector(Mid.X,Y,WallHeight-10),FVector(Span.X,80,65),FRotator::ZeroRotator,EZSKit::SteelGrey,false);
 // Keep the poured slab continuous below the painted objective markings.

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
  const EZSKit Steel[]={EZSKit::SteelBlue,EZSKit::SteelMint,EZSKit::SteelYellow};
  // Real crates (Poly Haven) when imported: an invisible box keeps the exact same collision.
  static const TCHAR* Wooden[]={TEXT("wooden_military_crate")};
  static const TCHAR* Military[]={TEXT("old_military_crate"),TEXT("wooden_military_crate")};
  // Rounded filtration drums replace alternate small crate stacks. The visible
  // hull and collision use the same cylinder so peeks at the edge stay readable.
  if(Long<=405 && CoverIndex%2==0){
   const double Diam=FMath::Min(Size.X,Size.Y);
   const int Drums=FMath::Max(1,FMath::RoundToInt(Long/Diam));
   for(int N=0;N<Drums;N++){
    const double Along=(N+.5)*Long/Drums-Long*.5;
    const FVector Axis=Size.X>Size.Y?FVector(Along,0,0):FVector(0,Along,0);
    const FVector Foot=FVector(C.X,C.Y,0)+Axis;
    auto Drum=[&](double Z,double DiameterCm,double Height,EZSKit Skin,bool Solid=false){
     B.KShape(B.Cylinder,TEXT("FilterDrum"),Foot+FVector(0,0,Z),FVector(DiameterCm,DiameterCm,Height),FRotator::ZeroRotator,Skin,Solid);
    };
    const double DiameterCm=FMath::Min(Diam,Long/Drums);
    Drum(Size.Z*.5,DiameterCm,Size.Z,CoverIndex%4?EZSKit::SteelMint:EZSKit::SteelBlue,true);
    Drum(7,DiameterCm+4,14,EZSKit::SteelGrey);
    Drum(Size.Z-19,DiameterCm+2,5,EZSKit::SteelYellow);
    Drum(Size.Z-5,DiameterCm+4,9,EZSKit::SteelGrey);
    Drum(Size.Z+.6,DiameterCm*.88,1,EZSKit::Copper);
    Drum(Size.Z+1.4,DiameterCm*.80,1,EZSKit::ConcreteDark);
   }
  }else if(Long<=405&&B.CrateStack(Long<=320?Wooden:Military,Long<=320?1:2,FVector(C.X,C.Y,Size.Z/2),Size,CoverIndex)){
   B.Blocker(TEXT("Cover"),FVector(C.X,C.Y,Size.Z/2),Size,0);
  }else if(Long<=320){
   B.KBox(TEXT("Cover"),FVector(C.X,C.Y,Size.Z/2),Size,0,EZSKit::Wood);
   for(int32 K=0;K<4;K++){
    FVector Corner(C.X+(K&1?1:-1)*(Size.X/2-4),C.Y+(K&2?1:-1)*(Size.Y/2-4),Size.Z/2);
    B.KBox(TEXT("CoverCorner"),Corner,FVector(12,12,Size.Z+2),0,EZSKit::SteelGrey,false);
   }
   B.KBox(TEXT("CoverStrap"),FVector(C.X,C.Y,Size.Z*.5),FVector(Size.X+3,Size.Y+3,10),0,EZSKit::SteelGrey,false);
  }else if(Long<=405){
   B.KBox(TEXT("Cover"),FVector(C.X,C.Y,Size.Z/2),Size,0,Steel[CoverIndex%3]);
   B.KBox(TEXT("CoverLid"),FVector(C.X,C.Y,Size.Z+2),FVector(Size.X+6,Size.Y+6,6),0,EZSKit::SteelGrey,false);
   B.KBox(TEXT("CoverBand"),FVector(C.X,C.Y,10),FVector(Size.X+4,Size.Y+4,20),0,EZSKit::Hazard,false);
  }else{
   // Rounded parapet with a continuous coping and recessed expansion joints.
   const FVector Center(C.X,C.Y,Size.Z/2);
   B.Blocker(TEXT("Cover"),Center,Size,0);
   auto Course=[&](double Z,double H,double Inset,EZSKit Finish){
    const double X=Size.X-2*Inset,Y=Size.Y-2*Inset;
    const double R=FMath::Min(46.,FMath::Min(X,Y)*.31);
    const FVector Base(C.X,C.Y,Z);
    B.KBox(TEXT("Parapet"),Base,FVector(X-2*R,Y,H),0,Finish,false);
    for(int End:{-1,1}){
     B.KBox(TEXT("Return"),Base+FVector(End*(X-R)*.5,0,0),FVector(R,Y-2*R,H),0,Finish,false);
     for(int Side:{-1,1})
      B.KShape(B.Cylinder,TEXT("Radius"),Base+FVector(End*(X*.5-R),Side*(Y*.5-R),0),FVector(2*R,2*R,H-.2),FRotator::ZeroRotator,Finish,false);
    }
   };
   Course(6,12,1,EZSKit::SteelGrey);
   Course(12+(Size.Z-34)*.5,Size.Z-34,0,CoverIndex%3?EZSKit::Concrete:EZSKit::SteelMint);
   Course(Size.Z-19,6,.8,EZSKit::Copper);
   Course(Size.Z-13,6,2,EZSKit::SteelGrey);
   Course(Size.Z-6,8,0,EZSKit::SteelMint);
   Course(Size.Z-1,2,2,EZSKit::SteelGrey);
  }
  CoverIndex++;
 }

 // Shelter dressing: a round vault door on the back wall of each spawn room, and lockers,
 // consoles, barrels and supply shelves along the walls.
 {
  FWallSpot Atk; Atk.Face=ToWorld({125,730}); Atk.Out=FVector2D(1,0); Atk.Along=FVector2D(0,1); Atk.Yaw=0;
  Atk.Face+=Atk.Out*(WallThick/2);
  VaultDoor(B,Atk,EZSKit::SteelYellow);
  FWallSpot Def; Def.Face=ToWorld({1022,265}); Def.Out=FVector2D(-1,0); Def.Along=FVector2D(0,-1); Def.Yaw=180;
  Def.Face+=Def.Out*(WallThick/2);
  VaultDoor(B,Def,EZSKit::SteelBlue);
 }
 Dress(B);

 // Sites: orange boundary, big letters, and hidden markers for the objective rules.
 for(const FZSPoly& Site:{FZSPoly{SiteB,Count(SiteB),true},FZSPoly{SiteA,Count(SiteA),true}})
  for(int32 I=0;I<Site.N;I++) B.Stroke(Site.P[I],Site.P[(I+1)%Site.N],12,SitePaint);
 // Wayfinding painted above the kick panels on the two long perimeter walls.
 auto Wayfinding=[&](FPx Wall,float Facing,const TCHAR* Code,const TCHAR* District,FColor Ink){
  const FVector2D C=ToWorld(Wall);
  const FRotator Rot(0,Facing>0?0:180,0);
  auto Line=[&](double Z,float H,const TCHAR* Label){
   auto* Host=W->SpawnActor<AActor>();
   auto* T=NewObject<UTextRenderComponent>(Host);
   Host->SetRootComponent(T);
   Host->AddInstanceComponent(T);
   T->SetWorldLocationAndRotation(FVector(C.X+Facing*(WallThick*.5+1.5),C.Y,Z),Rot);
   T->SetHorizontalAlignment(EHTA_Center);
   T->SetVerticalAlignment(EVRTA_TextCenter);
   T->SetWorldSize(H);
   T->SetTextRenderColor(Ink);
   T->SetText(FText::FromString(Label));
   T->SetCastShadow(false);
   T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
   T->RegisterComponent();
  };
  Line(252,146,Code);
  Line(158,33,District);
 };
 Wayfinding({315,45},-1,TEXT("B"),TEXT("PUMP HALL   /   02"),FColor(38,93,99));
 Wayfinding({802,850},1,TEXT("A"),TEXT("TURBINE   /   01"),FColor(178,74,30));
 Glyph(B,LetterB,'B',19,86,BPaint);
 Glyph(B,LetterA,'A',19,86,SitePaint);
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
  B.Skin(B.Box(TEXT("SpawnPad"),FVector(C.X,C.Y,.8),FVector(1000,1000,1.2),0,SpawnPad,false),EZSKit::ConcreteDark);
  Glyph(B,{Pads[I].X-14,Pads[I].Y},'0',14,40,SpawnPaint);
  Glyph(B,{Pads[I].X+14,Pads[I].Y},I?'2':'1',14,40,SpawnPaint);
 }
 auto* Glass=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Kit/Architecture/M_SpawnField.M_SpawnField"),nullptr,LOAD_NoWarn|LOAD_Quiet);
 auto* Post=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/Kit/Architecture/SM_FieldPost.SM_FieldPost"),nullptr,LOAD_NoWarn|LOAD_Quiet);
 auto* Plane=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane"));
 for(const auto& Bar:Barriers){
  const FVector2D From=ToWorld(Bar[0]),To=ToWorld(Bar[1]),Midpoint=(From+To)*.5;
  const FVector2D Axis=(To-From).GetSafeNormal();
  const double Width=(To-From).Size();
  const double FaceYaw=FMath::RadiansToDegrees(FMath::Atan2(Axis.Y,Axis.X));
  if(Glass && Plane){
   auto* Sheet=B.Shape(Plane,TEXT("SpawnBarrier"),FVector(Midpoint,153),FVector(Width,300,100),FRotator(0,FaceYaw,90),Barrier,false);
   Sheet->GetStaticMeshComponent()->SetMaterial(0,Glass);
   Sheet->Tags.Add(TEXT("ZS.NoInstance"));
  }
  // Leave the center free of bars. The sill, header and ticks vanish with the field.
  for(int32 Z:{4,302}) B.Run(TEXT("SpawnBarrier"),Bar[0],Bar[1],Z,3,4,0x5de8ff,false);
  for(double Dist=45;Dist<Width-30;Dist+=48){
   const FVector2D Mark=From+Axis*Dist;
   B.Box(TEXT("SpawnBarrier"),FVector(Mark,20),FVector(24,4,3),FaceYaw,0x96f6ff,false);
  }
  for(const FPx& End:Bar){
   const FVector2D Center=ToWorld(End);
   auto* Core=B.Box(TEXT("BarrierPost"),FVector(Center,160),FVector(25,25,320),0,CrateBand);
   if(B.Detail(Post,TEXT("FieldPost"),FVector(Center,0),FaceYaw)){
    Core->Tags.Add(TEXT("ZS.NoInstance"));
    Core->GetStaticMeshComponent()->SetHiddenInGame(true);
    Core->GetStaticMeshComponent()->SetCastShadow(false);
   }
   const FVector2D Inward=(Midpoint-Center).GetSafeNormal();
   B.Box(TEXT("SpawnBarrier"),FVector(Center+Inward*17,153),FVector(3,5,300),FaceYaw,0x5de8ff,false);
   for(double Height:{78.,214.}){
    for(double Sign:{-1.,1.}){
     const double Pitch=Sign*(FVector2D::DotProduct(Inward,Axis)>0?34:-34);
     B.Shape(B.Cube,TEXT("SpawnBarrier"),FVector(Center+Inward*36,Height+Sign*7),FVector(26,4,3),FRotator(Pitch,FaceYaw,0),Barrier,false);
    }
   }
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
  if(!B.Detail(B.Frame,TEXT("LinearFrame"),FVector(C.X,C.Y,WallHeight-8),0) &&
     !B.Prop(TEXT("mounted_fluorescent_lights"),TEXT("LightFixture"),FVector(C.X,C.Y,WallHeight-6),FVector(44,200,10),0,2))
   B.KBox(TEXT("LightHousing"),FVector(C.X,C.Y,WallHeight-6),FVector(44,200,10),0,EZSKit::SteelGrey,false);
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
  auto* BreakerBox=B.KBox(TEXT("Breaker"),FVector(C.X,C.Y,150),FVector(20,90,120),Yaw,EZSKit::SteelGrey);
  FVector2D LampAt=C+Face*12;
  auto* Lamp=B.Box(TEXT("BreakerLamp"),FVector(LampAt.X,LampAt.Y,195),FVector(6,20,12),Yaw,0x30ff60,false);
  BreakerBox->Tags.Add(TEXT("ZS.NoInstance")); Lamp->Tags.Add(TEXT("ZS.NoInstance"));
  {  // a fire extinguisher on the floor beside each breaker panel
   const FVector2D Side(-Face.Y,Face.X), Ex=C+Face*22+Side*70;
   B.Prop(TEXT("korean_fire_extinguisher_01"),TEXT("Extinguisher"),FVector(Ex.X,Ex.Y,33),FVector(28,37,66),Yaw,1);
  }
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
 // Teammates: the same body with a teal visor. AZSMode::PlaceForMode puts them beside the player.
 if(OutAllies) for(int32 I=0;I<AllyCount;I++){
  auto* Bot=B.Box<AZSSentinel>(TEXT("Ally"),FVector(0,0,85),FVector(55,75,170),0,0x2a8f84);
  Bot->Index=SentinelCount+I;
  Bot->bAlly=true;
  OutAllies->Add(Bot);
  auto* V=B.Box(TEXT("Visor"),FVector(-28,0,148),FVector(8,65,22),0,0x35f2d2,false);
  V->AttachToActor(Bot,FAttachmentTransformRules::KeepWorldTransform);
  if(!Bot->HasActorBegunPlay()) Bot->DispatchBeginPlay();
 }
 // Fill light, fixture tones, haze and camera look live in ZSRender (rendering thread's file).
 ZSRender::SetupEnvironment(W);
 // Merge the hundreds of repeated pieces into instanced meshes. Keep this last.
 ZSInstancer::Consolidate(W);
}
