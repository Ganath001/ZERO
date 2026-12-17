#include "ZSSentinel.h"
#include "ZSNet.h"
#include "ZSForms.h"
#include "ZSArena.h"
#include "ZSLights.h"
#include "ZSMode.h"
#include "ZSRunner.h"
#include "ZSTactics.h"
#include "ZSSplit.h"
#include "ZSAudio.h"
#include "ZSVfx.h"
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

#include "ZSOperatives.h"
#include "Materials/MaterialInterface.h"

namespace {
 TAutoConsoleVariable<float> CVarEnemyYaw(TEXT("zs.enemy.Yaw"),90,TEXT("Yaw (degrees) that turns the enemy soldier mesh to face where the bot faces. Try -90 or 0 if they walk sideways or backwards; restart Play."));
 TAutoConsoleVariable<float> CVarEnemyHeight(TEXT("zs.enemy.Height"),180,TEXT("Height of the enemy soldier mesh in cm; restart Play."));
 TAutoConsoleVariable<int32> CVarEnemyReal(TEXT("zs.enemy.Real"),1,TEXT("1: use the imported animated soldier when it exists. 0: the code-built body."));
 TAutoConsoleVariable<int32> CVarRagdoll(TEXT("zs.vfx.Ragdoll"),1,TEXT("1: killed soldiers go limp and fall with the shot (physics ragdoll). 0: they play the death animation."));
}

AZSSentinel::AZSSentinel(const FObjectInitializer& ObjectInitializer):Super(ObjectInitializer){
 PrimaryActorTick.bCanEverTick=true;
}

void AZSSentinel::ResetForRound(){
 Tags.Remove(FName(TEXT("ZS.LocalElimination")));
 Life=100; Attack=1+Index*.3f;
 EndRagdoll();
 DeadFor=-1; OneShot=0; Playing=nullptr;
 SetActorLocation(ZSArena::SentinelStart(Index));
 GetRootComponent()->SetVisibility(true,true);
 SetActorEnableCollision(true);
 bHunting=bHasLastSeen=false; Held=0; Repath=0; Route.Reset();
 if(UZSSplit* S=UZSSplit::Of(this)) S->ResetRound();
}

void AZSSentinel::NetDeactivate(){
 EndRagdoll();
 Life=0; DeadFor=-1; OneShot=0;
 SetActorEnableCollision(false);
 GetRootComponent()->SetVisibility(false,true);
}

bool AZSSentinel::TakeShot(int32 Damage,const FVector& ImpactPoint,bool bPractice,const FVector& ShotDir){
 if(IsDown()) return false;
 Life-=Damage*(ImpactPoint.Z>HeadHeight?2:1);
 if(bPractice) Life=100;  // practice targets never go down
 else{bHunting=true;}     // getting shot gives the bot a reason to move
 // Killed with its second body standing: it warps into that body (ZSSplit.h) and fights on.
 if(Life<=0&&!bPractice) if(UZSSplit* S=UZSSplit::Of(this)) if(const int32 Arrive=S->EscapeDeath()){Life=Arrive; return false;}
 if(Life>0) return false;
 if(StartRagdoll(ImpactPoint,ShotDir)){DeadFor=0; return true;}
 SetActorEnableCollision(false);
 if(Soldier&&ZSAssets::Enemy().Get(ZSAssets::EAnim::Death)){
  // Fall down first; AnimateSkeletal hides the body a few seconds later.
  DeadFor=0;
  PlayAnim(ZSAssets::Enemy().Get(ZSAssets::EAnim::Death),false);
 }else GetRootComponent()->SetVisibility(false,true);
 return true;
}

