#pragma once
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "ZSViewWeapon.generated.h"

class AZSRunner;
class UCameraComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class USkeletalMeshComponent;
class UPrimitiveComponent;
class UAnimSequence;

// First-person view model for the AK-9 Vermillion, the default primary rifle (weapon slot 2).
//
// Loads the imported mesh /Game/Weapons/Vermillion/SM_AK9_Vermillion (see
// Tools/Vermillion/README.md for the one-time import), fits it to rifle size in front of the
// camera and animates it procedurally: idle sway, look sway, walk bob, sprint tilt, aim down
// sights (right mouse), recoil on every shot, a reload dip, an inspect spin (Y key), a draw
// that brings the gun up from below the screen on every swap, a float while airborne and a
// dip on landing.
//
// When Unreal's first-person arms and a rifle have been brought in (ZSAssets, see
// Tools/FreeAssets), the player sees real arms holding that rifle instead, playing their idle,
// fire and reload animations on top of the same procedural sway, bob, recoil and aim. Console:
// zs.vm.Arms 0 goes back to the floating Vermillion; zs.arms.Yaw / zs.arms.Offset fix the
// arms if they come in turned or too high.
// It only reads the player's state (Slot, Cool, Loading); damage, ammo and fire rate stay in
// AZSRunner and ZSWeapons, unchanged.
//
// The mesh is aligned automatically from its bounds. If an imported model comes in turned
// the wrong way, fix it live with the console: zs.vm.Yaw 180 (muzzle backwards),
// zs.vm.Roll 180 (upside down), zs.vm.Pitch, and zs.vm.Offset X Y Z / zs.vm.Length.
UCLASS()
class UZSViewWeapon : public USceneComponent {
 GENERATED_BODY()
public:
 UZSViewWeapon();

 // Adds the view model under the camera. Returns false (and adds nothing) when the mesh
 // asset hasn't been imported yet, so the caller can keep its stand-in.
 static UZSViewWeapon* Attach(AZSRunner* Runner,UCameraComponent* Camera);

 virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction) override;

 // World position of the muzzle, for tracers.
 FVector MuzzleWorld() const;

 // Weapon this model belongs to (id in ZSWeapons::List): the Gold Striker (formerly the AK-9 Vermillion).
 int32 WeaponSlot=4;
 USceneComponent* GlovePivot() const {return Pivot.Get();}

 // Gold Striker (Tools/GoldStriker/README.md); the old Vermillion is the fallback if it is not imported yet.
 static constexpr const TCHAR* MeshPath=TEXT("/Game/Weapons/GoldStriker/SM_GoldStriker.SM_GoldStriker");
 static constexpr const TCHAR* FallbackMeshPath=TEXT("/Game/Weapons/Vermillion/SM_AK9_Vermillion.SM_AK9_Vermillion");

private:
 void Fit();
 bool BuildArms(AZSRunner* Runner);
 void FitArms();
 void PlayArms(UAnimSequence* Anim,bool bLoop);

 UPROPERTY() TObjectPtr<USkeletalMeshComponent> Arms;
 UPROPERTY() TObjectPtr<UPrimitiveComponent> ArmsRifle;
 UPROPERTY() TObjectPtr<UAnimSequence> ArmsPlaying;
 int32 ArmsFitIn=-1;        // frames until the arms are fitted (needs one evaluated pose)
 float ArmsOneShot=0;
 bool bWasReloading=false;
 FVector AppliedArmsOffset=FVector(1e9);
 float AppliedArmsYaw=1e9;

 UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
 UPROPERTY() TObjectPtr<USceneComponent> Pivot;    // animated: sway, recoil, reload, inspect
 UPROPERTY() TObjectPtr<UPointLightComponent> Flash;

 FVector MuzzleLocal=FVector::ZeroVector;  // muzzle, in Pivot space
 FVector SightLocal=FVector::ZeroVector;   // aim point (red-dot window centre, or top of the receiver), Pivot space
 float SightRearX=0;                       // rear edge of the optic along the barrel, Pivot space
 bool bOptic=false;                        // SightLocal is a real optic: aim through it, not over it
 FRotator LastControl=FRotator::ZeroRotator;
 FVector2D Sway=FVector2D::ZeroVector;
 float Time=0, Aim=0, Kick=0, KickRoll=0, Bob=0, Sprint=0, Reload=0, Inspect=-1, FlashLeft=0;
 FVector Carry=FVector::ZeroVector;
 float Pace=0;
 // Equip: 1 when the gun is drawn, easing to 0 as it rises into place from below the screen.
 float Equip=0;
 // Landing dip (damped spring, cm) and how airborne the gun looks (0..1, floats up a little).
 float Land=0, LandVel=0, Air=0, FallZ=0;
 bool bWasGrounded=true;
 float LastCool=0;
 FRotator AppliedFix=FRotator(1000,0,0);   // last orientation fix applied (forces first Fit)
 FVector AppliedOffset=FVector(1e9);
 float AppliedLength=-1;
 FString AppliedSight;
};
