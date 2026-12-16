#include "ZSVfx.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/DecalComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/Texture.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "HAL/IConsoleManager.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"

namespace {
TAutoConsoleVariable<int32> CVarVfx(TEXT("zs.vfx.Enabled"),1,TEXT("1 shows bullet impacts, muzzle flashes, casings, tracers and grenade effects. 0 turns them off (smoke still blocks sight)."));
TAutoConsoleVariable<float> CVarVfxScale(TEXT("zs.vfx.Scale"),1.f,TEXT("Multiplies how many particles each effect makes (on top of the graphics preset's effects quality)."));
TAutoConsoleVariable<int32> CVarDecals(TEXT("zs.vfx.Decals"),1,TEXT("1 leaves bullet holes on walls, 0 none."));
TAutoConsoleVariable<int32> CVarLights(TEXT("zs.vfx.Lights"),1,TEXT("1 lets impacts, muzzle flashes and flashbangs light the room for a moment."));

constexpr int32 MaxSprites=3000, MaxChunks=260, MaxHoles=90, LampCount=6;
constexpr int32 SpriteFloats=5, ChunkFloats=6;
TWeakObjectPtr<AZSVfx> GInstance;

template<class T> T* Load(const TCHAR* Path){return LoadObject<T>(nullptr,Path,nullptr,LOAD_NoWarn|LOAD_Quiet);}
float Rand(float A,float B){return FMath::FRandRange(A,B);}
FVector Cone(const FVector& Dir,float Degrees){return FMath::VRandCone(Dir.GetSafeNormal(),FMath::DegreesToRadians(Degrees));}
FVector ToF(const float V[3]){return FVector(V[0],V[1],V[2]);}

// Flipbook layout per layer, matching Tools/VFX/gen_textures.py.
struct FLayerArt {const TCHAR* Tex; float Cols, Rows; bool bAdditive;};
const FLayerArt LayerArt[]={
 {TEXT("/Game/VFX/Textures/T_ZS_Spark.T_ZS_Spark"),1,1,true},
 {TEXT("/Game/VFX/Textures/T_ZS_Glow.T_ZS_Glow"),1,1,true},
 {TEXT("/Game/VFX/Textures/T_ZS_Muzzle.T_ZS_Muzzle"),2,2,true},
 {TEXT("/Game/VFX/Textures/T_ZS_Smoke.T_ZS_Smoke"),8,8,false},
};
constexpr float SmokeFrames=63.98f;
}

