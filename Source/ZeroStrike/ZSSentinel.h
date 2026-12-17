#pragma once
#include "CoreMinimal.h"
#include "Engine/StaticMeshActor.h"
#include "ZSSentinel.generated.h"

class USkeletalMeshComponent;
class UAnimSequence;

// Enemy bot. Each round it holds its post (defender spawn, A or B). It starts hunting when it
// spots the player or when its hold time runs out, and walks a route around walls and cover
// (ZSArena::FindPath). Once it can see the player it closes to StopDistance, strafes, and
// fires a hitscan shot. It can't see a player standing in a blacked-out circuit unless close.
UCLASS()
class AZSSentinel : public AStaticMeshActor {
 GENERATED_BODY()
public:
 AZSSentinel(const FObjectInitializer& ObjectInitializer);
 virtual void Tick(float DeltaSeconds) override;

 // Full health, back to its start spot, visible and hittable.
 void ResetForRound();
 // Applies a player's shot. Returns true if this shot took the sentinel down. ShotDir (when
 // given) throws the body that way as it goes limp (ragdoll, zs.vfx.Ragdoll).
 bool TakeShot(int32 Damage,const FVector& ImpactPoint,bool bPractice,const FVector& ShotDir=FVector::ZeroVector);
 bool IsDown() const {return Life<=0;}
 // Called when this bot fires (basic AI below and ZSTactics), to play the fire animation.
 void OnFired();

 int32 Index=0;     // 0..SentinelCount-1, sets start spot and timing (teammates: SentinelCount and up)
 int32 Life=100;
 float Attack=0;    // seconds until it may fire again
 // A teammate of the player (AZSMode::Allies), not an enemy: the player's shots pass it by
 // without harm, the sentinels shoot at it, and it fights them. Advanced AI only (ZSTactics).
 bool bAlly=false;
 // Online (ZSNetMatch.h): whether this bot plays a slot in the match. Off: hidden, out of play.
 bool bNetActive=false;
 void NetDeactivate();

 static constexpr int32 ShotDamage=5;     // basic AI (zs.ai.Advanced 0) only; ZSTactics uses zs.ai.Damage
 static constexpr float HeadHeight=135;   // cm; hits above this count double
 static constexpr float SightRange=2200;  // cm
 static constexpr float DarkSight=600;    // cm; sight range at a player standing in the dark
 static constexpr float StopDistance=800; // cm; stops closing in at this range
 static constexpr float HuntSpeed=330;    // cm/s while walking a route
 static constexpr float FightSpeed=175;   // cm/s while it can see the player
 static constexpr float HoldSeconds=18;   // first bot leaves its post after this; others later

private:
 // Real animated soldier (ZSAssets::Enemy(): Unreal's template mannequin or your own mesh under
 // /Game/ZSAssets/Enemy) with a rifle in hand, used when it has been imported. Idle, walk and
 // run follow the bot's speed (play rate matched to it so feet don't slide), plus fire, hit
 // and death. Without it, the code-built body below is used.
 bool BuildSkeletal();
 void AnimateSkeletal(float Dt,float Speed);
 void PlayAnim(UAnimSequence* Anim,bool bLoop,float Rate=1);
 UPROPERTY() TObjectPtr<USkeletalMeshComponent> Soldier;
 UPROPERTY() TObjectPtr<UAnimSequence> Playing;
 float OneShot=0;    // seconds left of a fire or hit animation
 float DeadFor=-1;   // seconds since death (death animation), -1 while alive
 // Ragdoll: on death the soldier goes limp under physics; next round it is put back.
 bool StartRagdoll(const FVector& ImpactPoint,const FVector& ShotDir);
 void EndRagdoll();
 bool bRagdoll=false;
 FTransform SoldierRest;
 TEnumAsByte<ECollisionEnabled::Type> BoxCollision=ECollisionEnabled::QueryAndPhysics;
 bool bFiredFlag=false;

 // Armoured human body (Content/ZSModels/Sentinel.zsm) drawn in place of the box. The box stays,
 // hidden, as the hit and movement collision. Parts swing procedurally: walk cycle, breathing,
 // lean and a flinch when hit.
 void BuildBody();
 void AnimateBody(float Dt);
 UPROPERTY() TObjectPtr<USceneComponent> Body;
 UPROPERTY() TArray<TObjectPtr<USceneComponent>> Joints;  // parts in file order
 int32 JPelvis=-1, JTorso=-1, JHead=-1, JThigh[2]={-1,-1}, JShin[2]={-1,-1};
 FVector PelvisRest=FVector::ZeroVector;
 UPROPERTY() TArray<TObjectPtr<UAnimSequence>> DirectionalClips;
 FVector GaitVelocity=FVector::ZeroVector;
 bool bJogging=false;
 FVector LastPos=FVector::ZeroVector;
 float Phase=0, Stride=0, Flinch=0, AnimTime=0;
 int32 LastLife=100;
 bool bBodyTried=false;

 bool CanSee(const FVector& Eye) const;
 void Walk(const FVector& Move,float Dt);

 bool bHunting=false;
 bool bHasLastSeen=false;
 FVector LastSeen=FVector::ZeroVector;
 float Held=0;           // seconds held at the post this round
 float Repath=0;         // seconds until the route is recomputed
 TArray<FVector> Route;  // remaining route points
};
