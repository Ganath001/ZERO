#include "ZSArena.h"
#include "ZSSentinel.h"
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
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

// ---------------------------------------------------------------------------------------
// Layout data. Every point is a pixel on docs/stillpoint-reference.png (1671 x 941; the map
// is the left 1120 pixels). Edit a number here and the wall moves the same way it would on
// the picture. Pixel "up" becomes +X in the game, pixel "right" becomes +Y.
// ---------------------------------------------------------------------------------------
namespace ZSStillpoint {
constexpr double PxToCm=9;                 // 1 pixel = 9 cm, so the map is about 94 x 73 m
const FVector2D MapCentre(560,470);         // this pixel becomes the world origin
constexpr double WallHeight=600;            // cm, floor to ceiling
constexpr double WallThick=100;             // cm
constexpr float LightCandela=160;           // brightness of each ceiling strip light
constexpr float LightRadius=1800;           // cm

// Outer wall of the whole facility, clockwise from the bottom-left corner of attacker spawn.
const TArray<FVector2D> Outer={{45,730},{45,385},{100,355},{100,310},{150,290},{150,160},{205,95},{205,45},{425,45},{555,125},{650,125},{860,290},{960,290},{960,265},{1085,265},{1085,690},{1010,750},{1000,800},{905,850},{700,850},{700,795},{375,795},{260,705},{205,705},{205,730}};

// Solid rock masses inside the facility, each walled in. These shape the lanes.
const TArray<FVector2D> RockBLink={{165,350},{235,280},{290,315},{360,330},{360,370},{330,440},{200,440},{165,405}};     // between B and mid
const TArray<FVector2D> RockBTop={{505,250},{540,225},{690,225},{780,300},{780,320},{700,365},{560,365},{505,330}};      // right of B
const TArray<FVector2D> RockEast={{665,465},{735,385},{880,385},{960,440},{1010,470},{1010,610},{970,650},{880,590},{760,590},{700,530},{665,505}}; // between mid, A and defenders
const TArray<FVector2D> RockSouthW={{265,560},{300,525},{415,520},{415,690},{305,690},{265,640}};                        // left of the chevron lane
const TArray<FVector2D> RockSouthE={{470,535},{640,535},{665,560},{665,630},{545,630},{510,660},{510,690},{470,690}};    // right of the chevron lane

// Short wall runs that are not closed loops: spawn room walls with their doorways, mid
// dividers, and the posts either side of the A main door.
const TArray<FVector2D> WallRuns[]={
 {{45,575},{85,575}},       // attacker spawn, left of the barrier
 {{175,575},{195,575},{195,605}},    // attacker spawn, right of the barrier, down to the side door
 {{195,685},{195,705}},    // attacker spawn, below the side door
 {{960,265},{960,335}},    // defender spawn, above the side door
 {{960,425},{960,450},{985,450}},    // defender spawn, below the side door, to the barrier
 {{1065,450},{1085,450}}, // defender spawn, right of the barrier
 {{355,385},{355,500}},    // mid divider
 {{430,315},{430,385}},    // B link divider
 {{690,680},{690,710}},    // A main door, north post
 {{690,770},{690,800}},    // A main door, south post
};

// Cover and solid blocks: left, top, right, bottom pixel, then height in metres.
struct FBlockDef {double L,T,R,B,H;};
const TArray<FBlockDef> Blocks={
 {405,705,575,800,3.2},  // the big wall block in the south corridor
 // B site
 {320,120,380,145,1.1},{405,120,440,145,1.6},{260,180,315,205,1.1},{420,200,470,225,1.1},
 {262,235,285,260,1.6},{280,258,302,282,1.0},{350,258,412,282,1.1},{185,235,230,270,1.3},
 // mid and lanes
 {420,420,490,445,1.1},{555,420,625,445,1.1},{485,480,555,505,1.1},{555,555,625,575,1.0},
 {60,430,110,455,1.0},{600,665,655,690,1.0},
 // A site
 {775,640,835,665,1.1},{880,655,920,690,1.6},{720,715,775,740,1.1},{785,790,845,815,1.1},
 {880,745,940,770,1.1},{730,785,770,820,1.6},{635,775,665,805,1.3},{820,690,845,715,1.0},
};

// Orange site boundaries painted on the floor.
const TArray<FVector2D> SiteB={{240,105},{285,70},{440,70},{490,120},{490,260},{440,305},{285,305},{240,260}};
const TArray<FVector2D> SiteA={{710,680},{745,625},{900,625},{955,680},{955,800},{900,850},{745,850},{710,800}};
const FVector2D LetterB(368,195), LetterA(825,725);

// Spawn barriers (blue light curtains) and spawn rooms.
const TArray<FVector2D> Barriers[]={{{85,575},{175,575}},{{985,450},{1065,450}}};
const FVector2D SpawnAttack(128,660), SpawnDefend(1022,355);

// White ceiling lights and red alarm lamps.
const TArray<FVector2D> Lights={{128,650},{1022,350},{130,520},{75,420},{130,320},{200,130},{320,70},{440,250},{360,200},{560,170},{700,210},{810,280},{920,315},{1040,520},{1045,650},{950,760},{780,700},{800,820},{620,520},{520,450},{420,350},{440,600},{230,620},{320,750},{580,740},{685,600},{260,480},{470,390}};
const TArray<FVector2D> Alarms={{300,60},{475,70},{590,155},{800,245},{370,385},{330,520},{580,640},{905,650},{100,385},{1080,500}};

// Sentinel start spots.
const TArray<FVector2D> SentinelSpots={{1000,350},{1045,385},{850,700},{760,670},{330,220}};

// Colours, 0xRRGGBB.
constexpr uint32 Concrete=0x8a8681, Pillar=0x6f6c68, Floor=0xb5b0a8, Ceiling=0x2e2c2a, Trim=0x3b3a38,
 Crate=0x7b7771, CrateBand=0xe0a020, SitePaint=0xff6a10, BPaint=0x3d5566, Barrier=0x3aa0ff,
 Fixture=0xf4f4f0, Alarm=0xff2020, SpawnPad=0x2b2b2d;

FVector2D ToWorld(const FVector2D& Px){
 return FVector2D(-(Px.Y-MapCentre.Y)*PxToCm,(Px.X-MapCentre.X)*PxToCm);
}

struct FBuilder {
 UWorld* W=nullptr;
 UStaticMesh* Cube=nullptr;
 UMaterialInterface* Mat=nullptr;
 TMap<uint32,UMaterialInstanceDynamic*> Palette;

