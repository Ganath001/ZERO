#pragma once
#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Fonts/SlateFontInfo.h"
#include "Engine/Canvas.h"
#include "ZSHudPro.generated.h"

class UFont;
class SWidget;
class SZSMenu;
class SZSBuyMenu;
class AZSMode;
class AZSRunner;

// Zero Strike's HUD and main menu (Claude). Replaces the old AZSHud. Drawn with the Canvas
// only, so it needs no assets: angled panels with gradients, a top score strip with the round
// clock and enemy pips, health and shield bottom left, abilities bottom centre, ammo and
// weapon slots bottom right, a dynamic outlined crosshair, hit and kill markers, kill feed,
// multi-kill banners, a Stillpoint minimap with spotted enemies, breaker prompts, a blackout
// tag, round start and VICTORY / DEFEAT banners, and the buy-phase card.
//
// The main menu (game start, and Esc / M mid-game) is a Slate widget (ZSMenu.h) that this HUD
// adds to the viewport with UI-only input and a visible cursor; it picks the mode
// (AZSMode::ChooseMode). Mouse hover and click, or 1/2/3.
//
// Console: zs.ui.Crosshair 0 white, 1 cyan, 2 yellow, 3 red.
//
// The buy menu (B in the buy phase) is another Slate widget (ZSBuyMenu.h), shown the same way.
// Score, credits and the buy-phase card read AZSMode::Econ (ZSEconomy.h).
//
// The objective drill zone and camera settings (AZSMode::Zone, AZSRunner::Sensitivity /
// HipFOV / Motion) exist on codex/gameplay but not on main. The HUD detects them at compile
// time (C++20 requires-expressions in ZSHudPro.cpp), so the same file builds with or without.
UCLASS()
class AZSHudPro : public AHUD {
 GENERATED_BODY()
 UPROPERTY(Transient) TObjectPtr<UTexture2D> RosterArt;
public:
 virtual void BeginPlay() override;
 virtual void DrawHUD() override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;

 // Snapshot of the game state the HUD shows, filled once a frame.
 struct FView {
  float W=0,H=0,S=1,CX=0,CY=0,Dt=0,T=0;
  bool MenuOpen=false; uint8 Play=0; float ModeAge=99, MenuAge=99; int32 RangeKills=0;
  bool Warmup=false, Live=false, Result=false;
  float Clock=0; int32 Left=0, Total=0, RP=0, Attempts=0, Contacts=0;
  int32 HP=0, Slot=0, Mag=0, Capacity=1; bool bHitHead=false,bHitKill=false; float Loading=0, DashWait=0, Cool=0, HitFlash=0, HurtFlash=0;
  int32 Smokes=0, Flashes=0; float UtilityWait=0; bool FreeUtility=false;  // utility grenades (ZSGrenade.h)
  float Speed=0, Yaw=0, Spread=0; FVector Loc=FVector::ZeroVector;
  // Competitive score and money (HasDrill: a Competitive match), plus codex/gameplay extras.
  bool HasDrill=false; int32 Wins=0, Losses=0, Credits=0, Shield=0, Zone=0, Site=0;
  float Buy=0, Hold=0, Link=0; bool Won=false, MatchDone=false;
  bool HasSettings=false; float Sens=0, Fov=0; bool Motion=false;
  // Economy and loadout (FZSEconomy, AZSRunner::Gear). Slot above is the weapon id in hand.
  int32 Round=0, Income=0, Gear[2]={0,4}, Hand=1; bool Pistol=false, BuyOpen=false;
  // Bomb (ZSBomb.h). Zone / Hold / Link / Site above carry the plant site, plant progress,
  // fuse and planted site; these add the rest.
  bool Planted=false, Defusing=false, HalfDefused=false, Planting=false; float Defuse=0; uint8 End=0;
  bool Attack=true, Carrying=false, Dropped=false, YouDefuse=false, CanDefuse=false, Halftime=false;
 };

private:
 enum class EAlign : uint8 {Left, Centre, Right};

