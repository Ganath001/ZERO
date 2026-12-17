#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Styling/SlateTypes.h"
#include "Brushes/SlateColorBrush.h"

// The look shared by every Slate screen (main menu, settings, buy menu): dark rounded glass
// panels with a soft highlight along the top edge, pill buttons, thin accent edges, drawn
// icons. No assets: brushes are rounded boxes and icons are line drawings (SZSIcon).
namespace ZSUi {
 inline const FLinearColor Bone(.93f,.91f,.87f,1), Dim(.93f,.91f,.87f,.6f), Faint(.93f,.91f,.87f,.35f);
 inline const FLinearColor Red(1,.25f,.27f,1), Teal(.22f,.92f,.8f,1), Gold(1,.76f,.26f,1), ShieldBlue(.45f,.75f,1,1);
 inline const FLinearColor Ink(.035f,.04f,.05f,1);

 FLinearColor WithAlpha(FLinearColor C, float A);
 FSlateFontInfo Font(int32 Size, const ANSICHAR* Face="Bold", int32 Spacing=0);
 // A rounded box brush, kept for the life of the game (cached by its look).
 const FSlateBrush* Round(const FLinearColor& Fill, float Radius, const FLinearColor& Edge=FLinearColor(0,0,0,0), float Width=0);
 const FSlateBrush* White();
 FButtonStyle Button(const FLinearColor& Fill, const FLinearColor& Hover, const FLinearColor& Press, const FLinearColor& Edge, const FLinearColor& HoverEdge,
                     const FLinearColor& Fore, const FLinearColor& HoverFore, float Radius);
 // Glass panel: Fill under Content, Edge as a thin outline, and the top highlight.
 TSharedRef<SWidget> Glass(TSharedRef<SWidget> Content, const FLinearColor& Fill, const FLinearColor& Edge, float Radius=16, FMargin Pad=FMargin(24));
 // Just the highlight, to lay over a button of the same radius (ignores the mouse).
 TSharedRef<SWidget> Shine(float Radius, float Strength=1);

 enum class EIcon : uint8 {Crosshair, Hex, Star, Bullet, Gear, Exit, Crest, Monitor, Check, Back, Chevron, Logo, Infinity, Undo, Emblem, Left, Right, Close};
 TSharedRef<SWidget> Icon(EIcon Kind, TAttribute<FSlateColor> Color, float Size, float Thickness=2.f);
}

// Line-drawn icon, Size x Size.
class SZSIcon : public SLeafWidget {
public:
 SLATE_BEGIN_ARGS(SZSIcon) : _Kind(ZSUi::EIcon::Crosshair), _Size(32), _Thickness(2) {}
  SLATE_ARGUMENT(ZSUi::EIcon, Kind)
  SLATE_ARGUMENT(float, Size)
  SLATE_ARGUMENT(float, Thickness)
  SLATE_ATTRIBUTE(FSlateColor, Color)
 SLATE_END_ARGS()
 void Construct(const FArguments& In);
 virtual FVector2D ComputeDesiredSize(float) const override {return FVector2D(Size,Size);}
 virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
private:
 ZSUi::EIcon Kind=ZSUi::EIcon::Crosshair;
 float Size=32, Thickness=2;
 TAttribute<FSlateColor> Color;
};

// Zero Strike's main menu, as a real Slate widget: every button takes mouse hover and clicks,
// and the keyboard works too (1/2/3 pick a mode, Esc resumes). AZSHudPro puts it on screen
// while AZSMode::bMenuOpen is true, switches the input to UI-only with the cursor showing,
// and gives the game the mouse back when the menu closes.
//
// Layout: title card (ZERO / STRIKE), SELECT MODE card with the three modes (icon tile, name,
// details, hex badge), SETTINGS / QUIT (and RESUME mid-game), and the rank card with RP.
//
// Picks reported to OnPick: 1 Competitive, 2 Free Roam, 3 Range, 4 Resume, 5 Quit,
// 6 Host a Teams game, 7 Join a friend's game, 8 Leave the online game, 9 Host free-for-all,
// 10 Invite friends (Steam), 11 Switch team (ZSNet.h, ZSNetMatch.h).
// SETTINGS opens the settings page (ZSSettings.h) inside this widget; BACK returns here.
class SZSSettings;
class SWidgetSwitcher;

class SZSMenu : public SCompoundWidget {
public:
 SLATE_BEGIN_ARGS(SZSMenu) : _CanResume(false), _RP(0), _Current(0), _Online(false), _Teams(false) {}
  SLATE_ARGUMENT(bool, CanResume)
  SLATE_ARGUMENT(int32, RP)
  SLATE_ARGUMENT(int32, Current)  // mode being played (0 none), shown as "RESTART"
  SLATE_ARGUMENT(bool, Online)    // in an online game: INVITE / SWITCH TEAM / LEAVE instead of HOST / JOIN
  SLATE_ARGUMENT(bool, Teams)     // online Teams mode: SWITCH TEAM shows
  SLATE_ATTRIBUTE(FText, NetStatus)  // online status line under the PLAY ONLINE buttons
 SLATE_END_ARGS()

 void Construct(const FArguments& InArgs, TFunction<void(int32)> InOnPick);
 virtual bool SupportsKeyboardFocus() const override {return true;}
 virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
 TSharedRef<SWidget> ModeButton(int32 Action, const FText& Title, const FText& Sub, const FLinearColor& Accent, ZSUi::EIcon TileIcon, ZSUi::EIcon BadgeIcon, const FText& BadgeText, int32 Current);
 TSharedRef<SWidget> SmallButton(const FText& Label, ZSUi::EIcon Glyph, const FButtonStyle* Style, TFunction<FReply()> OnClick, float Width);
 TSharedRef<SWidget> RankCard(int32 RP);
 FReply Pick(int32 Action);
 FReply OpenSettings();
 void CloseSettings();

 TSharedPtr<SWidgetSwitcher> Pages;  // 0 main menu, 1 settings
 TSharedPtr<SZSSettings> Settings;
 TSharedPtr<class SBox> SettingsHost;

 TFunction<void(int32)> OnPick;
 // Styles live here so the buttons can point at them.
 FButtonStyle ModeStyle[3];
 FButtonStyle ResumeStyle, QuietStyle;
};
