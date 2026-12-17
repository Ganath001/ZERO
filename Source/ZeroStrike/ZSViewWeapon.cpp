#include "ZSViewWeapon.h"
#include "ZSForms.h"
#include "ZSRunner.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "ZSAssets.h"

namespace {
 TAutoConsoleVariable<float> CVarYaw(TEXT("zs.vm.Yaw"),0,TEXT("Extra yaw (degrees) applied to the rifle view model. 180 if the muzzle points backwards."));
 TAutoConsoleVariable<float> CVarPitch(TEXT("zs.vm.Pitch"),0,TEXT("Extra pitch (degrees) applied to the rifle view model."));
 TAutoConsoleVariable<float> CVarRoll(TEXT("zs.vm.Roll"),0,TEXT("Extra roll (degrees) applied to the rifle view model. 180 if it is upside down."));
 TAutoConsoleVariable<float> CVarLength(TEXT("zs.vm.Length"),64,TEXT("Length of the rifle view model in cm."));
 TAutoConsoleVariable<int32> CVarArms(TEXT("zs.vm.Arms"),1,TEXT("1: real first-person arms holding the imported rifle (when imported). 0: the floating Vermillion. Restart Play."));
 TAutoConsoleVariable<float> CVarArmsYaw(TEXT("zs.arms.Yaw"),-90,TEXT("Yaw (degrees) applied to the first-person arms mesh. Try 90 or 0 if the arms point the wrong way."));
 TAutoConsoleVariable<FString> CVarArmsOffset(TEXT("zs.arms.Offset"),TEXT("0 0 0"),TEXT("Extra offset of the first-person arms: forward right up, in cm."));
 // Where the right hand's grip sits, relative to the hip centre (forward, right, up), in cm.
 const FVector HandTarget(-6,0,-6);
 TAutoConsoleVariable<FString> CVarSight(TEXT("zs.vm.Sight"),TEXT(""),TEXT("Optic aim point as fractions of the view model's half size: forward right up (e.g. \"-0.02 0.12 0.87\"). Empty: the Gold Striker's red dot."));
 TAutoConsoleVariable<float> CVarEyeRelief(TEXT("zs.vm.EyeRelief"),12,TEXT("Distance (cm) from the eye to the back of the optic while aiming down sights."));
 // Gold Striker red dot (Tools/GoldStriker/build_goldstriker.py, optic hood window centre at
 // schematic u=689 v=29, hood rear u=708), as fractions of the fitted mesh's half size.
 const FVector GoldStrikerSight(-.0192f,.1208f,.8719f);
 const float GoldStrikerSightRear=-.0497f;
 TAutoConsoleVariable<FString> CVarOffset(TEXT("zs.vm.Offset"),TEXT("0 0 0"),TEXT("Extra hip offset of the rifle view model: forward right up, in cm."));

 // Where the middle of the rifle sits at the hip, in camera space (forward, right, up).
 const FVector HipCenter(48,13.5,-12.5);

 FVector ParseOffset(){
  TArray<FString> P; CVarOffset.GetValueOnGameThread().ParseIntoArrayWS(P);
  FVector V=FVector::ZeroVector;
  for(int32 i=0;i<FMath::Min(3,P.Num());i++) V[i]=FCString::Atof(*P[i]);
  return V;
 }
 FVector ParseVec(const FString& Text){
  TArray<FString> P; Text.ParseIntoArrayWS(P);
  FVector V=FVector::ZeroVector;
  for(int32 i=0;i<FMath::Min(3,P.Num());i++) V[i]=FCString::Atof(*P[i]);
  return V;
 }
 const TCHAR* HandBones[]={TEXT("hand_r"),TEXT("mixamorig:RightHand"),TEXT("RightHand"),TEXT("Hand_R")};
 const TCHAR* MuzzleSockets[]={TEXT("Muzzle"),TEXT("MuzzleFlash"),TEXT("Muzzle_Socket"),TEXT("muzzle"),TEXT("SOCKET_Muzzle")};
}

UZSViewWeapon::UZSViewWeapon(){
 PrimaryComponentTick.bCanEverTick=true;
 PrimaryComponentTick.TickGroup=TG_PostPhysics;
}

