#include "ZSSentinel.h"
#include "ZSForms.h"
#include "ZSArena.h"
#include "ZSLights.h"
#include "ZSMode.h"
#include "ZSRunner.h"
#include "ZSTactics.h"
#include "ZSAudio.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "DrawDebugHelpers.h"
#include "ZSModel.h"
#include "ZSAssets.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace {
 // Swept hair shell in reference-mesh space, skinned rigidly to the head.
 void DressTemplate(USkeletalMeshComponent* Body,int32 Variant,bool Tied){
  static constexpr uint32 Dyes[]={0xc04a32,0x158888,0xd18a30,0x58549a,0x3476ad};
  auto Color=[](uint32 V){return FLinearColor::FromSRGBColor(FColor(V>>16,V>>8,V,255));};
  FLinearColor Dye=Color(Dyes[Variant%5]);
  for(int32 Slot=0;Slot<Body->GetNumMaterials();++Slot){
   if(auto* M=Body->CreateDynamicMaterialInstance(Slot)){
    M->SetVectorParameterValue(TEXT("Paint Tint"),Dye);
    M->SetVectorParameterValue(TEXT("LogoTint"),Color(0xffdfa0));
    M->SetScalarParameterValue(TEXT("MetalPaintMetallic"),.25f);
    M->SetScalarParameterValue(TEXT("MetalPaintRoughness"),.48f);
   }
  }
  const FReferenceSkeleton& Ref=Body->GetSkeletalMeshAsset()->GetRefSkeleton();
  const FName Head(TEXT("head"));
  int32 Bone=Ref.FindBoneIndex(Head);
  if(Bone==INDEX_NONE) return;
  FTransform Bind=FTransform::Identity;
  for(;Bone!=INDEX_NONE;Bone=Ref.GetParentIndex(Bone)) Bind*=Ref.GetRefBonePose()[Bone];
  AActor* Owner=Body->GetOwner();
  auto* Hair=NewObject<UProceduralMeshComponent>(Owner);
  Owner->AddInstanceComponent(Hair);
  Hair->SetupAttachment(Body,Head);
  Hair->SetRelativeTransform(FTransform(Bind.GetRotation().Inverse(),FVector::ZeroVector));
  Hair->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Hair->SetCanEverAffectNavigation(false);
  TArray<FVector> Points,Normals;
  TArray<int32> Indices;
  constexpr int Sides=40,Rows=14;
  auto Sweep=[&](FVector Center,FVector Radii,bool Cap){
   const int Base=Points.Num();
   for(int Row=0;Row<=Rows;++Row) for(int J=0;J<Sides;++J){
    const double A=2*PI*J/Sides;
    const double B=(Cap?1.72-.68*FMath::Sin(A)+.1*FMath::Cos(3*A):PI)*Row/Rows;
    const double Groove=1+.036*FMath::Cos(10*A+3*B)*FMath::Sin(B);
    FVector N(FMath::Cos(A)*FMath::Sin(B),FMath::Sin(A)*FMath::Sin(B),FMath::Cos(B));
    Points.Add(Center+Radii*N*Groove);
    Normals.Add((N/Radii).GetSafeNormal());
    if(Row){
     int P=Base+(Row-1)*Sides+J,Q=Base+(Row-1)*Sides+(J+1)%Sides;
     Indices.Append({P,Q,P+Sides,Q,Q+Sides,P+Sides});
    }
   }
  };
  constexpr uint32 HairDyes[]={0x50281c,0xa33f1d,0x302328,0xe3d1ac,0x1c283e};
  constexpr uint32 Highlights[]={0x85452b,0xe47c36,0x654036,0xffecd0,0x43547a};
  const int Style=Variant%5;
  FZSForms Locks(Owner,Body,Head);
  Locks.Mesh->SetRelativeTransform(Hair->GetRelativeTransform());
  for(int Layer=0;Layer<2;Layer++){
   for(int K=0;K<15;++K){
    if((K%4==1)!=bool(Layer)) continue;
    double X=K-7, Side=X<0?-1.:1., H=FMath::Abs(X);
    switch(Style){
     case 0: // Copper, swept high and back
      Locks.Stroke({X*1.25,7,15-H*.45},{X*1.65,14,32-H},{X*1.5-3,-10,18-H*.5},2.3,4,.12);
      break;
     case 1: // High tied tail and temple wisps
      Locks.Stroke({X,3,17},{X*1.5,-23,35-H},{X*.7+4,-19,-6+H},2.1,4.8,.16);
      if(H>5) Locks.Stroke({X,6,18},{Side*14,12,14},{Side*11,11,1+H*.5},1.7,2,.13);
      break;
     case 2: // Dense curls with a rounded crown
      for(int J=-2;J<=2;J++){
       double Z=23-H*.7-J*J*.7+FMath::Sin(double(K+J))*1.3;
       Locks.Stroke({X*1.65,J*4.,Z-6},{X*1.9+3,J*5.,Z+6},{X*1.8-1,J*5.+2,Z-1},2.6,4.7,1.7);
      }
      break;
     case 3: // Pale asymmetric bob with longer strands on one side
      Locks.Stroke({X*.6,0,18},{Side*16,X+3,26},{Side*(10+H*.6),X+3,Side>0?-5+H:2+H},2.5,4,.22);
      if(H<5) Locks.Stroke({X,4,19},{X-4,14,20},{X-7,13,11+X*.4},2.4,3,.1);
      break;
     default: // Narrow indigo crest
      Locks.Stroke({X*.55,9,15},{X*.8,6,28-H*.6},{X*.45,-13,27-H},1.6,2.5,.1);
    }
   }
   Locks.Finish(Layer?Highlights[Style]:HairDyes[Style]);
  }
  Locks.Mesh->RegisterComponent();
  Sweep(FVector(0,1,9),FVector(10.7,12.8,Tied?12:10.8),true);
  if(Variant==1){
   Sweep(FVector(0,-10,15),FVector(6.7,6.6,6.9),false);
   Sweep(FVector(0,-14,5),FVector(4.7,4.9,11),false);
  }
  Hair->CreateMeshSection(0,Points,Indices,Normals,TArray<FVector2D>(),TArray<FColor>(),TArray<FProcMeshTangent>(),false);
  if(auto* BaseMat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))){
   auto* Mat=UMaterialInstanceDynamic::Create(BaseMat,Hair);
   Mat->SetVectorParameterValue(TEXT("Color"),Color(HairDyes[Style]));
   Hair->SetMaterial(0,Mat);
  }
  // Wraparound two-tone lenses and ear cups share the head attachment.
  auto Finish=[&](int Section,uint32 Tint){
   Hair->CreateMeshSection(Section,Points,Indices,Normals,TArray<FVector2D>(),TArray<FColor>(),TArray<FProcMeshTangent>(),false);
   if(auto* Parent=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))){
    auto* M=UMaterialInstanceDynamic::Create(Parent,Hair);
    M->SetVectorParameterValue(TEXT("Color"),Color(Tint));
    Hair->SetMaterial(Section,M);
   }
   Points.Reset(); Normals.Reset(); Indices.Reset();
  };
  Points.Reset(); Normals.Reset(); Indices.Reset();
  Sweep(FVector(0,9.4,8),FVector(10.4,6.1,3.8),false);
  for(double Side:{-1.,1.}) Sweep(FVector(9.6*Side,1,6),FVector(2.3,4.2,5),false);
  Finish(1,0x18212b);
  Sweep(FVector(0,10.6,8.3),FVector(9.8,5.5,2.55),false);
  for(double Side:{-1.,1.}) Sweep(FVector(11.3*Side,1,6),FVector(1.1,3.2,3.45),false);
  constexpr uint32 Lenses[]={0xffb246,0x9effdf,0xfef4bd,0xec91bc,0x71e6de};
  Finish(2,Lenses[Style]);
  Hair->RegisterComponent();
 }
}

