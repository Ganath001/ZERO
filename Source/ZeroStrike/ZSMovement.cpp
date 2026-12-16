#include "ZSMovement.h"
#include "HAL/IConsoleManager.h"

// Defaults give, at the 560 cm/s run speed: 0 to 95% speed in ~0.19 s, release-to-stop in
// ~0.22 s, counter-strafe-to-stop in ~0.08 s.
static TAutoConsoleVariable<float> CVarFriction(TEXT("zs.move.Friction"),8.f,
 TEXT("Ground friction: fraction of speed lost per second above the stop speed. Higher stops sooner."));
static TAutoConsoleVariable<float> CVarStopSpeed(TEXT("zs.move.StopSpeed"),250.f,
 TEXT("Below this speed (cm/s) friction removes a fixed amount per second, so slow drift ends quickly."));
static TAutoConsoleVariable<float> CVarAccel(TEXT("zs.move.Accel"),10.f,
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

 // Friction, with a floor so the last bit of speed goes away fast instead of decaying forever.
 const float Speed=V.Size();
 if(Speed>0){
  const float Control=FMath::Max(Speed,CVarStopSpeed.GetValueOnGameThread());
  const float NewSpeed=FMath::Max(0.f,Speed-Control*CVarFriction.GetValueOnGameThread()*Dt);
  V*=NewSpeed/Speed;
 }

 // Accelerate along the wished direction only up to the wished speed. Speed in other
 // directions isn't touched here, so pressing the opposite key adds to friction.
 const FVector Wish=Acceleration.GetSafeNormal2D();
 if(!Wish.IsNearlyZero()){
  const float WishSpeed=GetMaxSpeed()*FMath::Clamp(AnalogInputModifier,0.f,1.f);
  const float Add=WishSpeed-float(V|Wish);
  if(Add>0) V+=Wish*FMath::Min(Add,CVarAccel.GetValueOnGameThread()*WishSpeed*Dt);
 }

 Velocity.X=V.X; Velocity.Y=V.Y;
}
