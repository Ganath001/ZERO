#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ZSEcho.generated.h"

class UCapsuleComponent;
class UPointLightComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UZSSplit;

// Body 2 (the "echo") of a player or a sentinel: see ZSSplitRules.h for the rules and ZSSplit.h
// for who drives it. It looks exactly like its owner (the owner's skeletal meshes and materials
// are copied when it's made), stands with an idle animation, blocks shots, and takes damage.
//
// The actor's location is the body's FEET, so either body can step into the other's spot
// whatever its collision shape: the owner arrives at Feet + its own standing height.
//
// While thrown it is a small glowing violet orb flying a grenade arc (bounces off walls, lands
// on floors). On landing it materialises: the body fades in from a violet shimmer and a burst
// of light. When it dies it shatters in a violet flash.
UCLASS()
class AZSEcho : public AActor {
 GENERATED_BODY()
public:
 AZSEcho();
 virtual void Tick(float DeltaSeconds) override;

 // Makes the body for Owner (copying its look). Hidden until thrown or placed.
 void Init(UZSSplit* InSplit,float StandHalfHeight,float Radius);

 // Thrown: an orb flies from Start with Velocity. Calls UZSSplit::OnEchoLanded or OnEchoFizzled.
 void Launch(const FVector& Start,const FVector& Velocity,float FacingYaw);
 // Placed directly (bots, and the landing of a throw): starts materialising at Feet.
 void FormAt(const FVector& Feet,float FacingYaw);
 // Moves the standing body (a swap: it takes the spot of the body you left).
 void StandAt(const FVector& Feet,float FacingYaw);
 // Gone: shatter (bDied) or just vanish (round reset).
 void Vanish(bool bDied);

 // Shot by an enemy. Returns true if this shot killed it. Head hits count double.
 bool TakeShot(int32 Damage,const FVector& ImpactPoint);
 bool IsUp() const;
 bool IsEnemyOfPlayer() const {return bEnemy;}
 FVector Feet() const {return GetActorLocation();}
 FVector EyeLocation() const;
 float Facing() const {return Yaw;}
 UZSSplit* Split() const {return OwnerSplit.Get();}

 // Predicts a throw for the aim arc: fills Points (world) and returns true with Landing (feet)
 // if it lands somewhere a body fits.
 static bool PredictThrow(UWorld* World,const AActor* Ignore,const FVector& Start,const FVector& Velocity,
  TArray<FVector>& Points,FVector& Landing,float StandHalfHeight,float Radius);
 static constexpr float Gravity=980.f;
 static constexpr float OrbRadius=12.f;

 UPROPERTY() TObjectPtr<USceneComponent> FeetRoot;
 UPROPERTY() TObjectPtr<UCapsuleComponent> Capsule;
 UPROPERTY() TObjectPtr<USceneComponent> Look;      // everything visible of the body hangs here
 UPROPERTY() TObjectPtr<UStaticMeshComponent> Orb;  // the thrown orb
 UPROPERTY() TObjectPtr<UPointLightComponent> Glow; // orb light, then the forming / standing aura

private:
 void BuildLook(AActor* From);
 void SetBodyVisible(bool bOn);
 void BuildStandIn();
 bool FindStandSpot(const FVector& Floor,FVector& OutFeet) const;
 void TickFlight(float Dt);

 TWeakObjectPtr<UZSSplit> OwnerSplit;
 UPROPERTY() TArray<TObjectPtr<USkeletalMeshComponent>> Skins;
 bool bEnemy=false;
 float HalfHeight=88, Radius=34;
 float Yaw=0;
 // Flight.
 bool bFlying=false; FVector Pos=FVector::ZeroVector, Vel=FVector::ZeroVector; float Flown=0; int32 Bounces=0;
 // Forming / dying animation.
 float FormAge=-1, DieAge=-1;
 float Breath=0;
};

// A short burst of violet light and an expanding, fading shimmer sphere: marks a warp leaving or
// arriving, a body forming or a body shattering. Destroys itself.
UCLASS()
class AZSWarpBurst : public AActor {
 GENERATED_BODY()
public:
 AZSWarpBurst();
 virtual void Tick(float DeltaSeconds) override;
 // Strength 1 normal, bigger for a death warp. Red tints toward crimson (a body dying).
 static void Spawn(UWorld* World,const FVector& At,float Strength=1,bool bRed=false);
 UPROPERTY() TObjectPtr<UPointLightComponent> Light;
 UPROPERTY() TObjectPtr<UStaticMeshComponent> Shell;
 UPROPERTY() TObjectPtr<UStaticMeshComponent> Core;
private:
 UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> ShellMat;
 float Age=0, Life=.6f, Strength=1;
 FLinearColor Color;
};

namespace ZSEchoLook {
 // Violet of the warp; a glowing material (the project's M_ZS_Lit when imported, otherwise the
 // engine's basic shape material at full colour).
 FLinearColor Violet();
 UMaterialInstanceDynamic* GlowMaterial(UObject* Outer,const FLinearColor& Color,float Strength);
}