 // Spawns a coloured cube. Centre and sizes are in cm, world space. Yaw in degrees.
 template<class T=AStaticMeshActor>
 T* Box(const TCHAR* Label,const FVector& Centre,const FVector& Size,double Yaw,uint32 Tint,bool Solid=true){
  T* A=W->SpawnActor<T>(Centre,FRotator(0,Yaw,0));
  auto* C=A->GetStaticMeshComponent();
  C->SetMobility(EComponentMobility::Movable);
  C->SetStaticMesh(Cube);
  A->SetActorScale3D(Size/100);
  C->SetCollisionProfileName(Solid?TEXT("BlockAll"):TEXT("NoCollision"));
  if(!Solid) C->SetCastShadow(false);
  if(Mat){
   auto*& M=Palette.FindOrAdd(Tint);
   if(!M){
    M=UMaterialInstanceDynamic::Create(Mat,W);
    M->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(FColor(Tint>>16,Tint>>8,Tint,255)));
   }
   C->SetMaterial(0,M);
  }
  A->Tags.Add(FName(Label));
#if WITH_EDITOR
  A->SetActorLabel(Label);
#endif
  return A;
 }

 // A box stretched between two image pixels. Bottom and Height in cm; Width across the run.
 AStaticMeshActor* Run(const TCHAR* Label,FVector2D PA,FVector2D PB,double Bottom,double Height,double Width,uint32 Tint,bool Solid,double Overhang=0){
  FVector2D A=ToWorld(PA), B=ToWorld(PB), D=B-A;
  double Len=D.Size();
  if(Len<1) return nullptr;
  FVector2D Mid=(A+B)/2;
  double Yaw=FMath::RadiansToDegrees(FMath::Atan2(D.Y,D.X));
  return Box(Label,FVector(Mid.X,Mid.Y,Bottom+Height/2),FVector(Len+Overhang,Width,Height),Yaw,Tint,Solid);
 }

 // A wall along a list of pixels: concrete face, a dark kick strip, and a pillar at each corner.
 void Walls(const TArray<FVector2D>& P,bool Closed){
  int32 N=P.Num(), Segs=Closed?N:N-1;
  for(int32 I=0;I<Segs;I++){
   const FVector2D& A=P[I]; const FVector2D& B=P[(I+1)%N];
   Run(TEXT("Wall"),A,B,0,WallHeight,WallThick,Concrete,true,WallThick);
   Run(TEXT("Kick"),A,B,0,30,WallThick+12,Trim,false,WallThick);
  }
  for(int32 I=0;I<N;I++){
   FVector2D C=ToWorld(P[I]);
   Box(TEXT("Pillar"),FVector(C.X,C.Y,WallHeight/2),FVector(WallThick+50,WallThick+50,WallHeight),0,Pillar);
  }
 }

