#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ZSGrenade.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;

enum class EZSGrenade : uint8 {Smoke, Flash};

// Utility grenades: a real rigid body (Chaos physics) that bounces and rolls off walls and
// floors, then pops.
//   Smoke (key 4): a thick cloud for 18 s. Bots can't see or shoot through it (ZSTactics,
//   ZSSentinel use AZSVfx::BlocksSight); inside it your screen goes grey.
//   Flash (key 5): bursts 1.1 s after the throw. Anyone with a clear line to it is blinded,
//   longer the more they were facing it: your screen whites out, bots can't see or shoot.
// Charges per round: 1 smoke, 2 flashes in Competitive; Free Roam and the Range recharge.
UCLASS()
class AZSGrenade : public AActor {
 GENERATED_BODY()
public:
 AZSGrenade();
 virtual void Tick(float DeltaSeconds) override;
 static AZSGrenade* Throw(UWorld* World,AActor* Thrower,EZSGrenade Kind,const FVector& From,const FVector& Velocity);

 UPROPERTY() TObjectPtr<UStaticMeshComponent> Body;     // physics sphere (hidden), the root
 UPROPERTY() TObjectPtr<UStaticMeshComponent> Can;      // the canister you see
 UPROPERTY() TObjectPtr<UStaticMeshComponent> Band;     // glowing band in the grenade's colour
 UPROPERTY() TObjectPtr<UPointLightComponent> Glow;
 EZSGrenade Kind=EZSGrenade::Smoke;
 TWeakObjectPtr<AActor> Thrower;

private:
 void Pop();
 float Age=0, Trail=0;
 bool bPopped=false;
};
