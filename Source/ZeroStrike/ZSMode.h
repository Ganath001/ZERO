#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ZSDrill.h"
#include "ZSMode.generated.h"

class AZSRunner;
class AZSSentinel;

// Match rules: practice mode, the round clock, win and loss, RP rating, and round resets.
// Config/DefaultEngine.ini points at this class as /Script/ZeroStrike.ZSMode; keep the name.
UCLASS()
class AZSMode : public AGameModeBase {
 GENERATED_BODY()
public:
 AZSMode();
 virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
 virtual void Tick(float DeltaSeconds) override;

 // Called once by the player on spawn: builds the level, loads RP, and resets.
 void BeginSession(AZSRunner* InPlayer);
 // Leaves practice and starts the first real round.
 void StartMatch();
 void ResetRound();
 void OnSentinelDown();

 // True while a real round is being played (not practice, not the result screen).
 bool IsRoundLive() const {return !Warmup&&Drill.Buy<=0&&Finish<=0;}
 bool IsShowingResult() const {return Finish>0;}

 UPROPERTY() TObjectPtr<AZSRunner> Player;
 UPROPERTY() TArray<TObjectPtr<AZSSentinel>> Sentinels;

 FZSDrill Drill;
 FVector Goals[2]={FVector(1200,1250,0),FVector(1200,-1250,0)};
 int32 Zone=0;
 TArray<TWeakObjectPtr<AActor>> Gates;
 void ShowGates(bool Visible);
 bool Warmup=true;  // practice mode until Enter is pressed
 float Clock=0;     // seconds left in the round
 float Finish=0;    // seconds left on the result screen, 0 when playing
 int32 Left=0;      // sentinels still standing
 int32 RP=0;        // saved rating
 int32 Attempts=0, Contacts=0;  // shots fired and hits this round

 static constexpr float RoundSeconds=100;
 static constexpr float ResultSeconds=2.5f;
 static constexpr int32 WinRP=25, LossRP=15;

private:
 void EndRound();
};