namespace {
 TAutoConsoleVariable<float> CVarEnemyYaw(TEXT("zs.enemy.Yaw"),90,TEXT("Yaw (degrees) that turns the enemy soldier mesh to face where the bot faces. Try -90 or 0 if they walk sideways or backwards; restart Play."));
 TAutoConsoleVariable<float> CVarEnemyHeight(TEXT("zs.enemy.Height"),180,TEXT("Height of the enemy soldier mesh in cm; restart Play."));
 TAutoConsoleVariable<int32> CVarEnemyReal(TEXT("zs.enemy.Real"),1,TEXT("1: use the imported animated soldier when it exists. 0: the code-built body."));
}

AZSSentinel::AZSSentinel(const FObjectInitializer& ObjectInitializer):Super(ObjectInitializer){
 PrimaryActorTick.bCanEverTick=true;
}

void AZSSentinel::ResetForRound(){
 Life=100; Attack=1+Index*.3f;
 DeadFor=-1; OneShot=0; Playing=nullptr;
 SetActorLocation(ZSArena::SentinelStart(Index));
 GetRootComponent()->SetVisibility(true,true);
 SetActorEnableCollision(true);
 bHunting=bHasLastSeen=false; Held=0; Repath=0; Route.Reset();
}

bool AZSSentinel::TakeShot(int32 Damage,const FVector& ImpactPoint,bool bPractice){
 if(IsDown()) return false;
 Life-=Damage*(ImpactPoint.Z>HeadHeight?2:1);
 if(bPractice) Life=100;  // practice targets never go down
 else{bHunting=true;}     // getting shot gives the bot a reason to move
 if(Life>0) return false;
 SetActorEnableCollision(false);
 if(Soldier&&ZSAssets::Enemy().Get(ZSAssets::EAnim::Death)){
  // Fall down first; AnimateSkeletal hides the body a few seconds later.
  DeadFor=0;
  PlayAnim(ZSAssets::Enemy().Get(ZSAssets::EAnim::Death),false);
 }else GetRootComponent()->SetVisibility(false,true);
 return true;
}

