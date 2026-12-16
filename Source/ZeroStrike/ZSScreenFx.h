#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ZSScreenFx.generated.h"

class UMaterialInstanceDynamic;
class UCameraComponent;

// Full-screen effects on the player's camera:
//   flashbang white-out (with a burnt-in afterimage as it fades),
//   body-swap warp (lens pinch, ripple, violet edges, colour split),
//   getting hurt (colour split and red, drained edges; stronger at low health),
//   standing inside smoke (everything turns to grey haze).
// Uses the post-process material PP_ZSVfx_Screen made by Tools/VFX/build_vfx.py; until it exists,
// the camera's own post-process settings give a simpler version of the same effects.
UCLASS()
class UZSScreenFx : public UActorComponent {
 GENERATED_BODY()
public:
 UZSScreenFx();
 virtual void BeginPlay() override;
 virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction) override;
 // A flashbang reached your eyes, Amount 0..1 (ZSVfxRules::FFlash).
 void Flashed(float Amount);
 // You took a hit: a short colour-split kick.
 void Hurt(float Strength=1){HurtKick=FMath::Max(HurtKick,Strength);}
 void Reset(){FlashLeft=0; HurtKick=0; Warp=0; Smoke=0;}
 float FlashLevel() const {return Flash;}

private:
 void Apply(UCameraComponent* View);
 UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Screen;
 float FlashLeft=0, FlashTotal=0, Flash=0;
 float HurtKick=0, Warp=0, Smoke=0;
 bool bFallbackActive=false;
};
