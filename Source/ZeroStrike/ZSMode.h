#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ZSMode.generated.h"

class AZSRunner;
class AZSSentinel;

// What the player picked in the main menu. None until the first pick.
enum class EZSPlay : uint8 {None, Competitive, FreeRoam, Range};

// Match rules: the main menu and its modes, the round clock, win and loss, RP rating, and
// round resets. Modes: Competitive (2 min rounds against the 5 sentinels, RP), Free Roam (no
// enemies, walk the map), Range (targets at 10-40 m that stand still and don't shoot back).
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

 // Main menu. The game opens on it; Esc (or M, for the editor) opens it again mid-game,
 // which pauses a competitive round.
 void OpenMenu();
 void CloseMenu();
 void ChooseMode(EZSPlay NewPlay);

 // True while a real competitive round is being played: sentinels only move and shoot then.
 bool IsRoundLive() const {return Play==EZSPlay::Competitive&&!bMenuOpen&&!Warmup&&Finish<=0;}
 bool IsShowingResult() const {return Finish>0;}

 UPROPERTY() TObjectPtr<AZSRunner> Player;
 UPROPERTY() TArray<TObjectPtr<AZSSentinel>> Sentinels;

 EZSPlay Play=EZSPlay::None;
 bool bMenuOpen=true;
 float MenuAge=0;   // seconds since the menu opened
 float ModeAge=0;   // seconds since the menu last closed
 int32 RangeKills=0;
 float Respawn[8]={};  // Range: seconds each downed target has been down

 bool Warmup=true;  // practice: no clock, targets never go down (Competitive picks skip it)
 float Clock=0;     // seconds left in the round
 float Finish=0;    // seconds left on the result screen, 0 when playing
 int32 Left=0;      // sentinels still standing
 int32 RP=0;        // saved rating
 int32 Attempts=0, Contacts=0;  // shots fired and hits this round

 static constexpr float RoundSeconds=120;
 static constexpr float ResultSeconds=2.5f;
 static constexpr float RangeRespawnSeconds=1.5f;
 static constexpr int32 WinRP=25, LossRP=15;

private:
 void EndRound();
 void PlaceForMode();
 void ApplyMenuInput();
};