bool AZSSentinel::CanSee(const FVector& Eye) const {
 FVector Origin=GetActorLocation()+FVector(0,0,60);
 double D=FVector::Dist2D(Origin,Eye);
 if(D>SightRange) return false;
 if(D>DarkSight&&AZSLightRig::IsDarkAt(GetWorld(),Eye)) return false;
 FCollisionQueryParams Q(NAME_None,false,this);
 if(auto* Mode=GetWorld()->GetAuthGameMode<AZSMode>()) Q.AddIgnoredActor(Mode->Player);
 return !GetWorld()->LineTraceTestByChannel(Origin,Eye,ECC_Visibility,Q);
}

void AZSSentinel::Walk(const FVector& Move,float Dt){
 FHitResult Block;
 AddActorWorldOffset(Move*Dt,true,&Block);
 if(Block.bBlockingHit) AddActorWorldOffset(FVector::VectorPlaneProject(Move,Block.Normal)*Dt*(1-Block.Time),true);
}

void AZSSentinel::OnFired(){bFiredFlag=true;}

void AZSSentinel::PlayAnim(UAnimSequence* Anim,bool bLoop,float Rate){
 if(!Soldier||!Anim) return;
 if(Anim!=Playing){
  Soldier->PlayAnimation(Anim,bLoop);
  Playing=Anim;
 }
 Soldier->SetPlayRate(Rate);
}

