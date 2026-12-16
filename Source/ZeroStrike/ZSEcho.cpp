#include "ZSEcho.h"
#include "ZSSplit.h"
#include "ZSAssets.h"
#include "ZSAudio.h"
#include "ZSRunner.h"
#include "ZSSentinel.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/Package.h"

namespace {
constexpr float FlightDt=1.f/60;      // fixed flight step: the arc preview and the throw match
constexpr float Bounce=.38f;          // speed kept bouncing off a wall
constexpr int32 MaxBounces=4;
constexpr float AuraCandela=5.f;      // standing body 2: a faint violet glow at its feet

UStaticMesh* Shape(const TCHAR* Name){
 return LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"),Name,Name));
}

float EaseOutBack(float X){
 X=FMath::Clamp(X,0.f,1.f);
 const float C1=1.70158f, C3=C1+1;
 return 1+C3*FMath::Pow(X-1,3)+C1*FMath::Pow(X-1,2);
}

// One fixed step of a thrown orb. Returns 0 still flying, 1 hit a floor (Floor set), 2 gone.
int32 StepFlight(UWorld* W,const FCollisionQueryParams& Q,FVector& Pos,FVector& Vel,int32& Bounces,FVector& Floor){
 Vel.Z-=AZSEcho::Gravity*FlightDt;
 const FVector Next=Pos+Vel*FlightDt;
 FHitResult H;
 if(!W->SweepSingleByChannel(H,Pos,Next,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeSphere(AZSEcho::OrbRadius),Q)){
  Pos=Next;
  return Pos.Z<-5000?2:0;  // fell out of the map
 }
 Pos=H.Location+H.ImpactNormal*.5f;
 if(H.ImpactNormal.Z>.7f){Floor=H.ImpactPoint; return 1;}
 // Wall or ceiling: bounce off, losing most of the speed.
 Vel=Vel.MirrorByVector(H.ImpactNormal)*Bounce;
 return ++Bounces>MaxBounces&&Vel.Size()<60?2:0;
}
}

// ---------------------------------------------------------------------------------------------
// Look

FLinearColor ZSEchoLook::Violet(){return FLinearColor(.55f,.18f,1.f);}

UMaterialInstanceDynamic* ZSEchoLook::GlowMaterial(UObject* Outer,const FLinearColor& Color,float Strength){
 static UMaterialInterface* Lit=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ZS/Materials/M_ZS_Lit.M_ZS_Lit"),nullptr,LOAD_NoWarn|LOAD_Quiet);
 static UMaterialInterface* Basic=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 UMaterialInstanceDynamic* D=nullptr;
 if(Lit){
  D=UMaterialInstanceDynamic::Create(Lit,Outer);
  D->SetVectorParameterValue(TEXT("BaseColor"),Color*.2f);
  D->SetVectorParameterValue(TEXT("Emissive"),Color*Strength);
  D->SetScalarParameterValue(TEXT("Roughness"),.3f);
  D->SetScalarParameterValue(TEXT("Pulse"),0.f);
 }else if(Basic){
  D=UMaterialInstanceDynamic::Create(Basic,Outer);
  D->SetVectorParameterValue(TEXT("Color"),Strength>0?Color:Color*.2f);
 }
 return D;
}

// ---------------------------------------------------------------------------------------------
// AZSEcho

AZSEcho::AZSEcho(){
 PrimaryActorTick.bCanEverTick=true;
 FeetRoot=CreateDefaultSubobject<USceneComponent>(TEXT("Feet"));
 SetRootComponent(FeetRoot);
 Capsule=CreateDefaultSubobject<UCapsuleComponent>(TEXT("Body"));
 Capsule->SetupAttachment(FeetRoot);
 // Solid like a person: blocks walking and shots (Visibility); the camera passes through.
 Capsule->SetCollisionObjectType(ECC_Pawn);
 Capsule->SetCollisionResponseToAllChannels(ECR_Block);
 Capsule->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
 Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Look=CreateDefaultSubobject<USceneComponent>(TEXT("Look"));
 Look->SetupAttachment(FeetRoot);
 Orb=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Orb"));
 Orb->SetupAttachment(FeetRoot);
 Orb->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Orb->SetCastShadow(false);
 Orb->SetVisibility(false);
 Glow=CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
 Glow->SetupAttachment(FeetRoot);
 Glow->SetIntensityUnits(ELightUnits::Candelas);
 Glow->SetLightColor(ZSEchoLook::Violet());
 Glow->SetCastShadows(false);
 Glow->SetIntensity(0);
 Glow->SetAttenuationRadius(260);
}

