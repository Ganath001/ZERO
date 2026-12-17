#include "ZSMovement.h"
#include "HAL/IConsoleManager.h"
#include "ZSRunner.h"

namespace {
// One saved client move, plus the walk / aim keys.
class FSavedMove_ZS : public FSavedMove_Character {
public:
 typedef FSavedMove_Character Super;
 uint8 bWalk:1;
 uint8 bAim:1;
 FSavedMove_ZS():bWalk(0),bAim(0){}
 virtual void Clear() override {Super::Clear(); bWalk=bAim=0;}
 virtual uint8 GetCompressedFlags() const override {
  uint8 F=Super::GetCompressedFlags();
  if(bWalk) F|=FLAG_Custom_0;
  if(bAim) F|=FLAG_Custom_1;
  return F;
 }
 virtual bool CanCombineWith(const FSavedMovePtr& NewMove,ACharacter* C,float MaxDelta) const override {
  const FSavedMove_ZS* N=static_cast<const FSavedMove_ZS*>(NewMove.Get());
  if(N->bWalk!=bWalk||N->bAim!=bAim) return false;
  return Super::CanCombineWith(NewMove,C,MaxDelta);
 }
 virtual void SetMoveFor(ACharacter* C,float Dt,FVector const& Accel,FNetworkPredictionData_Client_Character& Data) override {
  Super::SetMoveFor(C,Dt,Accel,Data);
  if(const UZSMovement* M=Cast<UZSMovement>(C->GetCharacterMovement())){bWalk=M->bWantsWalk; bAim=M->bWantsAim;}
 }
 virtual void PrepMoveFor(ACharacter* C) override {
  Super::PrepMoveFor(C);
  if(UZSMovement* M=Cast<UZSMovement>(C->GetCharacterMovement())){M->bWantsWalk=bWalk; M->bWantsAim=bAim;}
 }
};

class FNetworkPredictionData_Client_ZS : public FNetworkPredictionData_Client_Character {
public:
 explicit FNetworkPredictionData_Client_ZS(const UCharacterMovementComponent& M):FNetworkPredictionData_Client_Character(M){}
 virtual FSavedMovePtr AllocateNewMove() override {return FSavedMovePtr(new FSavedMove_ZS());}
};
}

// Ground response is tuned independently of camera easing.
static TAutoConsoleVariable<float> CVarFriction(TEXT("zs.move.Friction"),10.5f,
 TEXT("Ground friction: fraction of speed lost per second above the stop speed. Higher stops sooner."));
static TAutoConsoleVariable<float> CVarStopSpeed(TEXT("zs.move.StopSpeed"),320.f,
 TEXT("Below this speed (cm/s) friction removes a fixed amount per second, so slow drift ends quickly."));
static TAutoConsoleVariable<float> CVarAccel(TEXT("zs.move.Accel"),13.f,
 TEXT("Ground acceleration, in multiples of the current max speed per second. Higher is snappier."));

UZSMovement::UZSMovement(){
 MaxAcceleration=6000;            // only used to scale input; CalcVelocity below sets the real rate
 BrakingDecelerationWalking=0;    // friction below does the braking
 GroundFriction=8;
 bUseSeparateBrakingFriction=false;
 NavAgentProps.bCanCrouch=true;
 bCanWalkOffLedgesWhenCrouching=true;
 bMaintainHorizontalGroundVelocity=true;
 PerchRadiusThreshold=8;          // don't balance on the very edge of a box
}

void UZSMovement::CalcVelocity(float Dt,float Friction,bool bFluid,float BrakingDeceleration){
 if(!IsMovingOnGround()||bFluid||HasAnimRootMotion()||CurrentRootMotion.HasOverrideVelocity()||Dt<UE_SMALL_NUMBER){
  Super::CalcVelocity(Dt,Friction,bFluid,BrakingDeceleration);
  return;
 }
 FVector V(Velocity.X,Velocity.Y,0);

 // Substep long frames to keep braking and reversals consistent.
 const int32 Steps=FMath::Clamp(FMath::CeilToInt(Dt*240.f),1,32);
 const float H=Dt/Steps;
 for(int32 Step=0;Step<Steps;++Step){
  // Friction, with a floor so the last bit of speed goes away fast instead of decaying forever.
  const float Speed=V.Size();
  if(Speed>0){
   const float Control=FMath::Max(Speed,CVarStopSpeed.GetValueOnGameThread());
   const float NewSpeed=FMath::Max(0.f,Speed-Control*CVarFriction.GetValueOnGameThread()*H);
   V*=NewSpeed/Speed;
  }
 
  // Accelerate along the wished direction only up to the wished speed. Speed in other
  // directions isn't touched here, so pressing the opposite key adds to friction.
  const FVector Wish=Acceleration.GetSafeNormal2D();
  if(!Wish.IsNearlyZero()){
   const float WishSpeed=GetMaxSpeed()*FMath::Clamp(AnalogInputModifier,0.f,1.f);
   const float Add=WishSpeed-float(V|Wish);
   if(Add>0) V+=Wish*FMath::Min(Add,CVarAccel.GetValueOnGameThread()*WishSpeed*H);
  }
 }
 Velocity.X=V.X; Velocity.Y=V.Y;
}

void UZSMovement::UpdateFromCompressedFlags(uint8 Flags){
 Super::UpdateFromCompressedFlags(Flags);
 bWantsWalk=(Flags&FSavedMove_Character::FLAG_Custom_0)!=0;
 bWantsAim=(Flags&FSavedMove_Character::FLAG_Custom_1)!=0;
}

// Runs before every move, on your machine and (online) on the host replaying it, so both work
// out the same top speed.
void UZSMovement::UpdateCharacterStateBeforeMovement(float DeltaSeconds){
 Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);
 const float Aim=bWantsAim?AZSRunner::AimSpeedScale:1.f;
 MaxWalkSpeed=(bWantsWalk?AZSRunner::WalkSpeed:AZSRunner::RunSpeed)*Aim;
 MaxWalkSpeedCrouched=AZSRunner::CrouchSpeed*Aim;
}

FNetworkPredictionData_Client* UZSMovement::GetPredictionData_Client() const {
 if(!ClientPredictionData){
  UZSMovement* Self=const_cast<UZSMovement*>(this);
  Self->ClientPredictionData=new FNetworkPredictionData_Client_ZS(*this);
 }
 return ClientPredictionData;
}