UZSViewWeapon* UZSViewWeapon::Attach(AZSRunner* Runner,UCameraComponent* Camera){
 if(!Runner||!Camera) return nullptr;
 // The Gold Striker has its own fitted view model; the generic arms rifle is only used without it.
 UStaticMesh* Asset=LoadObject<UStaticMesh>(nullptr,MeshPath,nullptr,LOAD_NoWarn|LOAD_Quiet);
 if(!Asset&&CVarArms.GetValueOnGameThread()&&ZSAssets::Arms().Mesh&&ZSAssets::Rifle()){
  auto* VW=NewObject<UZSViewWeapon>(Runner,TEXT("ArmsViewModel"));
  Runner->AddInstanceComponent(VW);
  VW->SetupAttachment(Camera);
  VW->RegisterComponent();
  if(VW->BuildArms(Runner)) return VW;
  VW->DestroyComponent();
 }
 if(!Asset) Asset=LoadObject<UStaticMesh>(nullptr,FallbackMeshPath,nullptr,LOAD_NoWarn|LOAD_Quiet);
 if(!Asset){
  UE_LOG(LogTemp,Warning,TEXT("Gold Striker mesh not imported yet (%s). Using the stand-in. See Tools/GoldStriker/README.md."),MeshPath);
  return nullptr;
 }
 auto* VW=NewObject<UZSViewWeapon>(Runner,TEXT("VermillionViewModel"));
 Runner->AddInstanceComponent(VW);
 VW->SetupAttachment(Camera);
 VW->RegisterComponent();

 VW->Pivot=NewObject<USceneComponent>(Runner,TEXT("VermillionPivot"));
 Runner->AddInstanceComponent(VW->Pivot);
 VW->Pivot->SetupAttachment(VW);
 VW->Pivot->RegisterComponent();

 VW->Mesh=NewObject<UStaticMeshComponent>(Runner,TEXT("VermillionMesh"));
 Runner->AddInstanceComponent(VW->Mesh);
 VW->Mesh->SetupAttachment(VW->Pivot);
 VW->Mesh->bDisallowNanite=true; // Use the conventional mesh with first-person materials.
 VW->Mesh->SetStaticMesh(Asset);
 VW->Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 VW->Mesh->SetCastShadow(false);
 VW->Mesh->bOnlyOwnerSee=true;
 VW->Mesh->RegisterComponent();
 ZSAttachGloves(Runner,VW->Pivot,false);
 // Per-slot dynamic instances so firing can brighten the veins ("ShotBoost", if the material has it).
 for(int32 i=0;i<VW->Mesh->GetNumMaterials();i++)
  if(UMaterialInterface* M=VW->Mesh->GetMaterial(i)) VW->Mesh->SetMaterial(i,UMaterialInstanceDynamic::Create(M,VW));

 VW->Flash=NewObject<UPointLightComponent>(Runner,TEXT("VermillionFlash"));
 Runner->AddInstanceComponent(VW->Flash);
 VW->Flash->SetupAttachment(VW->Pivot);
 VW->Flash->SetLightColor(FLinearColor(1.f,.66f,.25f));
 VW->Flash->SetAttenuationRadius(420);
 VW->Flash->SetIntensity(0);
 VW->Flash->SetCastShadows(false);
 VW->Flash->RegisterComponent();

 VW->AddTickPrerequisiteActor(Runner);   // read Cool/Loading after the runner updated them
 VW->LastCool=Runner->Cool;
 VW->Fit();
 return VW;
}