bool AZSSentinel::StartRagdoll(const FVector& ImpactPoint,const FVector& ShotDir){
 if(!CVarRagdoll.GetValueOnGameThread()||!Soldier||!Soldier->GetPhysicsAsset()) return false;
 // Only the hidden hit box stops colliding (turning the whole actor's collision off would drop
 // the ragdoll through the floor).
 UStaticMeshComponent* Box=GetStaticMeshComponent();
 BoxCollision=Box->GetCollisionEnabled();
 Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 SoldierRest=Soldier->GetRelativeTransform();
 Soldier->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
 Soldier->SetCollisionProfileName(TEXT("Ragdoll"));
 Soldier->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);        // you can walk through it
 Soldier->SetCollisionResponseToChannel(ECC_Visibility,ECR_Ignore);  // and shoot past it
 Soldier->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
 Soldier->SetAllBodiesSimulatePhysics(true);
 Soldier->SetSimulatePhysics(true);
 Soldier->WakeAllRigidBodies();
 // Carry the walk, then throw it with the shot: a shove for the whole body, a harder one where
 // the bullet hit.
 const FVector Dir=ShotDir.IsNearlyZero()?FVector::ZeroVector:ShotDir.GetSafeNormal();
 Soldier->SetAllPhysicsLinearVelocity(GaitVelocity+Dir*180+FVector(0,0,60));
 const FName Bone=Soldier->FindClosestBone(ImpactPoint);
 if(Bone!=NAME_None) Soldier->AddImpulse(Dir*650,Bone,true);
 bRagdoll=true;
 return true;
}

void AZSSentinel::EndRagdoll(){
 if(!bRagdoll||!Soldier) return;
 bRagdoll=false;
 Soldier->SetSimulatePhysics(false);
 Soldier->SetAllBodiesSimulatePhysics(false);
 Soldier->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Soldier->AttachToComponent(GetRootComponent(),FAttachmentTransformRules::KeepRelativeTransform);
 Soldier->SetRelativeLocationAndRotation(SoldierRest.GetLocation(),SoldierRest.GetRotation());
 GetStaticMeshComponent()->SetCollisionEnabled(BoxCollision);
}

bool AZSSentinel::CanSee(const FVector& Eye) const {
 FVector Origin=GetActorLocation()+FVector(0,0,60);
 double D=FVector::Dist2D(Origin,Eye);
 if(D>SightRange) return false;
 if(D>DarkSight&&AZSLightRig::IsDarkAt(GetWorld(),Eye)) return false;
 FCollisionQueryParams Q(NAME_None,false,this);
 if(auto* Mode=GetWorld()->GetAuthGameMode<AZSMode>()) Q.AddIgnoredActor(Mode->Player);
 if(AZSVfx::IsBlind(this)||AZSVfx::BlocksSight(this,Origin,Eye)) return false;  // flashed, or smoke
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
 if(Template && (Index==0 || Index==2 || Index==4)){
  auto* Quinn=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple"),nullptr,LOAD_NoWarn|LOAD_Quiet);
  if(Quinn && Quinn->GetSkeleton()==Model->GetSkeleton()) Model=Quinn;
 }
 bool bAzure=false; UMaterialInterface* VeilInk=nullptr;
 if(Index==0){
  auto* Veil=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/ZSModels/SK_Veil.SK_Veil"),nullptr,LOAD_Quiet|LOAD_NoWarn);
  // Lit material first (Art/Veil/import_veil.py); the old unlit one rendered her nearly black.
  auto* Ink=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ZSModels/M_VeilLit.M_VeilLit"),nullptr,LOAD_Quiet|LOAD_NoWarn);
  if(!Ink) Ink=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ZSModels/M_Azure.M_Azure"),nullptr,LOAD_Quiet|LOAD_NoWarn);
  if(Veil && Ink && Veil->GetSkeleton()==Model->GetSkeleton()){
   Model=Veil;
   VeilInk=Ink;
   bAzure=true;
   UE_LOG(LogTemp,Display,TEXT("Zero Strike: Veil Azure rig active"));
  }
 }
 Soldier->SetSkeletalMeshAsset(Model);
 if(bAzure) for(int32 Slot=0;Slot<Soldier->GetNumMaterials();++Slot) Soldier->SetMaterial(Slot,VeilInk);
 Soldier->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Soldier->SetAnimationMode(EAnimationMode::AnimationSingleNode);
 Soldier->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
 // Far or small on screen: animate at a lower rate (the engine's update rate optimisation).
 Soldier->bEnableUpdateRateOptimizations=true;
 // Size: mannequins are about 180 cm, but scale from the mesh so any soldier fits.
 const FBoxSphereBounds B=Model->GetBounds();
 const float H=FMath::Max(1.f,(float)B.BoxExtent.Z*2);
 Soldier->SetWorldScale3D(FVector(FMath::Clamp(CVarEnemyHeight.GetValueOnGameThread()/H,.01f,100.f)));
 // Feet on the floor: the hidden box is 170 cm tall with its centre 85 cm up (see BuildBody).
 const FVector Scale=GetActorScale3D();
 Soldier->SetRelativeLocation(FVector(0,0,-85/FMath::Max(.01,Scale.Z)));
 Soldier->SetRelativeRotation(FRotator(0,CVarEnemyYaw.GetValueOnGameThread(),0));
 Soldier->RegisterComponent();
 if(Template||bAzure){
  if(!bAzure) ZSOperatives::Build(Soldier,Index);
  for(const FString& Pace:{FString(TEXT("Walk")),FString(TEXT("Jog"))}){
   for(auto Dir:{TEXT("Fwd"),TEXT("Fwd_Right"),TEXT("Right"),TEXT("Bwd_Right"),TEXT("Bwd"),TEXT("Bwd_Left"),TEXT("Left"),TEXT("Fwd_Left")}){
    FString Name=TEXT("MF_Rifle_")+Pace+TEXT("_")+Dir;
    FString Path=TEXT("/Game/Mannequins/Anims/Rifle/")+Pace+TEXT("/")+Name+TEXT(".")+Name;
    auto* Clip=LoadObject<UAnimSequence>(nullptr,*Path,nullptr,LOAD_Quiet|LOAD_NoWarn);
    DirectionalClips.Add(Clip && Clip->GetSkeleton()==Model->GetSkeleton()?Clip:nullptr);
   }
  }
 }
 if(FParse::Param(FCommandLine::Get(),TEXT("ZSRosterPreview"))){
  SetActorLocation(FVector(10150,(Index-2)*95,86));
  SetActorRotation(FRotator::ZeroRotator);
  Soldier->PlayAnimation(LoadObject<UAnimSequence>(nullptr,TEXT("/Game/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle")),true);
 }else{
  ZSAssets::AttachRifle(Soldier,false);
  PlayAnim(E.Get(ZSAssets::EAnim::Idle),true);
 }
 GetStaticMeshComponent()->SetHiddenInGame(true);
 TArray<AActor*> Kids; GetAttachedActors(Kids);
 for(AActor* K:Kids) if(K) K->SetActorHiddenInGame(true);
 LastPos=GetActorLocation();
 return true;
}

