#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "ZSWeapons.h"
#include "ZSArena.h"
#include "ZSRunner.generated.h"

class UCameraComponent;
class UZSViewWeapon;

// The player: look, movement, dash, weapon switching, reloading and shooting.
UCLASS()
class AZSRunner : public ACharacter {
 GENERATED_BODY()
public:
 AZSRunner();
 virtual void BeginPlay() override;
 virtual void Tick(float DeltaSeconds) override;

 // Back to the spawn point with full health and full magazines.
 void ResetForRound();
 // Called by a sentinel's shot.
 void ReceiveHit(int32 Damage);
 FVector EyeLocation() const;

 UPROPERTY() TObjectPtr<UCameraComponent> View;
 // AK-9 Vermillion first-person model; null until the mesh is imported (then the stand-in shows).
 UPROPERTY() TObjectPtr<UZSViewWeapon> ViewWeapon;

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

 static constexpr float DashCooldown=3;
};