 // A painted line on the floor between two pixels.
 void Paint(FVector2D A,FVector2D B,double Width,uint32 Tint){
  Run(TEXT("Paint"),A,B,0,1.2,Width,Tint,false,Width);
 }

 void CeilingLight(const FVector2D& Px,bool Shadows){
  FVector2D C=ToWorld(Px);
  Box(TEXT("LightStrip"),FVector(C.X,C.Y,WallHeight-8),FVector(30,180,10),0,Fixture,false);
  auto* PL=W->SpawnActor<APointLight>(FVector(C.X,C.Y,WallHeight-40),FRotator::ZeroRotator);
  auto* L=CastChecked<UPointLightComponent>(PL->GetLightComponent());
  L->SetMobility(EComponentMobility::Movable);
  L->SetIntensityUnits(ELightUnits::Candelas);
  L->SetIntensity(LightCandela);
  L->SetAttenuationRadius(LightRadius);
  L->SetLightColor(FLinearColor(1,.96,.9));
  L->SetCastShadows(Shadows);
  PL->Tags.Add(TEXT("CeilingLight"));
 }

 void AlarmLamp(const FVector2D& Px){
  FVector2D C=ToWorld(Px);
  Box(TEXT("AlarmLamp"),FVector(C.X,C.Y,320),FVector(40,40,40),0,Alarm,false);
  auto* PL=W->SpawnActor<APointLight>(FVector(C.X,C.Y,320),FRotator::ZeroRotator);
  auto* L=CastChecked<UPointLightComponent>(PL->GetLightComponent());
  L->SetMobility(EComponentMobility::Movable);
  L->SetIntensityUnits(ELightUnits::Candelas);
  L->SetIntensity(25);
  L->SetAttenuationRadius(600);
  L->SetLightColor(FLinearColor(1,.08,.05));
  L->SetCastShadows(false);
  PL->Tags.Add(TEXT("AlarmLight"));
 }
};

// Big site letters painted on the floor, drawn as strokes in pixel space.
void PaintLetter(FBuilder& B,const FVector2D& C,bool IsA){
 auto S=[&](double X1,double Y1,double X2,double Y2){B.Paint(C+FVector2D(X1,Y1),C+FVector2D(X2,Y2),110,IsA?SitePaint:BPaint);};
 if(IsA){
  S(-30,40,0,-40); S(0,-40,30,40); S(-16,12,16,12);
 }else{
  S(-25,-40,-25,40); S(-25,-40,15,-40); S(-25,0,15,0); S(-25,40,15,40);
  S(22,-33,22,-7); S(22,7,22,33);
 }
}
}
using namespace ZSStillpoint;

FVector ZSArena::SentinelStart(int32 Index){
 FVector2D C=ToWorld(SentinelSpots[FMath::Clamp(Index,0,SentinelSpots.Num()-1)]);
 return FVector(C.X,C.Y,86);  // 1 cm above the floor, so the sliding sweep doesn't snag
}

