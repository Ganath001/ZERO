#include "ZSArena.h"
#include "ZSLights.h"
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
  T* A=W->SpawnActor<T>(Centre,Rot);
  auto* C=A->GetStaticMeshComponent();
  C->SetMobility(EComponentMobility::Movable);
  C->SetStaticMesh(Mesh);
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

 // A pipe along a run, Offset cm to the right of A->B, centre Height cm above the floor.
 void Pipe(FPx PA,FPx PB,double Height,double Offset,double Diameter,uint32 Tint){
  FVector2D A=ToWorld(PA), B=ToWorld(PB), D=B-A;
  double Len=D.Size();
  if(Len<200) return;
  FVector2D Dir=D/Len, Right(-Dir.Y,Dir.X), Mid=(A+B)/2+Right*Offset;
  double Yaw=FMath::RadiansToDegrees(FMath::Atan2(D.Y,D.X));
  // The cylinder's long axis is its local Z; pitching it 90 degrees lays it along X.
  Shape(Cylinder,TEXT("Pipe"),FVector(Mid.X,Mid.Y,Height),FVector(Diameter,Diameter,Len-160),FRotator(90,Yaw,0),Tint,false);
  for(double T=120;T<Len-120;T+=300){  // clamps
   FVector2D C=A+Dir*T+Right*Offset;
   Box(TEXT("PipeClamp"),FVector(C.X,C.Y,Height),FVector(8,Diameter+8,Diameter+8),Yaw,Panel,false);
  }
 }

 // A wall along a polyline: concrete face with a darker lower band, panel seams every 3 m,
 // a kick strip, a trim line under the ceiling, and a pillar at each corner.
 void WallLine(const FZSLayoutPolygon& P){
  int32 Segs=P.Closed?P.N:P.N-1;
  for(int32 I=0;I<Segs;I++){
   FPx A=P.P[I], B=P.P[(I+1)%P.N];
   uint32 Tint=Concrete+((I*37)%5)*0x010101-0x020202;  // slight panel-to-panel variation
   Run(TEXT("Wall"),A,B,0,WallHeight,WallThick,Tint,true,WallThick);
   Run(TEXT("WallLow"),A,B,0,120,WallThick+4,ConcreteLow,false,WallThick-30);
   Run(TEXT("Kick"),A,B,0,18,WallThick+10,Trim,false,WallThick-30);
   Run(TEXT("Cornice"),A,B,WallHeight-35,10,WallThick+8,Trim,false,WallThick-30);
   FVector2D WA=ToWorld(A), WB=ToWorld(B);
   double Len=(WB-WA).Size();
   for(double T=300;T<Len-150;T+=300){
    FPx S={float(A.X+(B.X-A.X)*T/Len),float(A.Y+(B.Y-A.Y)*T/Len)};
    Run(TEXT("PanelSeam"),S,{S.X+(B.X-A.X)/float(Len)*.5f,S.Y+(B.Y-A.Y)/float(Len)*.5f},0,WallHeight,WallThick+5,Seam,false,4);
   }
  }
  for(int32 I=0;I<P.N;I++){
   FVector2D C=ToWorld(P.P[I]);
   Box(TEXT("Pillar"),FVector(C.X,C.Y,WallHeight/2),FVector(PillarSize,PillarSize,WallHeight),0,Pillar);
   Box(TEXT("PillarCap"),FVector(C.X,C.Y,WallHeight-40),FVector(PillarSize+16,PillarSize+16,20),0,Trim,false);
  }
 }

 // Pipes along the inside face of a closed polygon. Inside=true for the outer wall (the
 // room is inside the loop), false for rock masses (the room is outside the loop).
 void PipesAlong(const FZSLayoutPolygon& P,bool Inside,bool Two){
  for(int32 I=0;I<P.N;I++){
   FPx A=P.P[I], B=P.P[(I+1)%P.N];
   FVector2D D=ToWorld(B)-ToWorld(A); double Len=D.Size(); if(Len<1) continue;
   FVector2D Right=FVector2D(-D.Y,D.X)/Len;
   // Which side is the room? Test a pixel just to the right of the segment's middle.
   FVector2D Probe=(ToWorld(A)+ToWorld(B))/2+Right*150;
   FPx PP=ToPixel(FVector(Probe.X,Probe.Y,0));
   bool RightIsIn=FZSNav::InPoly(PP,P.P,P.N);
   double Side=(RightIsIn==Inside)?1:-1;
   Pipe(A,B,520,Side*(WallThick/2+20),22,PipeSteel);
   if(Two) Pipe(A,B,478,Side*(WallThick/2+16),14,PipeCopper);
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

 // A very dim, shadowless fill so nothing is pitch black, plus a thin dark haze that
 // catches the light cones (volumetric fog).
 auto* Fill=W->SpawnActor<ADirectionalLight>();
 auto* FL=CastChecked<UDirectionalLightComponent>(Fill->GetLightComponent());
 FL->SetMobility(EComponentMobility::Movable);
 Fill->SetActorRotation(FRotator(-70,30,0));
 FL->SetIntensity(.35f);
 FL->SetLightColor(FLinearColor(.7,.8,1));
 FL->SetCastShadows(false);
 FL->SetVolumetricScatteringIntensity(0);
 auto* Fog=W->SpawnActor<AExponentialHeightFog>()->GetComponent();
 Fog->SetMobility(EComponentMobility::Movable);
 Fog->SetFogDensity(.015f);
 Fog->SetFogHeightFalloff(.05f);
 Fog->SetFogInscatteringColor(FLinearColor(.02,.02,.025));
 Fog->SetVolumetricFog(true);
 Fog->SetVolumetricFogScatteringDistribution(.6f);
 Fog->SetVolumetricFogExtinctionScale(.5f);

 // Camera look: gentle bloom on the lights, vignette, ambient occlusion, a touch of grain
 // and slightly muted colour. Applies everywhere (unbound).
 auto* PP=W->SpawnActor<APostProcessVolume>();
 PP->bUnbound=true;
 FPostProcessSettings& S=PP->Settings;
 S.bOverride_BloomIntensity=true; S.BloomIntensity=.8f;
 S.bOverride_VignetteIntensity=true; S.VignetteIntensity=.55f;
 S.bOverride_AmbientOcclusionIntensity=true; S.AmbientOcclusionIntensity=.85f;
 S.bOverride_AmbientOcclusionRadius=true; S.AmbientOcclusionRadius=120;
 S.bOverride_FilmGrainIntensity=true; S.FilmGrainIntensity=.12f;
 S.bOverride_ColorSaturation=true; S.ColorSaturation=FVector4(.88,.9,.95,1);
 S.bOverride_ColorContrast=true; S.ColorContrast=FVector4(1.08,1.08,1.08,1);

 // Floor and ceiling slabs over the whole map, floor tile seams and ceiling beams.
 FVector2D Lo=ToWorld({30,870}), Hi=ToWorld({1100,30});
 FVector Mid((Lo.X+Hi.X)/2,(Lo.Y+Hi.Y)/2,0), Span(Hi.X-Lo.X,Hi.Y-Lo.Y,0);
 B.Box(TEXT("Floor"),FVector(Mid.X,Mid.Y,-25),FVector(Span.X,Span.Y,50),0,Floor);
 B.Box(TEXT("Ceiling"),FVector(Mid.X,Mid.Y,WallHeight+25),FVector(Span.X,Span.Y,50),0,Ceiling);
 for(double X=Lo.X;X<=Hi.X;X+=200) B.Box(TEXT("FloorSeam"),FVector(X,Mid.Y,.6),FVector(3,Span.Y,1),0,FloorSeam,false);
 for(double Y=Lo.Y;Y<=Hi.Y;Y+=200) B.Box(TEXT("FloorSeam"),FVector(Mid.X,Y,.6),FVector(Span.X,3,1),0,FloorSeam,false);
 for(double X=Lo.X+250;X<=Hi.X;X+=500) B.Box(TEXT("Beam"),FVector(X,Mid.Y,WallHeight-22),FVector(35,Span.Y,45),0,Beam,false);

 // Walls, and pipes running along the outer wall and the big rock faces.
 for(const FZSLayoutPolygon& P:Walls) B.WallLine(P);
 B.PipesAlong(Walls[0],true,true);
 B.PipesAlong(Walls[3],false,false);  // RockEast

 // Cover: concrete crates with a darker lid and a yellow hazard band.
 for(const FBlock& D:Blocks){
  FVector2D C=ToWorld({(D.L+D.R)/2,(D.T+D.B)/2});
  FVector Size((D.B-D.T)*PxToCm,(D.R-D.L)*PxToCm,D.H*100);
  B.Box(TEXT("Cover"),FVector(C.X,C.Y,Size.Z/2),Size,0,Crate);
  B.Box(TEXT("CoverLid"),FVector(C.X,C.Y,Size.Z+2),FVector(Size.X+6,Size.Y+6,6),0,CrateLid,false);
  B.Box(TEXT("CoverBand"),FVector(C.X,C.Y,Size.Z-18),FVector(Size.X+4,Size.Y+4,8),0,CrateBand,false);
 }

 // Sites: orange boundary, big letters, and hidden markers for the objective rules.
 for(const FZSLayoutPolygon& Site:{FZSLayoutPolygon{SiteB,Count(SiteB),true},FZSLayoutPolygon{SiteA,Count(SiteA),true}})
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
  B.Box(TEXT("SpawnPad"),FVector(C.X,C.Y,.8),FVector(1000,1000,1.2),0,SpawnPad,false);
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
  B.Box(TEXT("LightHousing"),FVector(C.X,C.Y,WallHeight-6),FVector(44,200,10),0,Panel,false);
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
  auto* BreakerBox=B.Box(TEXT("Breaker"),FVector(C.X,C.Y,150),FVector(20,90,120),Yaw,Panel);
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
}