void AZSEcho::Init(UZSSplit* InSplit,float StandHalfHeight,float InRadius){
 OwnerSplit=InSplit;
 HalfHeight=StandHalfHeight; Radius=InRadius;
 AActor* From=InSplit?InSplit->GetOwner():nullptr;
 bEnemy=From&&From->IsA<AZSSentinel>();
 Capsule->SetCapsuleSize(Radius,HalfHeight);
 Capsule->SetRelativeLocation(FVector(0,0,HalfHeight));
 if(UStaticMesh* Sphere=Shape(TEXT("Sphere"))){
  Orb->SetStaticMesh(Sphere);
  Orb->SetRelativeScale3D(FVector(OrbRadius*2/100));
  Orb->SetMaterial(0,ZSEchoLook::GlowMaterial(this,ZSEchoLook::Violet(),18));
 }
 if(From) BuildLook(From);
 SetBodyVisible(false);
}

// Copies every visible skeletal mesh of the owner (body, attached gear) with its materials and
// its place relative to the owner's feet, so body 2 looks exactly like body 1.
void AZSEcho::BuildLook(AActor* From){
 UZSSplit* S=OwnerSplit.Get();
 const FVector FromFeet=S?S->OwnerFeet():From->GetActorLocation();
 const float FromYaw=S?S->OwnerYaw():From->GetActorRotation().Yaw;
 const FTransform Frame(FRotator(0,FromYaw,0),FromFeet);
 const bool bPlayer=From->IsA<AZSRunner>();

 TArray<USkeletalMeshComponent*> Sources; From->GetComponents<USkeletalMeshComponent>(Sources);
 TMap<USkeletalMeshComponent*,USkeletalMeshComponent*> Made;
 USkeletalMeshComponent* Main=nullptr;
 for(USkeletalMeshComponent* C:Sources){
  if(!C||!C->GetSkeletalMeshAsset()||!C->IsVisible()||C->bHiddenInGame) continue;
  // Not the player's first-person arms (they hang from the camera).
  bool bOnCamera=false;
  for(USceneComponent* P=C->GetAttachParent();P;P=P->GetAttachParent()) if(P->IsA<UCameraComponent>()){bOnCamera=true; break;}
  if(bOnCamera) continue;
  auto* N=NewObject<USkeletalMeshComponent>(this);
  N->SetupAttachment(Look);
  N->SetSkeletalMeshAsset(C->GetSkeletalMeshAsset());
  for(int32 I=0;I<C->GetNumMaterials();++I) N->SetMaterial(I,C->GetMaterial(I));
  N->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  N->SetCastShadow(true);
  FTransform Rel=C->GetComponentTransform().GetRelativeTransform(Frame);
  if(bPlayer){
   // The player's own legs sit behind the camera and squash when crouching: stand them up
   // centred on the capsule.
   Rel.SetTranslation(FVector(0,0,Rel.GetTranslation().Z));
   Rel.SetScale3D(FVector(Rel.GetScale3D().X));
  }
  N->SetRelativeTransform(Rel);
  N->RegisterComponent();
  AddInstanceComponent(N);
  Made.Add(C,N);
  Skins.Add(N);
  if(!Main) Main=N;
 }
 // Animation: the owner's own Anim Blueprint if it has one (it idles with no velocity),
 // otherwise a looping idle (the enemy's idle, the player's rifle idle, or what the owner plays).
 for(auto& Pair:Made){
  USkeletalMeshComponent* C=Pair.Key; USkeletalMeshComponent* N=Pair.Value;
  if(C->LeaderPoseComponent.IsValid()){
   if(auto* Leader=Made.FindRef(Cast<USkeletalMeshComponent>(C->LeaderPoseComponent.Get()))){N->SetLeaderPoseComponent(Leader); continue;}
  }
  if(C->GetAnimationMode()==EAnimationMode::AnimationBlueprint&&C->GetAnimClass()){N->SetAnimInstanceClass(C->GetAnimClass()); continue;}
  USkeleton* Sk=N->GetSkeletalMeshAsset()->GetSkeleton();
  UAnimSequence* Idle=nullptr;
  if(UAnimSequence* E=ZSAssets::Enemy().Get(ZSAssets::EAnim::Idle)) if(E->GetSkeleton()==Sk) Idle=E;
  if(!Idle){
   auto* M=LoadObject<UAnimSequence>(nullptr,TEXT("/Game/Mannequins/Anims/Rifle/MF_Rifle_Idle_ADS.MF_Rifle_Idle_ADS"),nullptr,LOAD_NoWarn|LOAD_Quiet);
   if(M&&M->GetSkeleton()==Sk) Idle=M;
  }
  if(!Idle) if(UAnimSingleNodeInstance* Inst=C->GetSingleNodeInstance()) Idle=Cast<UAnimSequence>(Inst->GetAnimationAsset());
  if(Idle&&!Idle->IsValidAdditive()){
   N->SetAnimationMode(EAnimationMode::AnimationSingleNode);
   N->PlayAnimation(Idle,true);
   N->SetPosition(FMath::FRand()*Idle->GetPlayLength(),false);  // not in step with body 1
  }
 }
 // The owner's rifle on the main body, as the enemies carry theirs.
 if(Main&&bEnemy) ZSAssets::AttachRifle(Main,false);
 if(!Skins.Num()) BuildStandIn();
}

