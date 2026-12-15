#pragma once
#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ZSHud.generated.h"

// On-screen text and bars: clock, sentinels left, RP, health, ammo, crosshair,
// dash cooldown, practice banner and the end-of-round summary.
UCLASS()
class AZSHud : public AHUD {
 GENERATED_BODY()
public:
 virtual void DrawHUD() override;
};
