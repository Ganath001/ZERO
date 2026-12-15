#pragma once
#include "CoreMinimal.h"
#include "Engine/StaticMeshActor.h"
#include "ZSSentinel.generated.h"

// Enemy bot. Walks toward the player until close, strafes side to side,
// and fires a hitscan shot whenever it can see the player.
UCLASS()
class AZSSentinel : public AStaticMeshActor {
 GENERATED_BODY()
public:
 AZSSentinel(const FObjectInitializer& ObjectInitializer);
 virtual void Tick(float DeltaSeconds) override;

 // Full health, back to its start spot, visible and hittable.
 void ResetForRound();
 // Applies a player's shot. Returns true if this shot took the sentinel down.
 bool TakeShot(int32 Damage,const FVector& ImpactPoint,bool bPractice);
 bool IsDown() const {return Life<=0;}

 int32 Index=0;     // 0..SentinelCount-1, sets start spot and timing
 int32 Life=100;
 float Attack=0;    // seconds until it may fire again

 static constexpr int32 ShotDamage=5;
 static constexpr float HeadHeight=135;   // cm; hits above this count double
 static constexpr float SightRange=2200;  // cm
 static constexpr float StopDistance=800; // cm; stops closing in at this range
};