// No imported character: a simple figure in the owner's colours (cylinder torso and legs, head).
void AZSEcho::BuildStandIn(){
 UStaticMesh* Cyl=Shape(TEXT("Cylinder")); UStaticMesh* Sphere=Shape(TEXT("Sphere"));
 UMaterialInterface* Basic=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 if(!Cyl||!Sphere||!Basic) return;
 const FLinearColor Suit=bEnemy?FLinearColor(.05f,.05f,.06f):FLinearColor(.06f,.18f,.21f);
 const float H=HalfHeight*2;
 auto Part=[&](UStaticMesh* M,FVector At,FVector Size,FLinearColor C){
  auto* P=NewObject<UStaticMeshComponent>(this);
  P->SetupAttachment(Look);
  P->SetStaticMesh(M);
  P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  P->SetRelativeLocation(At); P->SetRelativeScale3D(Size/100);
  auto* D=UMaterialInstanceDynamic::Create(Basic,P); D->SetVectorParameterValue(TEXT("Color"),C); P->SetMaterial(0,D);
  P->RegisterComponent(); AddInstanceComponent(P);
 };
 Part(Cyl,FVector(0,0,H*.28f),FVector(36,36,H*.52f),Suit*.7f);
 Part(Cyl,FVector(0,0,H*.66f),FVector(46,40,H*.34f),Suit);
 Part(Sphere,FVector(0,0,H*.91f),FVector(26,26,28),Suit*1.4f);
 Part(Sphere,FVector(11,0,H*.92f),FVector(10,20,7),bEnemy?FLinearColor(1,.45f,.05f):FLinearColor(.2f,.95f,.78f));
}