void AZSSentinel::AnimateSkeletal(float Dt,float Speed){
 if(FParse::Param(FCommandLine::Get(),TEXT("ZSRosterPreview"))) return;
 using ZSAssets::EAnim;
 const ZSAssets::FCharacter& E=ZSAssets::Enemy();
 if(DeadFor>=0){
  DeadFor+=Dt;
  // A ragdoll lies there longer than the death animation does.
  if(DeadFor>(bRagdoll?7.f:3.f)&&GetRootComponent()->IsVisible()){
   GetRootComponent()->SetVisibility(false,true);
   if(bRagdoll&&Soldier) Soldier->SetVisibility(false);  // detached, so hide it on its own
  }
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
 if(IsDown()) return;  // hidden until the next round: nothing to pose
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
 if(!bBodyTried){
  bBodyTried=true;
  BuildBody();
  if(!bAlly&&!UZSNet::IsOnline(this)) UZSSplit::Attach(this);  // teammates don't body swap (nor anyone online, yet)
  // Free Roam can hide a slot before its visual components exist.
  // Reapply visibility to the newly attached meshes on this first tick.
  if(IsDown()) GetRootComponent()->SetVisibility(false,true);
 }
 AnimateBody(Dt);
 if(UZSTactics::Drive(this,Dt)) return;  // advanced AI (ZSTactics); zs.ai.Advanced 0 falls through to the basic bot below
 if(bAlly) return;  // teammates need the advanced AI
 UWorld* W=GetWorld();
 auto* Mode=W->GetAuthGameMode<AZSMode>();
 if(!Mode||!Mode->CanSentinelsAct()||!Mode->Player||IsDown()) return;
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
  Player->ReceiveHit(ShotDamage,Index+1);
  if(AZSVfx* Fx=AZSVfx::Get(this)) Fx->EnemyShot(this,-GetActorForwardVector(),Eye-FVector(0,0,25),true);
 }
}
