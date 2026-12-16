#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "ZSWeapons.h"
#include "ZSArena.h"
#include "ZSRunner.generated.h"

class UCameraComponent;
class UZSViewWeapon;
class USceneComponent;

// The player: look, movement, dash, weapon switching, reloading and shooting.
// Ground movement physics are in UZSMovement; this class reads keys and drives the camera feel
// (crouch height, step bob, landing dip, strafe lean), footsteps and movement inaccuracy.
UCLASS()
class AZSRunner : public ACharacter {
 GENERATED_BODY()
public:
 AZSRunner(const FObjectInitializer& ObjectInitializer);
 virtual void BeginPlay() override;
 virtual void Tick(float DeltaSeconds) override;
 virtual void OnStartCrouch(float HalfHeightAdjust,float ScaledHalfHeightAdjust) override;
 virtual void OnEndCrouch(float HalfHeightAdjust,float ScaledHalfHeightAdjust) override;
 // Allows jumping while crouched (crouch-jumps reach higher ledges).
 virtual bool CanJumpInternal_Implementation() const override;

 // Back to the spawn point with full health and full magazines.
 void ResetForRound();
 // Called by a sentinel's shot.
 void ReceiveHit(int32 Damage);
 FVector EyeLocation() const;

 UPROPERTY() TObjectPtr<UCameraComponent> View;
 // AK-9 Vermillion first-person model; null until the mesh is imported (then the stand-in shows).
 UPROPERTY() TObjectPtr<UZSViewWeapon> ViewWeapon;
 // Holds the stand-in rifle so it can sway; unused once the Vermillion mesh is imported.
 UPROPERTY() TObjectPtr<USceneComponent> Hands;

 FVector Spawn=ZSArena::PlayerStart;  // where ResetForRound puts the player (the Range moves it)
 int32 HP=100;
 int32 Slot=1;                       // index into ZSWeapons::List
 int32 Rounds[ZSWeapons::Count]={};  // ammo left in each magazine
 float Cool=0;      // seconds until the current weapon can fire again
 float Loading=0;   // seconds of reload left, 0 when not reloading
 float DashWait=0;  // seconds until Q dash is ready
 float HitFlash=0;  // HUD hit marker timer
 float HurtFlash=0; // HUD damage flash timer
 bool bWasFalling=false;  // for the landing sound
 float FallSpeed=0;        // fastest downward speed this fall, cm/s
 float Spread=0;           // current movement inaccuracy, degrees (0 = first shot goes where you aim)

 static constexpr float DashCooldown=3;
 // Speeds in cm/s. Shift walks (silent, more accurate), Ctrl or C crouches, right mouse aims.
 static constexpr float RunSpeed=560, WalkSpeed=300, CrouchSpeed=220, AimSpeedScale=.76f;
 // Below this speed every weapon is fully accurate (about a third of a run, as in CS).
 static constexpr float AccurateSpeed=190;
 // Eye height above the feet, cm.
 static constexpr float StandEye=168, CrouchEye=116;
 // Movement above this speed makes footsteps that you and the sentinels hear.
 static constexpr float LoudSpeed=WalkSpeed+60;

private:
 void UpdateCamera(float Dt,const FRotator& Look);
 float CamZ=0;              // camera height relative to the capsule centre, smoothed
 float StepPhase=0;         // advances by pi per footstep
 float BobAmount=0, Lean=0; // smoothed 0..1 bob strength and strafe lean (degrees)
 float Dip=0, DipVel=0;     // landing dip spring, cm
 FRotator LastLook=FRotator::ZeroRotator;
 FVector2D HandSway=FVector2D::ZeroVector;
};