void AZSEcho::SetBodyVisible(bool bOn){
 Look->SetVisibility(bOn,true);
 Capsule->SetCollisionEnabled(bOn?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
}

bool AZSEcho::IsUp() const {
 const UZSSplit* S=OwnerSplit.Get();
 return S&&(S->Rules.Echo==EZSEcho::Standing||S->Rules.Echo==EZSEcho::Forming)&&DieAge<0;
}

FVector AZSEcho::EyeLocation() const {
 return GetActorLocation()+FVector(0,0,HalfHeight*2-14);
}

void AZSEcho::Launch(const FVector& Start,const FVector& Velocity,float FacingYaw){
 SetBodyVisible(false);
 DieAge=-1; FormAge=-1;
 bFlying=true; Pos=Start; Vel=Velocity; Flown=0; Bounces=0; Yaw=FacingYaw;
 SetActorLocationAndRotation(Start,FRotator(0,Yaw,0));
 Orb->SetRelativeLocation(FVector::ZeroVector);
 Orb->SetVisibility(true);
 Glow->SetRelativeLocation(FVector::ZeroVector);
 Glow->SetAttenuationRadius(380);
 Glow->SetIntensity(40);
}

void AZSEcho::TickFlight(float Dt){
 UZSSplit* S=OwnerSplit.Get();
 FCollisionQueryParams Q(SCENE_QUERY_STAT(ZSEchoFlight),false,this);
 if(S&&S->GetOwner()) Q.AddIgnoredActor(S->GetOwner());
 Flown+=Dt;
 // Fixed steps so the flight matches the aim arc exactly.
 int32 Steps=FMath::Clamp(FMath::RoundToInt(Dt/FlightDt),1,6);
 for(int32 I=0;I<Steps;++I){
  FVector Floor;
  const int32 R=StepFlight(GetWorld(),Q,Pos,Vel,Bounces,Floor);
  if(R==1){
   FVector Feet;
   bFlying=false; Orb->SetVisibility(false);
   if(FindStandSpot(Floor,Feet)){if(S) S->OnEchoLanded(Feet,Yaw);}
   else{AZSWarpBurst::Spawn(GetWorld(),Pos,.5f); Glow->SetIntensity(0); if(S) S->OnEchoFizzled();}
   return;
  }
  if(R==2||Flown>FZSSplitRules::MaxFlightSeconds){
   bFlying=false; Orb->SetVisibility(false); Glow->SetIntensity(0);
   AZSWarpBurst::Spawn(GetWorld(),Pos,.5f);
   if(S) S->OnEchoFizzled();
   return;
  }
 }
 SetActorLocation(Pos);
 // The orb spins and pulses as it flies.
 const float P=1+.15f*FMath::Sin(Flown*40);
 Orb->SetRelativeScale3D(FVector(OrbRadius*2/100*P));
 Glow->SetIntensity(36+10*FMath::Sin(Flown*40));
}

// Finds room for a standing body near Floor: the spot itself, then rings around it.
bool AZSEcho::FindStandSpot(const FVector& Floor,FVector& OutFeet) const {
 UWorld* W=GetWorld();
 FCollisionQueryParams Q(SCENE_QUERY_STAT(ZSEchoStand),false,this);
 const FCollisionShape Body=FCollisionShape::MakeCapsule(Radius,HalfHeight);
 static const float Rings[]={0,45,90,140};
 for(float R:Rings){
  const int32 Dirs=R>0?8:1;
  for(int32 D=0;D<Dirs;++D){
   const FVector Try=Floor+FRotator(0,D*45.f,0).RotateVector(FVector(R,0,0));
   FHitResult Down;
   if(!W->LineTraceSingleByChannel(Down,Try+FVector(0,0,70),Try-FVector(0,0,160),ECC_Pawn,Q)) continue;
   if(Down.ImpactNormal.Z<.7f) continue;
   const FVector Feet=Down.ImpactPoint+FVector(0,0,1);
   if(W->OverlapBlockingTestByChannel(Feet+FVector(0,0,HalfHeight+2),FQuat::Identity,ECC_Pawn,Body,Q)) continue;
   // Keep it on the thrower's side of thin walls: the spot must see the landing point.
   if(R>0&&W->LineTraceTestByChannel(Floor+FVector(0,0,30),Feet+FVector(0,0,30),ECC_Visibility,Q)) continue;
   OutFeet=Feet;
   return true;
  }
 }
 return false;
}

bool AZSEcho::PredictThrow(UWorld* World,const AActor* Ignore,const FVector& Start,const FVector& Velocity,
 TArray<FVector>& Points,FVector& Landing,float,float){
 Points.Reset();
 if(!World) return false;
 FCollisionQueryParams Q(SCENE_QUERY_STAT(ZSEchoPredict),false,Ignore);
 if(UZSSplit* S=UZSSplit::Of(Ignore)) if(S->Echo) Q.AddIgnoredActor(S->Echo);
 FVector P=Start,V=Velocity; int32 B=0;
 Points.Add(P);
 const int32 MaxSteps=int32(FZSSplitRules::MaxFlightSeconds/FlightDt);
 for(int32 I=0;I<MaxSteps;++I){
  FVector Floor;
  const int32 R=StepFlight(World,Q,P,V,B,Floor);
  if(I%2==0||R) Points.Add(P);
  if(R==2) return false;
  if(R==1){
   // Where it hits the floor; a real landing nudges the body aside if there's no room.
   Landing=Floor;
   return true;
  }
 }
 return false;
}

void AZSEcho::FormAt(const FVector& Feet,float FacingYaw){
 bFlying=false; Orb->SetVisibility(false);
 Yaw=FacingYaw; DieAge=-1; FormAge=0;
 SetActorLocationAndRotation(Feet,FRotator(0,Yaw,0));
 SetBodyVisible(true);
 Look->SetRelativeScale3D(FVector(.05f,.05f,1));
 Glow->SetRelativeLocation(FVector(0,0,HalfHeight));
 Glow->SetAttenuationRadius(420);
 AZSWarpBurst::Spawn(GetWorld(),Feet+FVector(0,0,HalfHeight),.8f);
 ZSAudio::EchoForm(this,Feet+FVector(0,0,HalfHeight));
}

void AZSEcho::StandAt(const FVector& Feet,float FacingYaw){
 Yaw=FacingYaw;
 SetActorLocationAndRotation(Feet,FRotator(0,Yaw,0));
 // A short re-form shimmer: the body you left steps out of the rift.
 FormAge=FZSSplitRules::FormSeconds*.45f;
 Look->SetRelativeScale3D(FVector(.4f,.4f,1));
}

void AZSEcho::Vanish(bool bDied){
 bFlying=false; Orb->SetVisibility(false);
 if(bDied&&Look->IsVisible()){
  DieAge=0;  // squeezes into the rift, then hides (Tick)
  Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  AZSWarpBurst::Spawn(GetWorld(),GetActorLocation()+FVector(0,0,HalfHeight),1.2f,true);
  ZSAudio::EchoShatter(this,GetActorLocation()+FVector(0,0,HalfHeight));
 }else{
  DieAge=-1; FormAge=-1;
  SetBodyVisible(false);
  Glow->SetIntensity(0);
 }
}

bool AZSEcho::TakeShot(int32 Damage,const FVector& ImpactPoint){
 UZSSplit* S=OwnerSplit.Get();
 if(!S||!IsUp()) return false;
 const bool bHead=ImpactPoint.Z>GetActorLocation().Z+HalfHeight*2-30;
 // A hit makes the body flinch: a quick squash of its outline.
 Breath=1;
 if(!S->Rules.EchoHurt(Damage*(bHead?2:1))) return false;
 S->OnEchoKilled();
 return true;
}

void AZSEcho::Tick(float Dt){
 Super::Tick(Dt);
 if(bFlying){TickFlight(Dt); return;}
 if(DieAge>=0){
  DieAge+=Dt;
  const float U=FMath::Clamp(DieAge/.3f,0.f,1.f);
  Look->SetRelativeScale3D(FVector(FMath::Max(.02f,1-U),FMath::Max(.02f,1-U),1+.15f*U));
  Glow->SetIntensity(300*(1-U));
  if(U>=1){DieAge=-1; SetBodyVisible(false); Glow->SetIntensity(0); Look->SetRelativeScale3D(FVector(1));}
  return;
 }
 if(!Look->IsVisible()) return;
 if(FormAge>=0){
  // Materialising: the body opens out of a thin violet slit, with a flash that settles into
  // the faint aura.
  FormAge+=Dt;
  const float U=FMath::Clamp(FormAge/FZSSplitRules::FormSeconds,0.f,1.f);
  const float Open=FMath::Max(.05f,EaseOutBack(U));
  Look->SetRelativeScale3D(FVector(Open,Open,1));
  Glow->SetIntensity(FMath::Lerp(420.f,AuraCandela,U));
  if(U>=1){FormAge=-1; Look->SetRelativeScale3D(FVector(1));}
  return;
 }
 // Standing: a faint breathing aura, and a flinch when shot.
 const float T=GetWorld()->GetTimeSeconds();
 Glow->SetIntensity(AuraCandela*(1+.3f*FMath::Sin(T*2.4f))+60*Breath);
 if(Breath>0){
  Breath=FMath::Max(0.f,Breath-Dt*6);
  const float F=1-.06f*Breath;
  Look->SetRelativeScale3D(FVector(F,F,1));
 }
}

// ---------------------------------------------------------------------------------------------
// AZSWarpBurst

AZSWarpBurst::AZSWarpBurst(){
 PrimaryActorTick.bCanEverTick=true;
 SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
 Light=CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
 Light->SetupAttachment(GetRootComponent());
 Light->SetIntensityUnits(ELightUnits::Candelas);
 Light->SetCastShadows(false);
 Light->SetIntensity(0);
 Shell=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shell"));
 Shell->SetupAttachment(GetRootComponent());
 Core=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Core"));
 Core->SetupAttachment(GetRootComponent());
 for(UStaticMeshComponent* C:{Shell.Get(),Core.Get()}){
  C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  C->SetCastShadow(false);
 }
}

void AZSWarpBurst::Spawn(UWorld* World,const FVector& At,float InStrength,bool bRed){
 if(!World) return;
 FActorSpawnParameters P; P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto* B=World->SpawnActor<AZSWarpBurst>(At,FRotator::ZeroRotator,P);
 if(!B) return;
 B->Strength=InStrength;
 B->Life=.45f+.15f*InStrength;
 B->Color=bRed?FLinearColor(1.f,.12f,.35f):ZSEchoLook::Violet();
 B->Light->SetLightColor(B->Color);
 B->Light->SetAttenuationRadius(500+300*InStrength);
 if(UStaticMesh* Sphere=Shape(TEXT("Sphere"))){
  B->Shell->SetStaticMesh(Sphere);
  B->Core->SetStaticMesh(Sphere);
  // The rift: a dark void bubble with a bright core, like a tear in space.
  B->ShellMat=ZSEchoLook::GlowMaterial(B,FLinearColor(.06f,.01f,.14f),.6f);
  B->Shell->SetMaterial(0,B->ShellMat);
  B->Core->SetMaterial(0,ZSEchoLook::GlowMaterial(B,B->Color,40));
 }
 B->Shell->SetRelativeScale3D(FVector(.01f));
 B->Core->SetRelativeScale3D(FVector(.01f));
}

void AZSWarpBurst::Tick(float Dt){
 Super::Tick(Dt);
 Age+=Dt;
 const float U=FMath::Clamp(Age/Life,0.f,1.f);
 // Swells fast, then collapses to a point.
 const float Swell=FMath::Sin(PI*FMath::Pow(U,.6f));
 Shell->SetRelativeScale3D(FVector(FMath::Max(.01f,1.1f*Strength*Swell)));
 Core->SetRelativeScale3D(FVector(FMath::Max(.01f,.22f*Strength*Swell*(1-U))));
 Light->SetIntensity(900*Strength*(1-U)*(1-U));
 if(U>=1) Destroy();
}