void ZSArena::Build(UWorld* W, TArray<TObjectPtr<AZSSentinel>>& OutSentinels){
 FBuilder B;
 B.W=W;
 B.Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
 B.Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

 // A very dim, shadowless fill so nothing is pitch black, plus a thin dark haze.
 auto* Fill=W->SpawnActor<ADirectionalLight>();
 auto* FL=CastChecked<UDirectionalLightComponent>(Fill->GetLightComponent());
 FL->SetMobility(EComponentMobility::Movable);
 Fill->SetActorRotation(FRotator(-70,30,0));
 FL->SetIntensity(.35f);
 FL->SetLightColor(FLinearColor(.7,.8,1));
 FL->SetCastShadows(false);
 auto* Fog=W->SpawnActor<AExponentialHeightFog>()->GetComponent();
 Fog->SetMobility(EComponentMobility::Movable);
 Fog->SetFogDensity(.01f);
 Fog->SetFogInscatteringColor(FLinearColor(.02,.02,.025));

 // Floor and ceiling slabs over the whole map, with floor tile seams.
 FVector2D Lo=ToWorld({30,870}), Hi=ToWorld({1100,30});
 FVector Mid((Lo.X+Hi.X)/2,(Lo.Y+Hi.Y)/2,0), Span(Hi.X-Lo.X,Hi.Y-Lo.Y,0);
 B.Box(TEXT("Floor"),FVector(Mid.X,Mid.Y,-25),FVector(Span.X,Span.Y,50),0,Floor);
 B.Box(TEXT("Ceiling"),FVector(Mid.X,Mid.Y,WallHeight+25),FVector(Span.X,Span.Y,50),0,Ceiling);
 for(double X=Lo.X;X<=Hi.X;X+=400) B.Box(TEXT("Seam"),FVector(X,Mid.Y,.6),FVector(3,Span.Y,1),0,0x8f8a83,false);
 for(double Y=Lo.Y;Y<=Hi.Y;Y+=400) B.Box(TEXT("Seam"),FVector(Mid.X,Y,.6),FVector(Span.X,3,1),0,0x8f8a83,false);

 // Walls.
 B.Walls(Outer,true);
 B.Walls(RockBLink,true); B.Walls(RockBTop,true); B.Walls(RockEast,true);
 B.Walls(RockSouthW,true); B.Walls(RockSouthE,true);
 for(const auto& R:WallRuns) B.Walls(R,false);

 // Cover: concrete crates with a yellow hazard band; tall ones read as stacked boxes.
 for(const FBlockDef& D:Blocks){
  FVector2D C=ToWorld({(D.L+D.R)/2,(D.T+D.B)/2});
  FVector Size((D.B-D.T)*PxToCm,(D.R-D.L)*PxToCm,D.H*100);
  B.Box(TEXT("Cover"),FVector(C.X,C.Y,Size.Z/2),Size,0,Crate);
  B.Box(TEXT("CoverBand"),FVector(C.X,C.Y,Size.Z-12),Size+FVector(4,4,-Size.Z+8),0,CrateBand,false);
 }

 // Sites: orange boundary and big letters.
 for(const TArray<FVector2D>* Site:{&SiteB,&SiteA})
  for(int32 I=0;I<Site->Num();I++) B.Paint((*Site)[I],(*Site)[(I+1)%Site->Num()],12,SitePaint);
 PaintLetter(B,LetterB,false);
 PaintLetter(B,LetterA,true);

 // Spawn rooms: dark floor pads, and the blue barrier curtains (visual only for now).
 for(const FVector2D& S:{SpawnAttack,SpawnDefend}){
  FVector2D C=ToWorld(S);
  B.Box(TEXT("SpawnPad"),FVector(C.X,C.Y,.8),FVector(1000,1000,1.2),0,SpawnPad,false);
 }
 for(const auto& Bar:Barriers){
  // A see-through grid of thin blue bars, posts at both ends.
  for(int32 H=0;H<=6;H++) B.Run(TEXT("SpawnBarrier"),Bar[0],Bar[1],H*50,4,6,Barrier,false);
  int32 Cols=FMath::Max(1,FMath::RoundToInt((Bar[1]-Bar[0]).Size()*PxToCm/100));
  for(int32 I=0;I<=Cols;I++){
   FVector2D C=ToWorld(Bar[0]+(Bar[1]-Bar[0])*(double(I)/Cols));
   B.Box(TEXT("SpawnBarrier"),FVector(C.X,C.Y,150),FVector(4,4,300),0,Barrier,false);
  }
  for(const FVector2D& End:Bar){
   FVector2D C=ToWorld(End);
   B.Box(TEXT("BarrierPost"),FVector(C.X,C.Y,160),FVector(25,25,320),0,CrateBand);
  }
 }

 // Lights. Only the two spawn lights cast shadows, to keep the cost down.
 for(int32 I=0;I<Lights.Num();I++) B.CeilingLight(Lights[I],I<2);
 for(const FVector2D& A:Alarms) B.AlarmLamp(A);

 // Sentinels. AZSMode::ResetRound moves them to their start spots.
 for(int32 I=0;I<SentinelCount;I++){
  auto* Bot=B.Box<AZSSentinel>(TEXT("Sentinel"),FVector(0,0,85),FVector(55,75,170),0,0xca3345);
  Bot->Index=I;
  OutSentinels.Add(Bot);
  auto* V=B.Box(TEXT("Visor"),FVector(-28,0,148),FVector(8,65,22),0,0xffbf37,false);
  V->AttachToActor(Bot,FAttachmentTransformRules::KeepWorldTransform);
 }
}