AZSVfx::AZSVfx(){
 PrimaryActorTick.bCanEverTick=true;
 PrimaryActorTick.TickGroup=TG_PostUpdateWork;  // after the camera moved: sprites face it this frame
 SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

AZSVfx* AZSVfx::Get(const UObject* WorldContext){
 UWorld* W=WorldContext?WorldContext->GetWorld():nullptr;
 if(!W) return nullptr;
 if(GInstance.IsValid()&&GInstance->GetWorld()==W) return GInstance.Get();
 for(TActorIterator<AZSVfx> It(W);It;++It){GInstance=*It; return *It;}
 FActorSpawnParameters P; P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 AZSVfx* V=W->SpawnActor<AZSVfx>(FVector::ZeroVector,FRotator::ZeroRotator,P);
 if(!V) return nullptr;
 GInstance=V;

 // Sprite layers: one instanced plane per texture.
 UStaticMesh* Plane=Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Plane.Plane"));
 UMaterialInterface* AddMat=Load<UMaterialInterface>(TEXT("/Game/VFX/Materials/M_ZSVfx_Add.M_ZSVfx_Add"));
 UMaterialInterface* SmokeMat=Load<UMaterialInterface>(TEXT("/Game/VFX/Materials/M_ZSVfx_Smoke.M_ZSVfx_Smoke"));
 V->bSprites=Plane&&AddMat&&SmokeMat;
 if(!V->bSprites) UE_LOG(LogTemp,Warning,TEXT("Zero Strike: effect materials not built yet (Tools/VFX/build_vfx.py runs on the next editor start); sprites are off"));
 for(int32 L=0;L<(int32)ELayer::Count;++L){
  UInstancedStaticMeshComponent* C=nullptr;
  if(V->bSprites){
   const FLayerArt& A=LayerArt[L];
   auto* M=UMaterialInstanceDynamic::Create(A.bAdditive?AddMat:SmokeMat,V);
   if(UTexture* T=Load<UTexture>(A.Tex)) M->SetTextureParameterValue(TEXT("Tex"),T);
   M->SetScalarParameterValue(TEXT("Cols"),A.Cols);
   M->SetScalarParameterValue(TEXT("Rows"),A.Rows);
   C=V->MakeLayer(*FString::Printf(TEXT("Sprites%d"),L),Plane,M,SpriteFloats,A.bAdditive?2:1);
  }
  V->SpriteLayers.Add(C);
  V->LastCount.Add(0);
 }

 // Debris meshes: lit, colour per instance.
 UMaterialInterface* Lit=Load<UMaterialInterface>(TEXT("/Game/VFX/Materials/M_ZSVfx_Lit.M_ZSVfx_Lit"));
 if(!Lit) Lit=Load<UMaterialInterface>(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 V->Cubes=V->MakeLayer(TEXT("Chips"),Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube")),Lit,ChunkFloats,0);
 V->Cylinders=V->MakeLayer(TEXT("Casings"),Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder")),Lit,ChunkFloats,0);
 for(auto* C:{V->Cubes.Get(),V->Cylinders.Get()}) if(C) C->SetCastShadow(true);

 // Light flashes.
 for(int32 I=0;I<LampCount;++I){
  auto* L=NewObject<UPointLightComponent>(V);
  L->SetupAttachment(V->GetRootComponent());
  L->SetMobility(EComponentMobility::Movable);
  L->SetIntensityUnits(ELightUnits::Candelas);
  L->SetIntensity(0);
  L->SetCastShadows(false);
  L->SetVisibility(false);
  L->RegisterComponent();
  V->Lamps.Add(L);
  V->LampState.AddDefaulted();
 }

 // Bullet-hole decals, tinted per surface.
 if(UMaterialInterface* D=Load<UMaterialInterface>(TEXT("/Game/VFX/Materials/M_ZSVfx_Decal.M_ZSVfx_Decal"))){
  const FLinearColor Tint[]={FLinearColor(1,1,1),FLinearColor(1.5f,1.5f,1.6f),FLinearColor(.75f,.55f,.4f),FLinearColor(1.8f,1.9f,2.f),FLinearColor::White,FLinearColor::White};
  const float Rough[]={.9f,.35f,.8f,.08f,.5f,.5f};
  for(int32 S=0;S<6;++S){
   auto* M=UMaterialInstanceDynamic::Create(D,V);
   M->SetVectorParameterValue(TEXT("Tint"),Tint[S]);
   M->SetScalarParameterValue(TEXT("Roughness"),Rough[S]);
   V->DecalMats.Add(M);
  }
 }
 return V;
}

UInstancedStaticMeshComponent* AZSVfx::MakeLayer(const TCHAR* Name,UStaticMesh* Mesh,UMaterialInterface* Mat,int32 Floats,int32 SortPriority){
 if(!Mesh) return nullptr;
 auto* C=NewObject<UInstancedStaticMeshComponent>(this,Name);
 C->SetupAttachment(GetRootComponent());
 C->SetStaticMesh(Mesh);
 if(Mat) C->SetMaterial(0,Mat);
 C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 C->SetCanEverAffectNavigation(false);
 C->SetCastShadow(false);
 C->bUseAsOccluder=false;
 C->SetMobility(EComponentMobility::Movable);
 C->TranslucencySortPriority=SortPriority;
 C->SetNumCustomDataFloats(Floats);
 C->RegisterComponent();
 return C;
}

int32 AZSVfx::Count(float N) const {
 static IConsoleVariable* Effects=IConsoleManager::Get().FindConsoleVariable(TEXT("sg.EffectsQuality"));
 const int32 Q=Effects?FMath::Clamp(Effects->GetInt(),0,4):3;
 const float Scale=(Q==0?.35f:Q==1?.6f:Q==2?.85f:1.f)*FMath::Max(0.f,CVarVfxScale.GetValueOnGameThread());
 const float V=N*Scale;
 // Keep fractions as a chance, so low settings still show the odd chip.
 return FMath::FloorToInt(V)+(FMath::FRand()<FMath::Frac(V)?1:0);
}

AZSVfx::FSprite& AZSVfx::Add(ELayer Layer){
 if(Sprites.Num()>=MaxSprites) Sprites.RemoveAt(0,Sprites.Num()-MaxSprites+1,EAllowShrinking::No);
 FSprite& S=Sprites.AddDefaulted_GetRef();
 S.Layer=Layer;
 return S;
}

void AZSVfx::AddChunk(const FChunk& C){
 if(Chunks.Num()>=MaxChunks) Chunks.RemoveAt(0,Chunks.Num()-MaxChunks+1,EAllowShrinking::No);
 Chunks.Add(C);
}

// ---------------------------------------------------------------------------------------------
// Effects

EZSSurface AZSVfx::SurfaceOf(const FHitResult& Hit){
 const UPrimitiveComponent* C=Hit.GetComponent();
 if(!C) return EZSSurface::Concrete;
 // Material first (the kit's MI_Kit_SteelBlue etc. say what it is), then the mesh name.
 if(const UMaterialInterface* M=C->GetMaterial(0)){
  const EZSSurface S=ZSVfxRules::SurfaceFromName(TCHAR_TO_ANSI(*M->GetName()));
  if(S!=EZSSurface::Concrete) return S;
 }
 if(const auto* SM=Cast<UStaticMeshComponent>(C)) if(SM->GetStaticMesh())
  return ZSVfxRules::SurfaceFromName(TCHAR_TO_ANSI(*SM->GetStaticMesh()->GetName()));
 return EZSSurface::Concrete;
}

void AZSVfx::Impact(const FHitResult& Hit,const FVector& ShotDir,EZSSurface Surface){
 const FVector P=Hit.ImpactPoint, N=Hit.ImpactNormal.GetSafeNormal();
 const FVector Dir=ShotDir.GetSafeNormal();
 const FVector Bounce=(Dir-2*(Dir|N)*N).GetSafeNormal();

 // Loose physics props get pushed by the bullet.
 if(UPrimitiveComponent* C=Hit.GetComponent()) if(C->IsSimulatingPhysics()) C->AddImpulseAtLocation(Dir*2600.f,P);
 if(!CVarVfx.GetValueOnGameThread()) return;
 const FVector Out=P+N*1.5f;

 auto Sparks=[&](int32 Num,const FLinearColor& Col,float Speed,float Spread,float Life){
  for(int32 I=Count(Num);I-->0;){
   FSprite& S=Add(ELayer::Spark);
   S.Pos=Out; S.Vel=Cone(Bounce*.55f+N*.75f,Spread)*Speed*Rand(.45f,1.f);
   S.Size=S.SizeEnd=Rand(1.1f,2.2f); S.Life=Life*Rand(.5f,1.f);
   S.Drag=2.2f; S.Gravity=.85f; S.Stretch=.016f;
   S.Color=Col*Rand(.6f,1.2f);
  }
 };
 auto Flash=[&](float Size,const FLinearColor& Col){
  FSprite& G=Add(ELayer::Glow);
  G.Pos=Out; G.Size=Size*.6f; G.SizeEnd=Size; G.SizeRate=25; G.Life=.07f; G.Fade=EFade::Flash; G.Color=Col;
 };
 auto Dust=[&](int32 Num,const FLinearColor& Col,float Alpha,float Big,float Life){
  for(int32 I=Count(Num);I-->0;){
   FSprite& S=Add(ELayer::Smoke);
   S.Pos=Out+FMath::VRand()*2; S.Vel=Cone(N,35)*Rand(60,190)+FVector(0,0,Rand(0,25));
   S.Size=Rand(6,12); S.SizeEnd=Big*Rand(.75f,1.2f); S.SizeRate=Rand(2.2f,3.2f);
   S.Life=Life*Rand(.75f,1.15f); S.Drag=2.4f; S.Gravity=-.015f;
   S.Angle=Rand(0,360); S.Spin=Rand(-40,40);
   S.Frame=Rand(0,6); S.FrameRate=SmokeFrames*.7f/S.Life;
   S.Color=Col; S.Alpha=Alpha; S.Fade=EFade::Smoke;
  }
  // A fast jet of dust straight out of the hole.
  if(Num>0){
   FSprite& J=Add(ELayer::Smoke);
   J.Pos=Out; J.Vel=N*Rand(320,420); J.Drag=5.5f; J.Size=4; J.SizeEnd=Big*.45f; J.SizeRate=5;
   J.Life=.55f; J.Frame=Rand(0,4); J.FrameRate=SmokeFrames*.6f/J.Life; J.Color=Col; J.Alpha=Alpha*.8f;
   J.Angle=Rand(0,360); J.Fade=EFade::Smoke;
  }
 };
 auto Chips=[&](int32 Num,const FLinearColor& Col,FVector Size,float Metal,float Rough,float Speed){
  for(int32 I=Count(Num);I-->0;){
   FChunk C;
   C.Pos=Out; C.Vel=Cone(N*.8f+Bounce*.4f,50)*Speed*Rand(.4f,1.f);
   C.Scale=Size*Rand(.55f,1.25f)/100.f;
   C.Rot=FMath::VRand().ToOrientationQuat();
   C.Spin=FMath::VRand()*Rand(500,1400);
   C.Life=Rand(2.5f,4.5f); C.Color=Col*Rand(.8f,1.15f); C.Metal=Metal; C.Rough=Rough;
   AddChunk(C);
  }
 };

 switch(Surface){
 case EZSSurface::Metal:
  Sparks(16,FLinearColor(7,3.6f,1.3f),1500,38,.5f);
  Flash(20,FLinearColor(5,2.8f,1.2f));
  Dust(1,FLinearColor(.5f,.5f,.52f),.3f,40,.9f);
  Chips(2,FLinearColor(.35f,.36f,.38f),FVector(.6f,.6f,.2f),1,.35f,380);
  Light(Out,FLinearColor(1,.55f,.2f),150,280,.06f);
  break;
 case EZSSurface::Wood:
  Dust(2,FLinearColor(.48f,.37f,.25f),.45f,55,1.3f);
  Chips(6,FLinearColor(.42f,.28f,.15f),FVector(.35f,.35f,2.6f),0,.85f,520);
  Sparks(2,FLinearColor(3,1.6f,.6f),600,50,.25f);
  break;
 case EZSSurface::Glass:
  for(int32 I=Count(8);I-->0;){
   FSprite& S=Add(ELayer::Glow);
   S.Pos=Out+FMath::VRand()*3; S.Vel=Cone(N,60)*Rand(80,300); S.Gravity=.6f; S.Drag=1.5f;
   S.Size=S.SizeEnd=Rand(1.2f,2.6f); S.Life=Rand(.2f,.5f); S.Color=FLinearColor(2.5f,2.8f,3.f);
  }
  Chips(7,FLinearColor(.65f,.78f,.82f),FVector(1.4f,1.1f,.15f),.1f,.05f,420);
  Dust(1,FLinearColor(.7f,.72f,.74f),.18f,30,.7f);
  break;
 case EZSSurface::Armour:
  // Hitting a soldier: a hot white-red burst and a puff of red mist. No hole.
  Sparks(9,FLinearColor(6,2.2f,1.6f),900,55,.3f);
  Flash(16,FLinearColor(4,1.2f,.9f));
  for(int32 I=Count(2);I-->0;){
   FSprite& S=Add(ELayer::Smoke);
   S.Pos=Out; S.Vel=Cone(-Dir*.3f+N,40)*Rand(60,140); S.Drag=3;
   S.Size=6; S.SizeEnd=Rand(38,55); S.SizeRate=4; S.Life=Rand(.35f,.55f);
   S.Frame=Rand(0,8); S.FrameRate=SmokeFrames*.5f/S.Life; S.Angle=Rand(0,360);
   S.Color=FLinearColor(.55f,.05f,.04f); S.Alpha=.55f; S.Fade=EFade::Smoke;
  }
  Chips(2,FLinearColor(.08f,.08f,.09f),FVector(.9f,.7f,.3f),.6f,.4f,300);
  break;
 case EZSSurface::Echo:
  Sparks(12,FLinearColor(3,1.1f,7),1000,60,.4f);
  Flash(26,FLinearColor(2.5f,.9f,6));
  Light(Out,FLinearColor(.7f,.35f,1),120,260,.08f);
  break;
 default:  // concrete, plaster, tile
  Dust(3,FLinearColor(.70f,.66f,.60f),.55f,85,1.7f);
  Chips(6,FLinearColor(.52f,.5f,.46f),FVector(1.4f,1.1f,.8f),0,.9f,480);
  Sparks(3,FLinearColor(4,2.4f,1),700,45,.22f);
  Flash(10,FLinearColor(2.4f,1.7f,1.1f));
  break;
 }
 if(Surface!=EZSSurface::Armour&&Surface!=EZSSurface::Echo) Decal(Hit,Surface);
}

void AZSVfx::Decal(const FHitResult& Hit,EZSSurface Surface){
 if(!CVarDecals.GetValueOnGameThread()||!DecalMats.IsValidIndex((int32)Surface)) return;
 UPrimitiveComponent* On=Hit.GetComponent();
 if(!On||On->IsSimulatingPhysics()||Cast<APawn>(On->GetOwner())) return;  // not on loose props or characters
 static IConsoleVariable* Effects=IConsoleManager::Get().FindConsoleVariable(TEXT("sg.EffectsQuality"));
 if(Effects&&Effects->GetInt()<=0) return;
 while(Holes.Num()>=MaxHoles){
  if(UDecalComponent* Old=Holes[0]) Old->DestroyComponent();
  Holes.RemoveAt(0);
 }
 auto* D=NewObject<UDecalComponent>(this);
 D->SetupAttachment(GetRootComponent());
 D->SetUsingAbsoluteLocation(true); D->SetUsingAbsoluteRotation(true);
 D->SetDecalMaterial(DecalMats[(int32)Surface]);
 const float S=Rand(5.5f,8.f);
 D->DecalSize=FVector(6,S,S);  // half extents: 6 cm deep, about 11-16 cm across
 FRotator R=(-Hit.ImpactNormal).Rotation(); R.Roll=Rand(0,360);
 D->SetWorldLocationAndRotation(Hit.ImpactPoint,R);
 D->SetFadeScreenSize(.0015f);
 D->SetFadeOut(25.f,4.f,false);
 D->RegisterComponent();
 Holes.Add(D);
}

void AZSVfx::MuzzleFlash(const FVector& At,const FVector& Dir,float Scale,const FLinearColor& Tint,bool bLight){
 if(bLight&&CVarLights.GetValueOnGameThread()) Light(At+Dir*10,FLinearColor(1,.62f,.32f),700*Scale,520,.05f);
 if(!CVarVfx.GetValueOnGameThread()) return;
 const FVector F=Dir.GetSafeNormal();
 {  // the star, seen from the side or the front
  FSprite& S=Add(ELayer::Muzzle);
  S.Pos=At+F*3*Scale; S.Size=S.SizeEnd=Rand(18,24)*Scale; S.Life=.045f; S.Fade=EFade::Flash;
  S.Frame=FMath::RandRange(0,3); S.Angle=Rand(0,360); S.Color=Tint*4.5f;
 }
 {  // the forward cone: a stretched star along the barrel
  FSprite& S=Add(ELayer::Muzzle);
  S.Pos=At+F*14*Scale; S.Vel=F*100; S.Stretch=.32f*Scale; S.Size=S.SizeEnd=11*Scale;
  S.Life=.04f; S.Fade=EFade::Flash; S.Frame=FMath::RandRange(0,3); S.Color=Tint*3.5f;
 }
 {
  FSprite& G=Add(ELayer::Glow);
  G.Pos=At+F*6*Scale; G.Size=G.SizeEnd=46*Scale; G.Life=.06f; G.Fade=EFade::Flash; G.Color=Tint*1.6f;
 }
 for(int32 I=Count(4);I-->0;){
  FSprite& S=Add(ELayer::Spark);
  S.Pos=At+F*4; S.Vel=Cone(F,14)*Rand(900,2200); S.Drag=4; S.Gravity=.4f;
  S.Size=S.SizeEnd=Rand(.6f,1.1f)*Scale; S.Life=Rand(.06f,.14f); S.Stretch=.012f; S.Color=Tint*6;
 }
 for(int32 I=Count(2);I-->0;){
  FSprite& S=Add(ELayer::Smoke);
  S.Pos=At+F*(6+I*6)*Scale; S.Vel=F*Rand(40,110)+FVector(0,0,Rand(15,35)); S.Drag=1.6f; S.Gravity=-.04f;
  S.Size=3*Scale; S.SizeEnd=Rand(22,34)*Scale; S.SizeRate=2.5f; S.Life=Rand(.7f,1.1f);
  S.Frame=Rand(4,12); S.FrameRate=SmokeFrames*.6f/S.Life; S.Angle=Rand(0,360); S.Spin=Rand(-60,60);
  S.Color=FLinearColor(.62f,.62f,.64f); S.Alpha=.16f; S.Fade=EFade::Smoke;
 }
}

void AZSVfx::EjectCasing(const FVector& At,const FVector& Velocity,const FRotator& Facing,bool bSmall){
 if(!CVarVfx.GetValueOnGameThread()) return;
 FChunk C;
 C.bCylinder=true;
 C.Pos=At; C.Vel=Velocity;
 C.Scale=bSmall?FVector(.0045f,.0045f,.012f):FVector(.0055f,.0055f,.02f);
 // The cylinder's length is its Z: lay it across the gun, pointing right.
 C.Rot=(Facing.Quaternion()*FRotator(0,0,90).Quaternion())*FQuat(FVector::ForwardVector,Rand(-.3f,.3f));
 C.Spin=(Facing.Quaternion().GetForwardVector()*Rand(900,1600)+FMath::VRand()*300);
 C.Life=Rand(3.5f,5.f); C.Restitution=.42f; C.Friction=.3f;
 C.Color=FLinearColor(.85f,.58f,.24f); C.Metal=1; C.Rough=.28f;
 AddChunk(C);
 FSprite& S=Add(ELayer::Smoke);  // a puff from the port
 S.Pos=At; S.Vel=Velocity*.15f+FVector(0,0,30); S.Drag=2; S.Size=2; S.SizeEnd=14; S.SizeRate=3;
 S.Life=.6f; S.Frame=Rand(6,14); S.FrameRate=SmokeFrames*.5f/S.Life; S.Color=FLinearColor(.6f,.6f,.62f); S.Alpha=.1f; S.Fade=EFade::Smoke;
}

void AZSVfx::EnemyShot(AActor* Shooter,const FVector& Facing,const FVector& Target,bool bHit){
 if(!Shooter) return;
 const FVector F=Facing.GetSafeNormal2D();
 const FVector Right=FVector::CrossProduct(FVector::UpVector,F);
 // The bot's actor sits at the middle of its 170 cm body; its rifle is at chest height.
 const FVector Muzzle=Shooter->GetActorLocation()+F*62+Right*13+FVector(0,0,50);
 const FVector Dir=(Target-Muzzle).GetSafeNormal();
 MuzzleFlash(Muzzle,Dir,1.f,FLinearColor(1,.72f,.45f),true);
 if(bHit){Tracer(Muzzle,Target,FLinearColor(1,.45f,.25f)); return;}
 // A miss: the round goes past you and strikes the wall behind.
 FHitResult H;
 FCollisionQueryParams Q(TEXT("ZSEnemyMiss"),false,Shooter);
 const FVector End=Muzzle+Dir*8000;
 if(GetWorld()->LineTraceSingleByChannel(H,Muzzle,End,ECC_Visibility,Q)&&!H.GetActor()->IsA<APawn>()){
  Tracer(Muzzle,H.ImpactPoint,FLinearColor(1,.45f,.25f));
  Impact(H,Dir,SurfaceOf(H));
 }else Tracer(Muzzle,End,FLinearColor(1,.45f,.25f));
}

void AZSVfx::Tracer(const FVector& From,const FVector& To,const FLinearColor& Color){
 if(!CVarVfx.GetValueOnGameThread()) return;
 const FVector D=To-From;
 const float Len=D.Size();
 if(Len<200) return;
 constexpr float Speed=26000;
 FSprite& S=Add(ELayer::Spark);
 const FVector U=D/Len;
 S.Pos=From+U*FMath::Min(160.f,Len*.2f); S.Vel=U*Speed; S.Stretch=FMath::Min(260.f,Len*.4f)/Speed;
 S.Size=S.SizeEnd=1.5f; S.Life=FMath::Clamp((Len-160)/Speed,.02f,.3f);
 S.Fade=EFade::Linear; S.Color=Color*9;
}

void AZSVfx::GrenadeTrail(const FVector& At,const FLinearColor& Color){
 if(!CVarVfx.GetValueOnGameThread()) return;
 FSprite& S=Add(ELayer::Glow);
 S.Pos=At; S.Size=4; S.SizeEnd=1; S.SizeRate=4; S.Life=.3f; S.Color=Color;
}

void AZSVfx::StartSmoke(const FVector& At){
 FCloud& C=Clouds.AddDefaulted_GetRef();
 C.At=At;
 if(!CVarVfx.GetValueOnGameThread()) return;
 // Pressurised burst out of the canister.
 for(int32 I=0;I<8;++I){
  FSprite& S=Add(ELayer::Smoke);
  S.Pos=At+FVector(0,0,10); S.Vel=Cone(FVector::UpVector,70)*Rand(500,900); S.Drag=3.5f;
  S.Size=10; S.SizeEnd=Rand(90,140); S.SizeRate=2.5f; S.Life=Rand(1.4f,2.2f);
  S.Frame=Rand(0,8); S.FrameRate=SmokeFrames*.8f/S.Life; S.Angle=Rand(0,360); S.Spin=Rand(-30,30);
  S.Color=FLinearColor(.78f,.8f,.82f); S.Alpha=.7f; S.Fade=EFade::Smoke;
 }
 Light(At+FVector(0,0,20),FLinearColor(.4f,.9f,.85f),300,400,.25f);
}

void AZSVfx::FlashPop(const FVector& At){
 if(CVarLights.GetValueOnGameThread()) Light(At,FLinearColor(1,.97f,.92f),30000,2600,.2f);
 if(!CVarVfx.GetValueOnGameThread()) return;
 FSprite& G=Add(ELayer::Glow);
 G.Pos=At; G.Size=60; G.SizeEnd=320; G.SizeRate=14; G.Life=.28f; G.Fade=EFade::Flash; G.Color=FLinearColor(40,38,34);
 FSprite& Core=Add(ELayer::Muzzle);
 Core.Pos=At; Core.Size=Core.SizeEnd=140; Core.Life=.09f; Core.Fade=EFade::Flash; Core.Frame=1; Core.Color=FLinearColor(30,30,30);
 for(int32 I=Count(34);I-->0;){
  FSprite& S=Add(ELayer::Spark);
  S.Pos=At; S.Vel=FMath::VRand()*Rand(600,2200); S.Drag=3; S.Gravity=.7f;
  S.Size=S.SizeEnd=Rand(1,2); S.Life=Rand(.25f,.6f); S.Stretch=.014f; S.Color=FLinearColor(9,8.5f,7.5f);
 }
 for(int32 I=Count(3);I-->0;){
  FSprite& S=Add(ELayer::Smoke);
  S.Pos=At+FMath::VRand()*8; S.Vel=FMath::VRand()*120+FVector(0,0,40); S.Drag=2;
  S.Size=10; S.SizeEnd=Rand(70,100); S.SizeRate=3; S.Life=Rand(1.2f,1.8f);
  S.Frame=Rand(0,10); S.FrameRate=SmokeFrames*.7f/S.Life; S.Angle=Rand(0,360);
  S.Color=FLinearColor(.75f,.75f,.75f); S.Alpha=.35f; S.Fade=EFade::Smoke;
 }
}

void AZSVfx::Light(const FVector& At,const FLinearColor& Color,float Candela,float Radius,float Seconds){
 if(!CVarLights.GetValueOnGameThread()||!Lamps.Num()) return;
 // A free lamp, or the one closest to finishing.
 int32 Pick=0; float Best=-1e9f;
 for(int32 I=0;I<LampState.Num();++I){
  const float Left=LampState[I].Life-LampState[I].Age;
  const float Score=Left<=0?1e9f:-Left;
  if(Score>Best){Best=Score; Pick=I;}
 }
 UPointLightComponent* L=Lamps[Pick];
 L->SetWorldLocation(At);
 L->SetLightColor(Color);
 L->SetAttenuationRadius(Radius);
 L->SetIntensity(Candela);
 L->SetVisibility(true);
 LampState[Pick]={0,Seconds,Candela};
}

// ---------------------------------------------------------------------------------------------
// Smoke clouds, blindness

bool AZSVfx::BlocksSight(const UObject* WorldContext,const FVector& A,const FVector& B){
 AZSVfx* V=GInstance.Get();
 if(!V||!WorldContext||V->GetWorld()!=WorldContext->GetWorld()) return false;
 const float FA[3]={(float)A.X,(float)A.Y,(float)A.Z}, FB[3]={(float)B.X,(float)B.Y,(float)B.Z};
 for(const FCloud& C:V->Clouds){
  // The cloud is a squashed sphere sitting on the floor: test against its middle and top.
  const float R=ZSVfxRules::FSmoke::BlockRadius(C.Age);
  for(float Up:{90.f,200.f}){
   const float FC[3]={(float)C.At.X,(float)C.At.Y,(float)C.At.Z+Up};
   if(ZSVfxRules::SegmentHitsSphere(FA,FB,FC,R*(Up>100?.8f:1.f))) return true;
  }
 }
 return false;
}

float AZSVfx::SmokeAt(const UObject* WorldContext,const FVector& P){
 AZSVfx* V=GInstance.Get();
 if(!V||!WorldContext||V->GetWorld()!=WorldContext->GetWorld()) return 0;
 float Best=0;
 for(const FCloud& C:V->Clouds){
  const float R=ZSVfxRules::FSmoke::BlockRadius(C.Age);
  if(R<=0) continue;
  FVector D=P-(C.At+FVector(0,0,120)); D.Z*=1.5f;
  const float In=1-(float)D.Size()/(R*1.05f);
  Best=FMath::Max(Best,FMath::Clamp(In*2.2f,0.f,1.f)*ZSVfxRules::FSmoke::Density(C.Age));
 }
 return Best;
}

void AZSVfx::Blind(AActor* Who,float Seconds){
 if(!Who||Seconds<=0) return;
 if(AZSVfx* V=Get(Who)){
  const double Until=Who->GetWorld()->GetTimeSeconds()+Seconds;
  double& Slot=V->BlindUntil.FindOrAdd(Who);
  Slot=FMath::Max(Slot,Until);
 }
}

bool AZSVfx::IsBlind(const AActor* Who){
 AZSVfx* V=GInstance.Get();
 if(!V||!Who||V->GetWorld()!=Who->GetWorld()) return false;
 const double* Until=V->BlindUntil.Find(const_cast<AActor*>(Who));
 return Until&&*Until>Who->GetWorld()->GetTimeSeconds();
}

void AZSVfx::ClearAll(){
 Sprites.Reset(); Chunks.Reset(); Clouds.Reset(); BlindUntil.Reset();
 for(UDecalComponent* D:Holes) if(D) D->DestroyComponent();
 Holes.Reset();
}

void AZSVfx::UpdateSmoke(float Dt){
 using ZSVfxRules::FSmoke;
 for(int32 I=Clouds.Num()-1;I>=0;--I){
  FCloud& C=Clouds[I];
  const float Before=C.Age;
  C.Age+=Dt;
  if(C.Age>=FSmoke::Seconds){Clouds.RemoveAt(I); continue;}
  if(!CVarVfx.GetValueOnGameThread()||!bSprites) continue;
  // Billow out: big puffs placed through the growing cloud, each living until the cloud ends.
  // Then keep it alive with a fresh puff now and then so it churns.
  const float Remaining=FSmoke::Seconds-C.Age;
  int32 Puffs=0;
  if(C.Age<FSmoke::GrowSeconds){
   const int32 Total=Count(30);
   Puffs=FMath::FloorToInt(Total*C.Age/FSmoke::GrowSeconds)-FMath::FloorToInt(Total*Before/FSmoke::GrowSeconds);
  }else if(Remaining>4){
   C.Emit+=Dt;
   if(C.Emit>.45f){C.Emit=0; Puffs=Count(1.4f);}
  }
  const float R=FSmoke::Radius;
  for(int32 K=0;K<Puffs;++K){
   FSprite& S=Add(ELayer::Smoke);
   FVector Off=FMath::VRand()*FMath::Pow(FMath::FRand(),.45f)*R*.72f;
   Off.Z=FMath::Abs(Off.Z)*.55f+Rand(40,110);          // sits on the floor, rounded on top
   S.Pos=C.At+Off*.25f;
   S.Vel=Off*.75f/FSmoke::GrowSeconds*Rand(.8f,1.2f);   // drifts out to its place
   S.Drag=1.3f; S.Gravity=0;
   S.Size=50; S.SizeEnd=Rand(240,330); S.SizeRate=Rand(1.1f,1.6f);
   S.Life=C.Age<FSmoke::GrowSeconds?Remaining+Rand(-1.2f,.3f):Rand(4,6.5f);
   S.Frame=Rand(0,18); S.FrameRate=Rand(.6f,1.2f);       // slow churn through the flipbook
   S.Angle=Rand(0,360); S.Spin=Rand(-7,7);
   const float Shade=Rand(.88f,1.f);
   S.Color=FLinearColor(.64f*Shade,.68f*Shade,.70f*Shade); S.Alpha=Rand(.8f,.95f); S.Fade=EFade::Smoke;
  }
 }
}

// ---------------------------------------------------------------------------------------------
// Simulation and drawing

void AZSVfx::Tick(float Dt){
 Super::Tick(Dt);
 Dt=FMath::Min(Dt,.05f);
 FVector Cam=FVector::ZeroVector;
 if(APlayerController* PC=GetWorld()->GetFirstPlayerController()) if(PC->PlayerCameraManager) Cam=PC->PlayerCameraManager->GetCameraLocation();
 UpdateSmoke(Dt);
 SimulateSprites(Dt,Cam);
 SimulateChunks(Dt);
 UpdateLights(Dt);
}

void AZSVfx::SimulateSprites(float Dt,const FVector& Cam){
 const float G=-980.f;
 for(int32 I=Sprites.Num()-1;I>=0;--I){
  FSprite& S=Sprites[I];
  S.Age+=Dt;
  if(S.Age>=S.Life){Sprites.RemoveAtSwap(I,1,EAllowShrinking::No); continue;}
  S.Vel*=FMath::Exp(-S.Drag*Dt);
  S.Vel.Z+=G*S.Gravity*Dt;
  S.Pos+=S.Vel*Dt;
  S.Size+=(S.SizeEnd-S.Size)*(1-FMath::Exp(-S.SizeRate*Dt));
  S.Angle+=S.Spin*Dt;
  S.Frame+=S.FrameRate*Dt;
 }
 if(!bSprites) return;

 static TArray<FTransform> Xf[(int32)ELayer::Count];
 static TArray<float> Data[(int32)ELayer::Count];
 static TArray<int32> Order;
 for(int32 L=0;L<(int32)ELayer::Count;++L){Xf[L].Reset(); Data[L].Reset();}
 // Smoke is alpha-blended: draw far puffs first.
 Order.Reset(Sprites.Num());
 for(int32 I=0;I<Sprites.Num();++I) Order.Add(I);
 Order.Sort([&](int32 A,int32 B){return FVector::DistSquared(Sprites[A].Pos,Cam)>FVector::DistSquared(Sprites[B].Pos,Cam);});

 for(int32 I:Order){
  const FSprite& S=Sprites[I];
  const int32 L=(int32)S.Layer;
  const float T=S.Age/S.Life;
  float A=1;
  switch(S.Fade){
   case EFade::Linear: A=1-T; break;
   case EFade::Flash: A=(1-T)*(1-T); break;
   case EFade::Smoke:{
    const float In=FMath::Clamp(S.Age/FMath::Min(.15f*S.Life,.5f),0.f,1.f);
    const float Out=FMath::Clamp((S.Life-S.Age)/FMath::Min(.4f*S.Life,2.5f),0.f,1.f);
    A=In*Out*Out; break;}
  }
  FVector Z=(Cam-S.Pos);
  const float Dist=Z.Size();
  if(Dist<1) continue;
  Z/=Dist;
  // Big smoke puffs fade as the camera moves into them (no hard clipping at the near plane).
  if(S.Layer==ELayer::Smoke) A*=FMath::Clamp((Dist-S.Size*.25f)/(S.Size*.5f+1),0.f,1.f);
  A*=S.Alpha;
  if(A<=.002f) continue;
  FQuat Q; FVector Scale(S.Size/100.f);
  if(S.Stretch>0&&!S.Vel.IsNearlyZero()){
   // Streak: long along the velocity as seen from the camera.
   FVector X=FVector::VectorPlaneProject(S.Vel,Z);
   const float Seen=X.Size();
   if(Seen<1e-3f) X=FVector::VectorPlaneProject(FVector::UpVector,Z);
   Q=FRotationMatrix::MakeFromZX(Z,X).ToQuat();
   Scale.X=(S.Size+Seen*S.Stretch)/100.f;
  }else{
   Q=FQuat(Z,FMath::DegreesToRadians(S.Angle))*FRotationMatrix::MakeFromZ(Z).ToQuat();
  }
  Xf[L].Add(FTransform(Q,S.Pos,Scale));
  const float Cells=S.Layer==ELayer::Smoke?SmokeFrames:S.Layer==ELayer::Muzzle?3.98f:0.f;
  Data[L].Append({FMath::Clamp(S.Frame,0.f,Cells),S.Color.R,S.Color.G,S.Color.B,A});
 }

 for(int32 L=0;L<(int32)ELayer::Count;++L){
  UInstancedStaticMeshComponent* C=SpriteLayers[L];
  if(!C) continue;
  const int32 N=Xf[L].Num();
  if(N==0&&LastCount[L]==0) continue;
  const int32 Have=C->GetInstanceCount();
  if(Have<N){
   TArray<FTransform> Extra; Extra.Init(FTransform(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector),N-Have);
   C->AddInstances(Extra,false);
  }
  // Instances past the live ones are hidden (zero scale) rather than removed: no reallocation.
  const int32 Total=C->GetInstanceCount();
  Xf[L].SetNum(FMath::Max(N,FMath::Min(Total,LastCount[L])));
  for(int32 I=N;I<Xf[L].Num();++I) Xf[L][I]=FTransform(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector);
  if(Xf[L].Num()) C->BatchUpdateInstancesTransforms(0,Xf[L],false,false,true);
  for(int32 I=0;I<N;++I) C->SetCustomData(I,TArrayView<const float>(Data[L].GetData()+I*SpriteFloats,SpriteFloats),false);
  C->MarkRenderStateDirty();
  LastCount[L]=N;
 }
}

void AZSVfx::SimulateChunks(float Dt){
 UWorld* W=GetWorld();
 FCollisionObjectQueryParams Objects;
 Objects.AddObjectTypesToQuery(ECC_WorldStatic);
 Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
 FCollisionQueryParams Q(TEXT("ZSDebris"),false);
 static TArray<FTransform> Box, Cyl;
 static TArray<float> BoxData, CylData;
 Box.Reset(); Cyl.Reset(); BoxData.Reset(); CylData.Reset();

 for(int32 I=Chunks.Num()-1;I>=0;--I){
  FChunk& C=Chunks[I];
  C.Age+=Dt;
  if(C.Age>=C.Life){Chunks.RemoveAtSwap(I,1,EAllowShrinking::No); continue;}
  if(!C.bAsleep){
   C.Vel.Z-=980.f*Dt;
   C.Vel*=FMath::Exp(-.15f*Dt);
   const FVector Next=C.Pos+C.Vel*Dt;
   FHitResult H;
   if(W->LineTraceSingleByObjectType(H,C.Pos,Next,Objects,Q)){
    float V[3]={(float)C.Vel.X,(float)C.Vel.Y,(float)C.Vel.Z};
    const float N[3]={(float)H.ImpactNormal.X,(float)H.ImpactNormal.Y,(float)H.ImpactNormal.Z};
    const bool bRest=ZSVfxRules::Bounce(V,N,C.Restitution,C.Friction);
    C.Vel=ToF(V);
    C.Pos=H.Location+H.ImpactNormal*.6f;
    C.Spin=C.Spin*.55f+FMath::VRand()*C.Vel.Size()*1.5f;
    if(bRest){
     C.bAsleep=true; C.Vel=FVector::ZeroVector; C.Spin=FVector::ZeroVector;
     // Lie flat: keep the yaw, drop onto the side (casings) or face (chips).
     const FVector Fwd=C.Rot.GetForwardVector();
     C.Rot=FRotationMatrix::MakeFromXZ(FVector::VectorPlaneProject(Fwd,H.ImpactNormal),C.bCylinder?FVector::VectorPlaneProject(C.Rot.GetUpVector(),H.ImpactNormal):H.ImpactNormal).ToQuat();
    }
   }else C.Pos=Next;
   const float Deg=C.Spin.Size();
   if(Deg>1) C.Rot=FQuat(C.Spin/Deg,FMath::DegreesToRadians(Deg*Dt))*C.Rot;
  }
  const float Shrink=FMath::Clamp((C.Life-C.Age)/.4f,0.f,1.f);
  (C.bCylinder?Cyl:Box).Add(FTransform(C.Rot,C.Pos,C.Scale*Shrink));
  (C.bCylinder?CylData:BoxData).Append({C.Color.R,C.Color.G,C.Color.B,C.Metal,C.Rough,C.Glow});
 }

 auto Push=[](UInstancedStaticMeshComponent* M,TArray<FTransform>& Xf,const TArray<float>& Data,int32& Last){
  if(!M) return;
  const int32 N=Xf.Num();
  if(N==0&&Last==0) return;
  const int32 Have=M->GetInstanceCount();
  if(Have<N){
   TArray<FTransform> Extra; Extra.Init(FTransform(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector),N-Have);
   M->AddInstances(Extra,false);
  }
  Xf.SetNum(FMath::Max(N,FMath::Min(M->GetInstanceCount(),Last)));
  for(int32 I=N;I<Xf.Num();++I) Xf[I]=FTransform(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector);
  if(Xf.Num()) M->BatchUpdateInstancesTransforms(0,Xf,false,false,true);
  for(int32 I=0;I<N;++I) M->SetCustomData(I,TArrayView<const float>(Data.GetData()+I*ChunkFloats,ChunkFloats),false);
  M->MarkRenderStateDirty();
  Last=N;
 };
 Push(Cubes,Box,BoxData,LastCubes);
 Push(Cylinders,Cyl,CylData,LastCylinders);
}

void AZSVfx::UpdateLights(float Dt){
 for(int32 I=0;I<Lamps.Num();++I){
  FLamp& S=LampState[I];
  if(S.Life<=0) continue;
  S.Age+=Dt;
  UPointLightComponent* L=Lamps[I];
  if(S.Age>=S.Life){S.Life=0; L->SetIntensity(0); L->SetVisibility(false); continue;}
  const float T=S.Age/S.Life;
  L->SetIntensity(S.Peak*(1-T)*(1-T));
 }
}