// Turns the imported mesh so its muzzle points forward and its top up, scales it to rifle
// length and centres it on the pivot. Works from the mesh bounds alone, so it does not depend
// on which axis convention the importer used: the longest axis is the barrel, the shortest is
// across, the remaining one is up. The origin sits near the grip, so the muzzle is the far end
// of the long axis and the magazine side (the far end of the up axis) is down.
void UZSViewWeapon::Fit(){
 if(!Mesh||!Mesh->GetStaticMesh()) return;
 const FBox B=Mesh->GetStaticMesh()->GetBoundingBox();
 const FVector E=B.GetSize();
 int32 L=0; for(int32 i=1;i<3;i++) if(E[i]>E[L]) L=i;
 int32 Th=(L+1)%3; for(int32 i=0;i<3;i++) if(i!=L&&E[i]<E[Th]) Th=i;
 const int32 U=3-L-Th;
 FVector Fwd=FVector::ZeroVector, Up=FVector::ZeroVector;
 Fwd[L]=FMath::Abs(B.Max[L])>=FMath::Abs(B.Min[L])?1:-1;
 Up[U]=FMath::Abs(B.Min[U])>=FMath::Abs(B.Max[U])?1:-1;
 const FQuat Base=FRotationMatrix::MakeFromXZ(Fwd,Up).ToQuat().Inverse();

 AppliedFix=FRotator(CVarPitch.GetValueOnGameThread(),CVarYaw.GetValueOnGameThread(),CVarRoll.GetValueOnGameThread());
 AppliedOffset=ParseOffset();
 AppliedLength=FMath::Max(10.f,CVarLength.GetValueOnGameThread());
 const FQuat Q=AppliedFix.Quaternion()*Base;
 const float S=AppliedLength/FMath::Max(1.f,E[L]);

 FBox R(ForceInit);
 for(int32 i=0;i<8;i++){
  FVector C((i&1)?B.Max.X:B.Min.X,(i&2)?B.Max.Y:B.Min.Y,(i&4)?B.Max.Z:B.Min.Z);
  R+=Q.RotateVector(C*S);
 }
 const FVector Mid=R.GetCenter(), Half=R.GetExtent();
 Mesh->SetRelativeScale3D(FVector(S));
 Mesh->SetRelativeRotation(Q);
 Mesh->SetRelativeLocation(-Mid);
 MuzzleLocal=FVector(Half.X+1.5f,0,Half.Z*.35f);
 SightLocal=FVector(-Half.X*.15f,0,Half.Z*.62f);
 SightRearX=SightLocal.X;
 bOptic=false;
 const FString SightText=CVarSight.GetValueOnGameThread();
 const bool bGoldStriker=Mesh->GetStaticMesh()->GetPathName()==MeshPath;
 if(bGoldStriker||!SightText.IsEmpty()){
  const FVector F=SightText.IsEmpty()?GoldStrikerSight:ParseVec(SightText);
  SightLocal=F*Half;
  SightRearX=(SightText.IsEmpty()?GoldStrikerSightRear:F.X-.03f)*Half.X;
  bOptic=true;
 }
 AppliedSight=SightText;
 Flash->SetRelativeLocation(MuzzleLocal);
}

bool UZSViewWeapon::BuildArms(AZSRunner* Runner){
 const ZSAssets::FCharacter& A=ZSAssets::Arms();
 Pivot=NewObject<USceneComponent>(Runner,TEXT("ArmsPivot"));
 Runner->AddInstanceComponent(Pivot);
 Pivot->SetupAttachment(this);
 Pivot->RegisterComponent();

 Arms=NewObject<USkeletalMeshComponent>(Runner,TEXT("FirstPersonArms"));
 Runner->AddInstanceComponent(Arms);
 Arms->SetupAttachment(Pivot);
 Arms->SetSkeletalMeshAsset(A.Mesh);
 Arms->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Arms->SetCastShadow(false);
 Arms->bOnlyOwnerSee=true;
 Arms->SetAnimationMode(EAnimationMode::AnimationSingleNode);
 Arms->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
 Arms->RegisterComponent();
 ArmsRifle=Cast<UPrimitiveComponent>(ZSAssets::AttachRifle(Arms,true));
 if(!ArmsRifle){Arms->DestroyComponent(); Arms=nullptr; return false;}
 PlayArms(A.Get(ZSAssets::EAnim::Idle),true);

 Flash=NewObject<UPointLightComponent>(Runner,TEXT("ArmsFlash"));
 Runner->AddInstanceComponent(Flash);
 Flash->SetupAttachment(Pivot);
 Flash->SetLightColor(FLinearColor(1.f,.75f,.45f));
 Flash->SetAttenuationRadius(420);
 Flash->SetIntensity(0);
 Flash->SetCastShadows(false);
 Flash->RegisterComponent();

 AddTickPrerequisiteActor(Runner);
 LastCool=Runner->Cool;
 ArmsFitIn=2;   // wait for an evaluated pose before measuring the hand
 // Rough first placement so the first frames aren't wildly off.
 Arms->SetRelativeRotation(FRotator(0,CVarArmsYaw.GetValueOnGameThread(),0));
 Arms->SetRelativeLocation(FVector(-20,0,-150));
 return true;
}