bool AZSSentinel::BuildSkeletal(){
 if(!CVarEnemyReal.GetValueOnGameThread()) return false;
 const ZSAssets::FCharacter& E=ZSAssets::Enemy();
 if(!E.Mesh) return false;
 Soldier=NewObject<USkeletalMeshComponent>(this,TEXT("Soldier"));
 AddInstanceComponent(Soldier);
 Soldier->SetupAttachment(GetRootComponent());
 Soldier->SetUsingAbsoluteScale(true);
 USkeletalMesh* Model=E.Mesh;
 const bool Template=Model->GetPathName().StartsWith(TEXT("/Game/Mannequins/Meshes/"));
 if(Template && Index%2==1){
  auto* Quinn=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple"),nullptr,LOAD_NoWarn|LOAD_Quiet);
  if(Quinn && Quinn->GetSkeleton()==Model->GetSkeleton()) Model=Quinn;
 }
 Soldier->SetSkeletalMeshAsset(Model);
 Soldier->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Soldier->SetAnimationMode(EAnimationMode::AnimationSingleNode);
 Soldier->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
 // Size: mannequins are about 180 cm, but scale from the mesh so any soldier fits.
 const FBoxSphereBounds B=Model->GetBounds();
 const float H=FMath::Max(1.f,(float)B.BoxExtent.Z*2);
 Soldier->SetWorldScale3D(FVector(FMath::Clamp(CVarEnemyHeight.GetValueOnGameThread()/H,.01f,100.f)));
 // Feet on the floor: the hidden box is 170 cm tall with its centre 85 cm up (see BuildBody).
 const FVector Scale=GetActorScale3D();
 Soldier->SetRelativeLocation(FVector(0,0,-85/FMath::Max(.01,Scale.Z)));
 Soldier->SetRelativeRotation(FRotator(0,CVarEnemyYaw.GetValueOnGameThread(),0));
 Soldier->RegisterComponent();
 if(Template){
  DressTemplate(Soldier,Index,Model->GetName().Contains(TEXT("Quinn")));
  for(const FString& Pace:{FString(TEXT("Walk")),FString(TEXT("Jog"))}){
   for(auto Dir:{TEXT("Fwd"),TEXT("Fwd_Right"),TEXT("Right"),TEXT("Bwd_Right"),TEXT("Bwd"),TEXT("Bwd_Left"),TEXT("Left"),TEXT("Fwd_Left")}){
    FString Name=TEXT("MF_Rifle_")+Pace+TEXT("_")+Dir;
    FString Path=TEXT("/Game/Mannequins/Anims/Rifle/")+Pace+TEXT("/")+Name+TEXT(".")+Name;
    auto* Clip=LoadObject<UAnimSequence>(nullptr,*Path,nullptr,LOAD_Quiet|LOAD_NoWarn);
    DirectionalClips.Add(Clip && Clip->GetSkeleton()==Model->GetSkeleton()?Clip:nullptr);
   }
  }
 }
 ZSAssets::AttachRifle(Soldier,false);
 PlayAnim(E.Get(ZSAssets::EAnim::Idle),true);
 GetStaticMeshComponent()->SetHiddenInGame(true);
 TArray<AActor*> Kids; GetAttachedActors(Kids);
 for(AActor* K:Kids) if(K) K->SetActorHiddenInGame(true);
 LastPos=GetActorLocation();
 return true;
}

void AZSSentinel::AnimateSkeletal(float Dt,float Speed){
 using ZSAssets::EAnim;
 const ZSAssets::FCharacter& E=ZSAssets::Enemy();
 if(DeadFor>=0){
  DeadFor+=Dt;
  if(DeadFor>3.f&&GetRootComponent()->IsVisible()) GetRootComponent()->SetVisibility(false,true);
  return;
 }
 if(IsDown()) return;
 const bool Hit=Life<LastLife;
 LastLife=Life;
 OneShot-=Dt;
 if(Hit&&E.Get(EAnim::Hit)){
  PlayAnim(E.Get(EAnim::Hit),false); Playing=nullptr;  // allow re-trigger
  OneShot=FMath::Min(.45f,E.Get(EAnim::Hit)->GetPlayLength());
 }else if(bFiredFlag&&Speed<60&&OneShot<=0&&E.Get(EAnim::Fire)){
  PlayAnim(E.Get(EAnim::Fire),false); Playing=nullptr;
  OneShot=FMath::Min(.5f,E.Get(EAnim::Fire)->GetPlayLength());
 }
 bFiredFlag=false;
 if(OneShot>0) return;
 // Locomotion. Play rate follows speed against each clip's natural pace, so feet don't slide.
 UAnimSequence* Run=E.Get(EAnim::Run);
 UAnimSequence* Walk=E.Get(EAnim::Walk)?E.Get(EAnim::Walk):Run;
 // The sentinels face local -X. Preserve the step across clip switches.
 if(DirectionalClips.Num()==16 && GaitVelocity.Size2D()>22){
  FVector V=GetActorRotation().UnrotateVector(-GaitVelocity);
  int32 Dir=(FMath::RoundToInt(FMath::Atan2(V.Y,V.X)*4/PI)+8)%8;
  bJogging=GaitVelocity.Size2D()>(bJogging?230:275);
  if(auto* Clip=DirectionalClips[Dir+(bJogging?8:0)].Get()){
   bool Change=Playing && Playing!=Clip && Playing!=E.Get(EAnim::Idle);
   float Progress=Change?Soldier->GetPosition()/FMath::Max(.01f,Playing->GetPlayLength()):0;
   PlayAnim(Clip,true,FMath::Clamp(float(GaitVelocity.Size2D())/(bJogging?400.f:170.f),.55f,1.55f));
   if(Change) Soldier->SetPosition(Progress*Clip->GetPlayLength(),false);
   return;
  }
 }
 if(Speed>260&&Run) PlayAnim(Run,true,FMath::Clamp(Speed/400.f,.7f,1.4f));
 else if(Speed>25&&Walk) PlayAnim(Walk,true,FMath::Clamp(Speed/(Walk==Run?400.f:170.f),.6f,1.6f));
 else PlayAnim(E.Get(EAnim::Idle),true);
}

