#include "ZSViewWeapon.h"
#include "ZSRunner.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace {
 TAutoConsoleVariable<float> CVarYaw(TEXT("zs.vm.Yaw"),0,TEXT("Extra yaw (degrees) applied to the rifle view model. 180 if the muzzle points backwards."));
 TAutoConsoleVariable<float> CVarPitch(TEXT("zs.vm.Pitch"),0,TEXT("Extra pitch (degrees) applied to the rifle view model."));
 TAutoConsoleVariable<float> CVarRoll(TEXT("zs.vm.Roll"),0,TEXT("Extra roll (degrees) applied to the rifle view model. 180 if it is upside down."));
 TAutoConsoleVariable<float> CVarLength(TEXT("zs.vm.Length"),64,TEXT("Length of the rifle view model in cm."));
 TAutoConsoleVariable<FString> CVarOffset(TEXT("zs.vm.Offset"),TEXT("0 0 0"),TEXT("Extra hip offset of the rifle view model: forward right up, in cm."));

 // Where the middle of the rifle sits at the hip, in camera space (forward, right, up).
 const FVector HipCenter(46,13.5,-15.5);

 FVector ParseOffset(){
  TArray<FString> P; CVarOffset.GetValueOnGameThread().ParseIntoArrayWS(P);
  FVector V=FVector::ZeroVector;
  for(int32 i=0;i<FMath::Min(3,P.Num());i++) V[i]=FCString::Atof(*P[i]);
  return V;
 }
}

UZSViewWeapon::UZSViewWeapon(){
 PrimaryComponentTick.bCanEverTick=true;
 PrimaryComponentTick.TickGroup=TG_PostPhysics;
}

UZSViewWeapon* UZSViewWeapon::Attach(AZSRunner* Runner,UCameraComponent* Camera){
 if(!Runner||!Camera) return nullptr;
 UStaticMesh* Asset=LoadObject<UStaticMesh>(nullptr,MeshPath,nullptr,LOAD_NoWarn|LOAD_Quiet);
 if(!Asset){
  UE_LOG(LogTemp,Warning,TEXT("Vermillion mesh not imported yet (%s). Using the stand-in. See Tools/Vermillion/README.md."),MeshPath);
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
 VW->Mesh->SetStaticMesh(Asset);
 VW->Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 VW->Mesh->SetCastShadow(false);
 VW->Mesh->bOnlyOwnerSee=true;
 VW->Mesh->RegisterComponent();
 // Per-slot dynamic instances so firing can brighten the veins ("ShotBoost", if the material has it).
 for(int32 i=0;i<VW->Mesh->GetNumMaterials();i++)
  if(UMaterialInterface* M=VW->Mesh->GetMaterial(i)) VW->Mesh->SetMaterial(i,UMaterialInstanceDynamic::Create(M,VW));

 VW->Flash=NewObject<UPointLightComponent>(Runner,TEXT("VermillionFlash"));
 Runner->AddInstanceComponent(VW->Flash);
 VW->Flash->SetupAttachment(VW->Pivot);
 VW->Flash->SetLightColor(FLinearColor(1.f,.28f,.16f));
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
 Flash->SetRelativeLocation(MuzzleLocal);
}

FVector UZSViewWeapon::MuzzleWorld() const{
 return Pivot?Pivot->GetComponentTransform().TransformPosition(MuzzleLocal):GetComponentLocation();
}

void UZSViewWeapon::TickComponent(float Dt,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction){
 Super::TickComponent(Dt,TickType,ThisTickFunction);
 auto* Runner=Cast<AZSRunner>(GetOwner());
 if(!Runner||!Mesh||!Pivot) return;
 Dt=FMath::Min(Dt,.05f);

 if(FRotator(CVarPitch.GetValueOnGameThread(),CVarYaw.GetValueOnGameThread(),CVarRoll.GetValueOnGameThread())!=AppliedFix
  ||ParseOffset()!=AppliedOffset||CVarLength.GetValueOnGameThread()!=AppliedLength) Fit();

 const bool Shown=Runner->Slot==WeaponSlot;
 if(Mesh->IsVisible()!=Shown){
  Mesh->SetVisibility(Shown);
  Inspect=-1; Reload=Kick=0;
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

 if(Fired){
  Kick=FMath::Min(Kick+.75f,1.4f);
  KickRoll=FMath::FRandRange(-1.f,1.f);
  FlashLeft=.045f;
  Inspect=-1;
 }
 Kick=FMath::FInterpTo(Kick,0,Dt,15.f);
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
 if(Grounded) Bob+=Dt*Speed*.021f;
 const float Walk=Grounded?FMath::Clamp(Speed/450.f,0.f,1.6f):0.f;

 // Hip position, then aim: put the sight on the screen centre line.
 const FVector Hip=HipCenter+AppliedOffset;
 const FVector Ads(Hip.X-6,-SightLocal.Y,-SightLocal.Z-1.6f);
 FVector Loc=FMath::Lerp(Hip,Ads,Aim);
 const float Loose=1-.8f*Aim;
 Loc+=FVector(0,FMath::Sin(Bob)*.55f,-FMath::Abs(FMath::Cos(Bob))*.5f)*Walk*Loose;
 Loc+=FVector(0,-Sway.X*.9f,-Sway.Y*.6f)*Loose;
 Loc+=FVector(0,0,FMath::Sin(Time*1.3f)*.18f)*Loose;
 Loc+=FVector(-3.4f*Kick,0,.5f*Kick*(1-.5f*Aim));
 Loc+=FVector(-2,2.5f,-10)*Reload;
 Loc+=FVector(-4,4,-4)*Sprint;
 Loc+=FVector(-8,-6,2)*In;

 FRotator Rot(0,0,0);
 Rot.Pitch=Kick*(4.5f-2.5f*Aim)-Reload*12-Sprint*14+In*8+Sway.Y*.8f*Loose;
 Rot.Yaw=Sway.X*1.4f*Loose+Sprint*32+In*-58;
 Rot.Roll=KickRoll*Kick*2.f-Reload*38-Sprint*10+In*28+FMath::Sin(Bob)*1.2f*Walk*Loose;
 Pivot->SetRelativeLocationAndRotation(Loc,Rot);

 // Veins flare on each shot, if the imported material exposes ShotBoost.
 for(int32 i=0;i<Mesh->GetNumMaterials();i++)
  if(auto* M=Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(i))) M->SetScalarParameterValue(TEXT("ShotBoost"),FMath::Min(1.f,Kick));
}