void UZSViewWeapon::PlayArms(UAnimSequence* Anim,bool bLoop){
 if(!Arms||!Anim) return;
 if(Anim!=ArmsPlaying||!bLoop) Arms->PlayAnimation(Anim,bLoop);
 ArmsPlaying=Anim;
}

// Places the arms so the right hand sits at HandTarget in pivot space; the rifle follows the
// hand. Works from the evaluated pose, so it doesn't depend on how the mesh was authored.
void UZSViewWeapon::FitArms(){
 if(!Arms||!Pivot) return;
 AppliedArmsYaw=CVarArmsYaw.GetValueOnGameThread();
 AppliedArmsOffset=ParseVec(CVarArmsOffset.GetValueOnGameThread());
 FName Hand=NAME_None;
 for(const TCHAR* B:HandBones) if(Arms->GetBoneIndex(B)!=INDEX_NONE) {Hand=B; break;}
 const FQuat Q=FRotator(0,AppliedArmsYaw,0).Quaternion();
 FVector HandMesh=FVector::ZeroVector;
 if(Hand!=NAME_None) HandMesh=Arms->GetSocketTransform(Hand,RTS_Component).GetLocation();
 Arms->SetRelativeRotation(Q);
 Arms->SetRelativeLocation(HandTarget+AppliedArmsOffset-Q.RotateVector(HandMesh*Arms->GetRelativeScale3D()));
 Arms->UpdateComponentToWorld();
 if(ArmsRifle) ArmsRifle->UpdateComponentToWorld();
 // Muzzle and sight, in pivot space, from the rifle's socket or its bounds.
 const FTransform ToPivot=Pivot->GetComponentTransform();
 if(ArmsRifle){
  const FBoxSphereBounds RB=ArmsRifle->CalcBounds(ArmsRifle->GetComponentTransform().GetRelativeTransform(ToPivot));
  const FBox Box=RB.GetBox();
  MuzzleLocal=FVector(Box.Max.X+1.5f,Box.GetCenter().Y,Box.GetCenter().Z+Box.GetExtent().Z*.35f);
  for(const TCHAR* S:MuzzleSockets) if(ArmsRifle->DoesSocketExist(S)){
   MuzzleLocal=ToPivot.InverseTransformPosition(ArmsRifle->GetSocketLocation(S)); break;
  }
  SightLocal=FVector(Box.GetCenter().X,Box.GetCenter().Y,Box.Max.Z);
 }
 Flash->SetRelativeLocation(MuzzleLocal);
}

FVector UZSViewWeapon::MuzzleWorld() const{
 return Pivot?Pivot->GetComponentTransform().TransformPosition(MuzzleLocal):GetComponentLocation();
}