 // Drawing kit.
 FSlateFontInfo Font(float Size, bool Bold=true) const;
 FVector2D Measure(const FString& Str, const FSlateFontInfo& F) const;
 FVector2D Text(const FString& Str, float X, float Y, float Size, const FLinearColor& C, EAlign Align=EAlign::Left, bool Bold=true, float Shadow=.55f);
 void Quad(FVector2D A, FVector2D B, FVector2D C, FVector2D D, FLinearColor CA, FLinearColor CB, FLinearColor CC, FLinearColor CD);
 // Glass kit (see ZSHudPro.cpp): rounded or chamfered panels with a soft top highlight and a
 // thin edge, pills, pill bars, gun silhouettes and badges. Radii run clockwise from top-left;
 // a negative radius cuts that corner at 45 degrees.
 struct FRadii {float TL=0,TR=0,BR=0,BL=0;};
 void Shape(TArray<FVector2D>& Out, float X, float Y, float W, float H, FRadii R) const;
 void FillShape(const TArray<FVector2D>& P, float Y, float H, FLinearColor Top, FLinearColor Bottom, float Shine);
 void StrokeShape(const TArray<FVector2D>& Outer, const TArray<FVector2D>& Inner, float Y, float H, FLinearColor C, float BottomFade);
 void Panel(float X, float Y, float W, float H, FRadii R, FLinearColor Fill, FLinearColor Edge, float Shine=.07f);
 void Panel(float X, float Y, float W, float H, float R, FLinearColor Fill, FLinearColor Edge, float Shine=.07f);
 void Pill(float X, float Y, float W, float H, FLinearColor Fill, FLinearColor Edge, float Shine=.07f);
 void PillBar(float X, float Y, float W, float H, float Frac, FLinearColor Back, FLinearColor Front);
 void Poly(const TArray<FVector2D>& P, FLinearColor C);
 void GunGlyph(int32 Id, float X, float Y, float W, float H, FLinearColor C);
 void TeamMark(float X, float Y, float R, float T, FLinearColor C);
 void Crest(float X, float Y, float R, FLinearColor Fill, FLinearColor Edge);
 float Px=1;  // UI scale (1 at 1080p), for edge thickness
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
 // Online free-for-all (ZSNet.h): score strip, Tab scoreboard, kill feed, respawn notice.
 void DrawOnline(const FView& V);
 void DrawMinimap(const FView& V, const AZSMode* M);
 // Teammates: a teal diamond over each one's head (in view) and a teal dot on the minimap.
 void DrawAllies(const FView& V, const AZSMode* M);
 void DrawKillFeed(const FView& V);
 void DrawVitals(const FView& V);
 void DrawAbilities(const FView& V);
 void DrawWeapon(const FView& V);
 void DrawCrosshair(const FView& V);
 void DrawPrompts(const FView& V);
 void DrawCards(const FView& V);
 void DrawBanners(const FView& V);
 void DrawFps(const FView& V);  // settings page: FPS counter
 // Body swap (ZSSplit.h): the warp's void overlay, the throw arc, body 2's marker, banners.
 void DrawSplitScreen(const FView& V,const AZSRunner* A);
 void DrawSplitWorld(const FView& V,const AZSRunner* A);
 bool ToScreen(const FVector& World,FVector2D& Out) const;  // false when behind the camera
 void SyncMenu(AZSMode* M);
 void CloseMenuWidget();
 void SyncBuy(AZSMode* M);
 // Online lobby (ZSLobby.h), while AZSNetMatch::bLobby and no menu is open.
 void SyncLobby(AZSMode* M);
 void SyncViewportInput();
 int32 ActiveInput=-1, InputWindowMode=-1;
 FIntPoint InputSize=FIntPoint::ZeroValue;
 double NextCaptureRetry=0;
 TSharedPtr<SZSBuyMenu> Buy;
 TSharedPtr<SWidget> BuyHost;
 TSharedPtr<class SZSLobby> Lobby;
 TSharedPtr<SWidget> LobbyHost;
 TSharedPtr<SZSMenu> Menu;
 TSharedPtr<SWidget> MenuHost;

 UPROPERTY() TObjectPtr<UFont> Roboto;
 TWeakObjectPtr<class UZSSplit> SplitOf;  // the player's, for the ability card

 // Animation state, updated in Track.
 float TrailHP=100, ShownHP=100;
 int32 PrevHP=100;
 float KillPulse=0, StreakTimer=0; int32 Streak=0, RoundKills=0;
 TArray<bool> WasDown;
 TArray<float> Spotted;  // seconds left showing each sentinel on the minimap
 struct FFeed {FString Victim; FString Weapon; int32 WeaponId=0; float Age=0;};
 TArray<FFeed> Feed;
 bool PrevLive=false, PrevResult=false, bDark=false;
 float RoundAge=99, ResultAge=99;
 int32 NearBreaker=-1;
  // index into ZSStillpointLayout::Breakers within reach, or -1
 int32 RoundNumber=0; bool LastWon=false; int32 ResultKills=0;
 float FpsTime=0; int32 FpsFrames=0; float FpsShown=0, MsShown=0;  // FPS counter, averaged over half a second
 float GameMsSum=0, DrawMsSum=0, GpuMsSum=0, GameMs=0, DrawMs=0, GpuMs=0;  // where the frame goes (same window)
};
