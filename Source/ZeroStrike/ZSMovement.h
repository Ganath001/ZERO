#pragma once
#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ZSMovement.generated.h"

// The player's ground movement, tuned like a tactical shooter (CS / Valorant family) instead
// of Unreal's default "ice skate" walking:
//
//  - Friction with a stop-speed floor: letting go of the keys brings you from a full run to a
//    dead stop in about 0.15 s, with no long glide (tuned toward Valorant's hard stops).
//  - Acceleration toward the wished speed only along the input direction (the classic
//    "accelerate" step), so pressing the opposite key adds to friction: a counter-strafe
//    stops you in well under a tenth of a second, faster than just releasing the key.
//  - Speed above the current cap (after a dash, or switching from run to walk) bleeds off
//    through friction instead of snapping.
//
// In the air, swimming or under root motion it falls back to Unreal's own model.
// Tuning lives in the zs.move.* console variables so it can be adjusted while playing.
UCLASS()
class UZSMovement : public UCharacterMovementComponent {
 GENERATED_BODY()
public:
 UZSMovement();
 virtual void CalcVelocity(float DeltaTime,float Friction,bool bFluid,float BrakingDeceleration) override;

 // Shift (walk) and right mouse (aim) slow you down. They are movement inputs like crouch, so
 // online they travel with every move to the server (custom compressed flags): host and guest
 // then agree on your speed and you never get pulled back ("rubber-banding") for walking.
 bool bWantsWalk=false;
 bool bWantsAim=false;
 virtual void UpdateFromCompressedFlags(uint8 Flags) override;
 virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;
 virtual class FNetworkPredictionData_Client* GetPredictionData_Client() const override;
};