void UZSViewWeapon::TickComponent(float Dt,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction){
 Super::TickComponent(Dt,TickType,ThisTickFunction);
 auto* Runner=Cast<AZSRunner>(GetOwner());
 if(!Runner||(!Mesh&&!Arms)||!Pivot) return;
 Dt=FMath::Min(Dt,.05f);

 if(Arms){
  if(ArmsFitIn>0&&--ArmsFitIn==0) FitArms();
  else if(ArmsFitIn==0&&(CVarArmsYaw.GetValueOnGameThread()!=AppliedArmsYaw||ParseVec(CVarArmsOffset.GetValueOnGameThread())!=AppliedArmsOffset)) FitArms();
 }else if(FRotator(CVarPitch.GetValueOnGameThread(),CVarYaw.GetValueOnGameThread(),CVarRoll.GetValueOnGameThread())!=AppliedFix
  ||ParseOffset()!=AppliedOffset||CVarLength.GetValueOnGameThread()!=AppliedLength
  ||CVarSight.GetValueOnGameThread()!=AppliedSight) Fit();

 const bool Shown=Runner->Weapon()==WeaponSlot;
 USceneComponent* Shape=Arms?static_cast<USceneComponent*>(Arms):static_cast<USceneComponent*>(Mesh);
 if(Shape->IsVisible()!=Shown){
  Pivot->SetVisibility(Shown,true);
  Inspect=-1; Reload=Kick=0;
  if(Shown) Equip=1;            // draw: rise up from below the screen
  if(Arms&&Shown) ArmsFitIn=2;  // measure the hand again in the current pose
 }
 const bool Fired=Runner->Cool>LastCool+.01f;
 LastCool=Runner->Cool;
 if(!Shown){Flash->SetIntensity(0); return;}

 auto* P=Cast<APlayerController>(Runner->GetController());
 const bool AimDown=P&&P->IsInputKeyDown(EKeys::RightMouseButton);
 const bool Sprinting=P&&P->IsInputKeyDown(EKeys::LeftShift)&&!AimDown&&Runner->GetVelocity().Size2D()>500;
 const bool Reloading=Runner->Loading>0;
 Time+=Dt;

 // Look sway: the rifle lags a little behind the camera.
 const FRotator Control=P?P->GetControlRotation():FRotator::ZeroRotator;
 const FRotator Delta=(Control-LastControl).GetNormalized();
 LastControl=Control;
 const FVector2D SwayTarget(FMath::Clamp(Delta.Yaw/Dt*.012f,-4.f,4.f),FMath::Clamp(Delta.Pitch/Dt*.012f,-4.f,4.f));
 Sway=FMath::Vector2DInterpTo(Sway,SwayTarget,Dt,9.f);

 Aim=FMath::FInterpTo(Aim,AimDown&&!Reloading?1.f:0.f,Dt,13.f);
 Sprint=FMath::FInterpTo(Sprint,Sprinting?1.f:0.f,Dt,8.f);
 Reload=FMath::FInterpTo(Reload,Reloading?1.f:0.f,Dt,9.f);

 if(Arms){
  const ZSAssets::FCharacter& A=ZSAssets::Arms();
  ArmsOneShot-=Dt;
  if(Reloading&&!bWasReloading&&A.Get(ZSAssets::EAnim::Reload)){
   PlayArms(A.Get(ZSAssets::EAnim::Reload),false);
   ArmsOneShot=A.Get(ZSAssets::EAnim::Reload)->GetPlayLength();
  }else if(Fired&&!Reloading&&A.Get(ZSAssets::EAnim::Fire)){
   PlayArms(A.Get(ZSAssets::EAnim::Fire),false);
   ArmsOneShot=FMath::Min(.35f,A.Get(ZSAssets::EAnim::Fire)->GetPlayLength());
  }else if(ArmsOneShot<=0) PlayArms(A.Get(ZSAssets::EAnim::Idle),true);
  bWasReloading=Reloading;
 }
 if(Fired){
  Kick=FMath::Min(Kick+.75f,1.4f);
  KickRoll=FMath::FRandRange(-1.f,1.f);
  FlashLeft=.045f;
  Inspect=-1;
 }
 Kick*=FMath::Exp(-13.f*Dt);
 FlashLeft-=Dt;
 Flash->SetIntensity(FlashLeft>0?9000.f:0.f);

 // Inspect on Y: a slow turn toward the player to show the dragon side, then back.
 if(P&&P->WasInputKeyJustPressed(EKeys::Y)&&Inspect<0&&!Reloading&&!AimDown) Inspect=0;
 if(Inspect>=0){
  if(AimDown||Reloading) Inspect=-1;
  else if((Inspect+=Dt/2.6f)>=1) Inspect=-1;
 }
 const float In=Inspect>=0?FMath::Sin(PI*FMath::Min(1.f,Inspect*1.25f)):0.f;

 const float Speed=Runner->GetVelocity().Size2D();
 const bool Grounded=Runner->GetCharacterMovement()->IsMovingOnGround();

 // Draw: about 0.45 s from below the screen, fast at first and settling softly.
 Equip=FMath::Max(0.f,Equip-Dt/.45f);
 const float Draw=Equip*Equip*Equip;   // ease-out as it reaches the hip
 // Airborne: the gun lags a little upward while you rise and fall.
 if(!Grounded) FallZ=FMath::Max(FallZ,float(-Runner->GetVelocity().Z));
 else if(!bWasGrounded){LandVel-=FMath::Clamp(FallZ*.045f,6.f,40.f); FallZ=0;}
 bWasGrounded=Grounded;
 Air+=((Grounded?0.f:1.f)-Air)*(1.f-FMath::Exp(-10.f*Dt));
 {
  // Landing: critically damped spring, closed form so it never bounces at low FPS.
  const float Omega=14.f, Decay=FMath::Exp(-Omega*Dt);
  const float Travel=(LandVel+Omega*Land)*Dt;
  Land=FMath::Clamp((Land+Travel)*Decay,-6.f,2.f);
  LandVel=(LandVel-Omega*Travel)*Decay;
 }
 // Body-relative carry follows real motion, including sideways and backward steps.
 const FVector V=FRotator(0,Runner->GetControlRotation().Yaw,0).UnrotateVector(Runner->GetVelocity());
 const FVector TargetCarry=V.GetClampedToMaxSize(600.)/560.;
 Carry+=(TargetCarry-Carry)*(1.f-FMath::Exp(-10.f*Dt));
 Pace+=((Grounded?FMath::Clamp(Speed/560.f,0.f,1.f):0.f)-Pace)*(1.f-FMath::Exp(-14.f*Dt));
 if(Grounded) Bob+=Dt*FMath::Min(Speed,600.f)*PI/190.f;
 const float Walk=Pace;

 // Hip position, then aim: put the sight on the screen centre line. With an optic the eye
 // looks straight through the window centre from EyeRelief behind it; iron sights sit just
 // under the line of sight.
 const FVector Hip=HipCenter+AppliedOffset;
 const FVector Ads=bOptic
  ?FVector(CVarEyeRelief.GetValueOnGameThread()-SightRearX,-SightLocal.Y,-SightLocal.Z)
  :FVector(Hip.X-6,-SightLocal.Y,-SightLocal.Z-1.6f);
 FVector Loc=FMath::Lerp(Hip,Ads,Aim);
 const float Loose=1-.8f*Aim;
 Loc+=FVector(-.9*Carry.X,-1.65*Carry.Y,-.95*Walk-1.3*Carry.Z)*Loose;
 Loc+=FVector(.2f*FMath::Sin(2*Bob),FMath::Cos(Bob)*.8f,-FMath::Cos(2*Bob)*.42f)*Walk*Loose;
 Loc+=FVector(0,-Sway.X*.9f,-Sway.Y*.6f)*Loose;
 Loc+=FVector(0,0,FMath::Sin(Time*1.3f)*.18f)*Loose;
 Loc+=FVector(-3.4f*Kick,0,.5f*Kick*(1-.5f*Aim));
 Loc+=FVector(-2,2.5f,-10)*Reload;
 Loc+=FVector(-4,4,-4)*Sprint;
 Loc+=FVector(-8,-6,2)*In;
 Loc+=FVector(-6,3,-26)*Draw;
 Loc+=FVector(0,0,1.4f*Air+Land)*Loose;

 FRotator Rot(0,0,0);
 Rot.Pitch=Kick*(4.5f-2.5f*Aim)-Reload*12-Sprint*14+In*8+Sway.Y*.8f*Loose-Draw*38+(Land*.9f-Air*1.5f)*Loose;
 Rot.Yaw=Sway.X*1.4f*Loose+Sprint*32+In*-58;
 Rot.Yaw-=1.7f*Carry.Y*Loose;
 Rot.Roll=-2.8f*Carry.Y*Loose+KickRoll*Kick*2.f-Reload*38-Sprint*10+In*28+FMath::Sin(Bob)*1.2f*Walk*Loose-Draw*24;
 Pivot->SetRelativeLocationAndRotation(Loc,Rot);

 // Veins flare on each shot, if the imported material exposes ShotBoost.
 if(Mesh) for(int32 i=0;i<Mesh->GetNumMaterials();i++)
  if(auto* M=Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(i))) M->SetScalarParameterValue(TEXT("ShotBoost"),FMath::Min(1.f,Kick));
}
