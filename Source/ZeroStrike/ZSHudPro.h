#pragma once
#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Subsystems/WorldSubsystem.h"
#include "Fonts/SlateFontInfo.h"
#include "Engine/Canvas.h"
#include "ZSHudPro.generated.h"

class UFont;
class AZSMode;
class AZSRunner;

// Zero Strike's competitive HUD (Claude). A full redesign of the on-screen UI drawn with the
// Canvas only, so it needs no assets: angled panels with gradients, a top score strip with the
// round clock and enemy pips, health and shield bottom left, abilities bottom centre, ammo and
// weapon slots bottom right, a dynamic outlined crosshair, hit and kill markers, kill feed,
// multi-kill banners, a Stillpoint minimap with spotted enemies, breaker prompts, a blackout
// tag, round start and VICTORY / DEFEAT banners, and styled practice and buy-phase cards.
//
// It reads the same game state as Pooja's AZSHud (AZSMode, AZSRunner) and writes nothing.
// It does not replace ZSHud.*: UZSHudSwap below swaps the player's HUD at runtime, so no
// shared file changes. Console: zs.ui.Pro 0 goes back to the classic AZSHud, 1 (default) uses
// this one. zs.ui.Crosshair 0 white, 1 cyan, 2 yellow, 3 red.
//
// The buy phase, objective drill and camera settings (FZSDrill, AZSMode::Zone, and
// AZSRunner::Sensitivity / HipFOV / Motion) exist on codex/gameplay but not yet on main. The
// HUD detects them at compile time (C++20 requires-expressions in ZSHudPro.cpp), so the same
// file builds on both branches and lights those panels up once they merge.
UCLASS()
class AZSHudPro : public AHUD {
 GENERATED_BODY()
public:
 virtual void BeginPlay() override;
 virtual void DrawHUD() override;

 // Snapshot of the game state the HUD shows, filled once a frame.
 struct FView {
  float W=0,H=0,S=1,CX=0,CY=0,Dt=0,T=0;
  bool Warmup=false, Live=false, Result=false;
  float Clock=0; int32 Left=0, Total=0, RP=0, Attempts=0, Contacts=0;
  int32 HP=0, Slot=0, Mag=0, Capacity=1; float Loading=0, DashWait=0, Cool=0, HitFlash=0, HurtFlash=0;
  float Speed=0, Yaw=0; FVector Loc=FVector::ZeroVector;
  // From codex/gameplay when present.
  bool HasDrill=false; int32 Wins=0, Losses=0, Credits=0, Shield=0, Zone=0, Site=0;
  float Buy=0, Hold=0, Link=0; bool Won=false, MatchDone=false;
  bool HasSettings=false; float Sens=0, Fov=0; bool Motion=false;
 };

private:
 enum class EAlign : uint8 {Left, Centre, Right};

 // Drawing kit.
 FSlateFontInfo Font(float Size, bool Bold=true) const;
 FVector2D Measure(const FString& Str, const FSlateFontInfo& F) const;
 FVector2D Text(const FString& Str, float X, float Y, float Size, const FLinearColor& C, EAlign Align=EAlign::Left, bool Bold=true, float Shadow=.55f);
 void Quad(FVector2D A, FVector2D B, FVector2D C, FVector2D D, FLinearColor CA, FLinearColor CB, FLinearColor CC, FLinearColor CD);
 void Panel(float X, float Y, float W, float H, float Skew, FLinearColor Top, FLinearColor Bottom);
 void HGrad(float X, float Y, float W, float H, FLinearColor L, FLinearColor R);
 void Diamond(float X, float Y, float R, FLinearColor C);
 void Ring(float X, float Y, float R0, float R1, float From, float Frac, FLinearColor C, int32 Segments=48);
 void Frame(float X, float Y, float W, float H, float T, FLinearColor C);
 float KeyCap(const FString& Key, float X, float Y, float Size, bool Lit=true);
 void Line(float X0, float Y0, float X1, float Y1, float T, FLinearColor C, bool Outline=true);

 // HUD parts, in draw order.
 void Track(FView& V, const AZSMode* M, const AZSRunner* A);
 void DrawVignettes(const FView& V);
 void DrawTopStrip(const FView& V);
 void DrawMinimap(const FView& V, const AZSMode* M);
 void DrawKillFeed(const FView& V);
 void DrawVitals(const FView& V);
 void DrawAbilities(const FView& V);
 void DrawWeapon(const FView& V);
 void DrawCrosshair(const FView& V);
 void DrawPrompts(const FView& V);
 void DrawCards(const FView& V);
 void DrawBanners(const FView& V);

 UPROPERTY() TObjectPtr<UFont> Roboto;

 // Animation state, updated in Track.
 float TrailHP=100, ShownHP=100;
 int32 PrevHP=100;
 float KillPulse=0, StreakTimer=0; int32 Streak=0, RoundKills=0;
 TArray<bool> WasDown;
 TArray<float> Spotted;  // seconds left showing each sentinel on the minimap
 struct FFeed {FString Victim; FString Weapon; float Age=0;};
 TArray<FFeed> Feed;
 bool PrevLive=false, PrevResult=false, bDark=false;
 float RoundAge=99, ResultAge=99;
 int32 NearBreaker=-1;  // index into ZSStillpointLayout::Breakers within reach, or -1
 int32 RoundNumber=0; bool LastWon=false; int32 ResultKills=0;
};

// Swaps every local player's HUD to AZSHudPro (or back, with zs.ui.Pro 0). Polls twice a
// second, so it also catches players that spawn late. Lives here so ZSMode.cpp's HUDClass
// line stays untouched.
UCLASS()
class UZSHudSwap : public UWorldSubsystem {
 GENERATED_BODY()
public:
 virtual void OnWorldBeginPlay(UWorld& InWorld) override;
 virtual void Deinitialize() override;
protected:
 virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
private:
 void Check();
 FTimerHandle Timer;
};
