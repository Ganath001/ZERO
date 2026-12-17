#include "ZSGrenade.h"
#include "ZSVfx.h"
#include "ZSVfxRules.h"
#include "ZSScreenFx.h"
#include "ZSRunner.h"
#include "ZSSentinel.h"
#include "ZSMode.h"
#include "ZSAudio.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

namespace {
template<class T> T* Load(const TCHAR* Path){return LoadObject<T>(nullptr,Path,nullptr,LOAD_NoWarn|LOAD_Quiet);}
FLinearColor KindColor(EZSGrenade K){return K==EZSGrenade::Smoke?FLinearColor(.25f,.95f,.85f):FLinearColor(1,.92f,.7f);}

UMaterialInterface* Tinted(UObject* Outer,const FLinearColor& Color,float Metal,float Rough,float Glow){
 // M_ZSVfx_Lit reads its colour from per-instance data, so plain meshes use the engine's
 // basic material (tinted) instead.
 static UMaterialInterface* Basic=Load<UMaterialInterface>(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 if(!Basic) return nullptr;
 auto* M=UMaterialInstanceDynamic::Create(Basic,Outer);
 M->SetVectorParameterValue(TEXT("Color"),Color);
 return M;
}
}

AZSGrenade::AZSGrenade(){
 PrimaryActorTick.bCanEverTick=true;
 Body=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
 SetRootComponent(Body);
 Can=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Can"));
 Can->SetupAttachment(Body);
 Band=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Band"));
 Band->SetupAttachment(Body);
 Glow=CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
 Glow->SetupAttachment(Body);
}

AZSGrenade* AZSGrenade::Throw(UWorld* W,AActor* Thrower,EZSGrenade Kind,const FVector& From,const FVector& Velocity){
 if(!W) return nullptr;
 FActorSpawnParameters P; P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 AZSGrenade* G=W->SpawnActor<AZSGrenade>(From,Velocity.Rotation(),P);
 if(!G) return nullptr;
 G->Kind=Kind; G->Thrower=Thrower;
 UStaticMesh* Sphere=Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
 UStaticMesh* Cyl=Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
 const FLinearColor C=KindColor(Kind);

 // The physics body: a 4.5 cm sphere (rolls and bounces more convincingly than a can shape).
 UStaticMeshComponent* B=G->Body;
 B->SetStaticMesh(Sphere);
 B->SetWorldScale3D(FVector(.09f));
 B->SetHiddenInGame(true);
 B->SetCollisionProfileName(TEXT("PhysicsActor"));
 B->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);        // never trips the thrower
 B->SetCollisionResponseToChannel(ECC_Visibility,ECR_Ignore);  // nor blocks shots and sight
 B->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
 auto* Phys=NewObject<UPhysicalMaterial>(G);
 Phys->Friction=.55f; Phys->Restitution=.38f;
 B->SetPhysMaterialOverride(Phys);
 B->SetUseCCD(true);
 B->SetSimulatePhysics(true);
 B->SetMassOverrideInKg(NAME_None,.4f,true);
 B->SetLinearDamping(.08f);
 B->SetAngularDamping(1.2f);   // rolls to a stop instead of forever
 B->SetPhysicsLinearVelocity(Velocity);
 B->SetPhysicsAngularVelocityInDegrees(FMath::VRand()*720);
 if(Thrower) B->IgnoreActorWhenMoving(Thrower,true);

 // What you see: a dark canister with a glowing band, its own scale (the root is scaled).
 for(UStaticMeshComponent* V:{G->Can.Get(),G->Band.Get()}){
  V->SetStaticMesh(Cyl);
  V->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  V->SetUsingAbsoluteScale(true);
  V->SetCastShadow(true);
 }
 G->Can->SetWorldScale3D(FVector(.07f,.07f,.13f));
 G->Can->SetMaterial(0,Tinted(G,FLinearColor(.05f,.055f,.06f),.8f,.35f,0));
 G->Band->SetWorldScale3D(FVector(.074f,.074f,.025f));
 G->Band->SetMaterial(0,Tinted(G,C,0,.2f,1));
 G->Band->SetCastShadow(false);
 G->Glow->SetIntensityUnits(ELightUnits::Candelas);
 G->Glow->SetIntensity(6);
 G->Glow->SetAttenuationRadius(120);
 G->Glow->SetLightColor(C);
 G->Glow->SetCastShadows(false);
 return G;
}

void AZSGrenade::Tick(float Dt){
 Super::Tick(Dt);
 Age+=Dt;
 if(bPopped){
  if(Age>ZSVfxRules::FSmoke::Seconds+1) Destroy();
  return;
 }
 const FVector At=GetActorLocation();
 const float Speed=Body->GetPhysicsLinearVelocity().Size();
 Glow->SetIntensity(6+4*FMath::Sin(Age*18));
 Trail+=Dt;
 if(Speed>150&&Trail>.016f){Trail=0; if(AZSVfx* V=AZSVfx::Get(this)) V->GrenadeTrail(At,KindColor(Kind)*3);}
 // Fell out of the world: give up quietly.
 if(At.Z<-5000||Age>6){Destroy(); return;}
 // Smoke pops when it settles (or after 3 s); the flash on a short fuse, wherever it is.
 const bool bGo=Kind==EZSGrenade::Flash?Age>=ZSVfxRules::FFlash::Fuse:(Age>1.f&&Speed<35)||Age>3.f;
 if(bGo) Pop();
}

void AZSGrenade::Pop(){
 bPopped=true;
 const FVector At=GetActorLocation();
 AZSVfx* V=AZSVfx::Get(this);
 if(Kind==EZSGrenade::Smoke){
  if(V) V->StartSmoke(At);
  // The spent canister stays, hissing at the bottom of the cloud.
  Glow->SetIntensity(0);
  ZSAudio::EchoForm(this,At);  // stand-in hiss until the smoke gets its own sound
  return;
 }
 // Flash: gone in a burst of light; blinds whoever sees it.
 if(V) V->FlashPop(At);
 ZSAudio::EchoShatter(this,At);  // stand-in bang until the flash gets its own sound
 SetActorHiddenInGame(true);
 Body->SetSimulatePhysics(false);
 Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 UWorld* W=GetWorld();
 auto Seen=[&](const FVector& Eye,AActor* Who){
  if(AZSVfx::BlocksSight(this,At,Eye)) return false;
  FCollisionQueryParams Q(TEXT("ZSFlash"),false,this);
  Q.AddIgnoredActor(Who);
  return !W->LineTraceTestByChannel(At,Eye,ECC_Visibility,Q);
 };
 using ZSVfxRules::FFlash;
 if(AZSMode* M=AZSMode::Find(this)) if(AZSRunner* P=M->Player){  // the player on this machine (online too)
  const FVector Eye=P->EyeLocation();
  const FVector To=(At-Eye);
  const FVector Look=P->GetControlRotation().Vector();
  const float Amount=FFlash::Amount(float(Look|To.GetSafeNormal()),To.Size(),Seen(Eye,P));
  if(Amount>0) if(UZSScreenFx* S=P->FindComponentByClass<UZSScreenFx>()) S->Flashed(Amount);
 }
 for(TActorIterator<AZSSentinel> It(W);It;++It){
  AZSSentinel* B=*It;
  if(B->IsDown()) continue;
  const FVector Eye=B->GetActorLocation()+FVector(0,0,60);
  const FVector To=At-Eye;
  const float Amount=FFlash::Amount(float(-B->GetActorForwardVector()|To.GetSafeNormal()),To.Size(),Seen(Eye,B));
  AZSVfx::Blind(B,FFlash::Seconds(Amount));
 }
}
