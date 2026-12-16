#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ZSSplitRules.h"
#include "ZSSplit.generated.h"

class AZSEcho;
class AZSRunner;
class AZSSentinel;
class AZSMode;
class UCameraComponent;

// Body swap ("Split"), the same for the player and for every sentinel. Rules in ZSSplitRules.h.
//
// Player (AZSRunner): one key, X.
//   - Tap X: throw body 2 where you look (look at the floor near you to drop it at your feet).
//   - Hold X: shows the throw arc and where body 2 will stand; let go to throw.
//     With body 2 already out, holding X and letting go re-throws it (it reforms there).
//   - Tap X with body 2 standing: warp into it. The body you leave stands in your old spot.
//   - The body you're in takes a lethal hit while body 2 stands: you warp into body 2 on the
//     spot; the dead body shatters and is gone until the next round.
//   Shooting is held during the warp's short wind-up. A carried bomb is dropped where the body
//   you leave stands, so it stays with that body (walk back over it to take it).
//
// Sentinels: each one places its body 2 at the start of the round (ZSTactics picks the spot),
// warps when a fight or the bomb is far closer to its other body, or to escape when badly hurt,
// and falls back into body 2 when killed. The player can shoot their bodies 2 down.
//
// The warp itself: the screen draws in with a violet void (HUD overlay, chromatic fringe, a
// slight FOV pull), then snaps out with a wide-FOV burst; both spots flash violet light and a
// shimmer sphere, and a whoosh plays. Enemies see and hear both ends.
//
// Console: zs.split.Enabled 0 turns it off for everyone; zs.split.Bots 0 for the sentinels.
UCLASS()
class UZSSplit : public UActorComponent {
 GENERATED_BODY()
public:
 UZSSplit();
 virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction) override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;

 // Adds the component to a player or a sentinel.
 static UZSSplit* Attach(AActor* Owner);
 // Body 2 of a player or sentinel, or null if none is up.
 static AZSEcho* EchoOf(const AActor* Owner);
 static UZSSplit* Of(const AActor* Owner);

 // Round start: body 2 is taken back, everything is ready again.
 void ResetRound();
 // The owner's current body is about to die. If body 2 can take over, the owner warps into it
 // at once and this returns the health to continue with; otherwise returns 0.
 int32 EscapeDeath();
 // Throws body 2 from Start with Velocity.
 bool Throw(const FVector& Start,const FVector& Velocity,float FacingYaw);
 // Places body 2 standing at Feet (sentinels).
 bool Place(const FVector& Feet,float FacingYaw);
 // Starts a warp into body 2. Returns false when not allowed right now.
 bool StartSwap();

 bool IsPlayer() const;
 bool IsWarping() const {return Rules.IsWarping();}
 bool IsAiming() const {return Rules.bAiming;}
 bool Enabled() const;
 // Throw velocity and start for the player's current aim.
 void PlayerThrowFrom(FVector& Start,FVector& Velocity) const;

 // Called by the echo.
 void OnEchoLanded(const FVector& Feet,float FacingYaw);
 void OnEchoFizzled();
 void OnEchoKilled();

 FZSSplitRules Rules;
 UPROPERTY() TObjectPtr<AZSEcho> Echo;
 // Aim arc while X is held (player): world points and whether it lands.
 TArray<FVector> Arc; FVector ArcLanding=FVector::ZeroVector; bool bArcLands=false;
 // HUD: seconds since the last warp landed (for the arrival flash), and since a death warp.
 float SinceWarp=99, SinceDeathWarp=99, SinceDenied=99;
 // Sentinels: set when the bot moved by warping this frame, so ZSTactics doesn't read the
 // jump as a new round; cleared by ZSTactics.
 bool bJustWarped=false;
 // Sentinels: seconds since the last voluntary swap.
 float SinceBotSwap=99;

 // The owner's standing collision: half height (centre above the feet) and radius.
 float StandHalfHeight() const;
 float BodyRadius() const;
 FVector OwnerFeet() const;
 // The way the owner faces (a sentinel faces its actor's -X).
 float OwnerYaw() const;

private:
 void TickPlayer(float Dt,AZSRunner* R,AZSMode* Mode);
 void TickWarpFx(float Dt);
 void Jump();
 void MoveOwnerTo(const FVector& Feet,float FacingYaw);
 bool EnsureEcho();
 void DropBombIfCarrying();
 float BaseFov=85;
 float SentinelHalf=-1;  // sentinels: actor centre height above the floor, measured once
};