void AZSSentinel::BuildBody(){
 if(BuildSkeletal()) return;
 const FZSModelData* Data=ZSModel::Load(TEXT("Sentinel.zsm"));
 if(!Data) return;  // keep the box
 Body=NewObject<USceneComponent>(this,TEXT("Body"));
 AddInstanceComponent(Body);
 Body->SetupAttachment(GetRootComponent());
 Body->SetUsingAbsoluteScale(true);
 // The actor is a 170 cm tall box scaled from a 100 cm cube with its centre 85 cm up; the model's
 // feet are at its origin. Relative offsets are scaled by the actor's scale, so undo that.
 const FVector Scale=GetActorScale3D();
 Body->SetRelativeLocation(FVector(0,0,-85/FMath::Max(.01,Scale.Z)));
 Body->RegisterComponent();
 for(USceneComponent* J:ZSModel::Spawn(this,Body,*Data,true,TEXT("Body"))) Joints.Add(J);
 JPelvis=Data->FindPart(TEXT("Pelvis")); JTorso=Data->FindPart(TEXT("Torso")); JHead=Data->FindPart(TEXT("Head"));
 JThigh[0]=Data->FindPart(TEXT("ThighR")); JThigh[1]=Data->FindPart(TEXT("ThighL"));
 JShin[0]=Data->FindPart(TEXT("ShinR")); JShin[1]=Data->FindPart(TEXT("ShinL"));
 if(Joints.IsValidIndex(JPelvis)) PelvisRest=Joints[JPelvis]->GetRelativeLocation();
 // Hide the placeholder box and its visor; the box keeps its collision.
 GetStaticMeshComponent()->SetHiddenInGame(true);
 TArray<AActor*> Kids; GetAttachedActors(Kids);
 for(AActor* K:Kids) if(K) K->SetActorHiddenInGame(true);
 LastPos=GetActorLocation();
}

// The model faces -X. A positive pitch swings a hanging limb's end toward +X (backwards).
void AZSSentinel::AnimateBody(float Dt){
 if((!Body&&!Soldier)||Dt<=0) return;
 const FVector Pos=GetActorLocation();
 const float Speed=FMath::Min(600.f,(float)FVector::Dist2D(Pos,LastPos)/Dt);
 const FVector Displacement=Pos-LastPos;
 if(Displacement.Size2D()>120) GaitVelocity=FVector::ZeroVector;
 else GaitVelocity+=((Displacement/FMath::Max(Dt,.001f))-GaitVelocity)*(1.f-FMath::Exp(-18.f*Dt));
 LastPos=Pos;
 if(Soldier){AnimateSkeletal(Dt,Speed); return;}
 AnimTime+=Dt;
 Stride=FMath::FInterpTo(Stride,FMath::Clamp(Speed/300.f,0.f,1.f),Dt,6.f);
 Phase+=Dt*Speed*.035f;
 if(Life<LastLife) Flinch=1;
 LastLife=Life;
 Flinch=FMath::FInterpTo(Flinch,0,Dt,7.f);

 auto Set=[this](int32 J,const FRotator& R){ if(Joints.IsValidIndex(J)) Joints[J]->SetRelativeRotation(R); };
 const float Breathe=FMath::Sin(AnimTime*1.7f+Index);
 for(int32 Side=0;Side<2;Side++){
  const float P=Phase+Side*PI;
  Set(JThigh[Side],FRotator(-28*Stride*FMath::Sin(P),0,0));
  Set(JShin[Side],FRotator(38*Stride*FMath::Max(0.f,FMath::Sin(P-.7f)),0,0));
 }
 if(Joints.IsValidIndex(JPelvis))
  Joints[JPelvis]->SetRelativeLocation(PelvisRest-FVector(0,0,1.6f*Stride*FMath::Abs(FMath::Cos(Phase))));
 Set(JTorso,FRotator(5*Stride+.8f*Breathe-14*Flinch,4*Stride*FMath::Sin(Phase),0));
 Set(JHead,FRotator(-2*Stride+.6f*Breathe+6*Flinch,-3*Stride*FMath::Sin(Phase),0));
}

