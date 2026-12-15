#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "ZeroStrike.generated.h"

UCLASS()
class AZSMode : public AGameModeBase {
 GENERATED_BODY()
public:
 AZSMode();
 virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
};
UCLASS()
class AZSHud : public AHUD {
 GENERATED_BODY()
public:
 virtual void DrawHUD() override;
};
UCLASS()
class AZSRunner : public ACharacter {
 GENERATED_BODY()
public:
 AZSRunner();
 virtual void Tick(float DeltaSeconds) override;
 virtual void BeginPlay() override;
 UPROPERTY() TObjectPtr<class UCameraComponent> View;
 UPROPERTY() TArray<TObjectPtr<AActor>> Bots;
 int32 Life[5]={}, Rounds[3]={}, Slot=1, HP=100, RP=0, Left=5;
 float Clock=120, Cool=0, Loading=0, Hit=0, Hurt=0, Finish=0, Attack[5]={};
 bool Warmup=true;
 float DashWait=0;
 int32 Attempts=0, Contacts=0;
 void ResetMatch();
 void CreateArena();
};