void AZSSentinel::Tick(float Dt){
 Super::Tick(Dt);
 if(!bBodyTried){bBodyTried=true; BuildBody();}
 AnimateBody(Dt);
 if(UZSTactics::Drive(this,Dt)) return;  // advanced AI (ZSTactics); zs.ai.Advanced 0 falls through to the basic bot below
 UWorld* W=GetWorld();
 auto* Mode=W->GetAuthGameMode<AZSMode>();
 if(!Mode||!Mode->IsRoundLive()||!Mode->Player||IsDown()) return;
 AZSRunner* Player=Mode->Player;
 FVector Eye=Player->EyeLocation();
 FVector Pos=GetActorLocation();
 bool Sees=CanSee(Eye);
 auto Face=[&](const FVector& At){
  FVector Dir=(At-Pos).GetSafeNormal2D();
  if(!Dir.IsNearlyZero()) SetActorRotation(FRotator(0,Dir.Rotation().Yaw+180,0));
 };

 if(Sees){
  // Fight: face the player, close in, and strafe.
  bHunting=true; bHasLastSeen=true; LastSeen=Eye; Route.Reset(); Repath=0;
  Face(Eye);
  FVector Delta=Eye-Pos;
  FVector Dir=Delta.GetSafeNormal2D(), Side(-Dir.Y,Dir.X,0);
  bool Close=Delta.Size2D()<=StopDistance;
  FVector Move=Dir*(Close?0.:FightSpeed)+Side*(110.*FMath::Sin(Mode->Clock*1.6+Index));
  Walk(Move,Dt);
 }else{
  // Hold the post for a while, staggered per bot, then hunt.
  Held+=Dt;
  if(Held>HoldSeconds+Index*7) bHunting=true;
  if(bHunting){
   // Head for where the player was last seen; once there, or if never seen, go for the player.
   FVector Goal=bHasLastSeen?LastSeen:Player->GetActorLocation();
   if(bHasLastSeen&&FVector::Dist2D(Pos,LastSeen)<150) bHasLastSeen=false;
   Repath-=Dt;
   if(Repath<=0||Route.Num()==0){
    ZSArena::FindPath(Pos,Goal,Route);
    Repath=.6f+Index*.07f;  // staggered so bots don't all search on the same frame
   }
   // Drop route points already reached, and skip ahead whenever a later point is in a straight line.
   while(Route.Num()>1&&(FVector::Dist2D(Pos,Route[0])<90||ZSArena::IsWalkableLine(Pos,Route[1]))) Route.RemoveAt(0);
   if(Route.Num()){
    FVector Dir=(Route[0]-Pos).GetSafeNormal2D();
    Face(Pos+Dir*100);
    Walk(Dir*HuntSpeed,Dt);
   }
  }
 }

 // Fire if the player is in sight.
 Attack-=Dt;
 if(Sees&&Attack<=0){
  Attack=FMath::FRandRange(.95f,1.8f);
  FVector Origin=GetActorLocation()+FVector(0,0,60);
  ZSAudio::EnemyShot(this,Origin);
  OnFired();
  Player->ReceiveHit(ShotDamage);
  DrawDebugLine(W,Origin,Eye-FVector(0,0,25),FColor::Red,false,.12f,0,2);
 }
}
