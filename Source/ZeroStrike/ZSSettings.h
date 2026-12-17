#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Styling/SlateTypes.h"
#include "Brushes/SlateColorBrush.h"
#include "ZSMenu.h"

class SVerticalBox;

// Settings page, opened from the main menu (SZSMenu, SETTINGS). Glass look shared with the main
// and buy menus (ZSUi in ZSMenu.h): GRAPHICS and CONTROLS panels side by side, all mouse-driven.
//
// GRAPHICS: window mode, resolution (every mode the monitor reports, up to 4K and beyond),
//  frame rate limit (30 to 360 or unlimited), VSync, FPS counter, quality preset
//  (Low / Medium / High / Ultra, Custom when the groups below differ), render scale, and the
//  engine scalability groups one by one.
// CONTROLS: mouse sensitivity and invert Y (cvars zs.input.Sensitivity, zs.input.InvertY).
//
// Changes are held until APPLY, then applied and saved to GameUserSettings.ini (UZSGraphics in
// ZSRender.h, plus [ZeroStrike.Controls]). BACK or Esc leaves without applying.
struct FZSSettingsState {
 int32 WindowMode=1;                // EWindowMode: 0 Fullscreen, 1 Windowed fullscreen, 2 Windowed
 FIntPoint Resolution=FIntPoint(1920,1080);
 int32 FrameCap=0;                  // 0 = unlimited
 bool VSync=false;
 bool ShowFps=false;
 int32 Preset=2;                    // EZSGraphicsPreset: 0..3, 4 Custom
 int32 RenderScale=0;               // 0 = the preset's own, else 50..100
 int32 Groups[8]={2,2,2,2,2,2,2,2}; // see ZSSettings.cpp Groups[] for the order
 float Sensitivity=1.f;
 bool InvertY=false;
 int32 AimCrosshair=0;
 int32 AimLength=7;
 int32 AimGap=4;
 int32 AimOutline=1;
 int32 AimDynamic=1;
 int32 AimDot=1;

 static FZSSettingsState Current();
 void Apply() const;
 bool operator==(const FZSSettingsState& O) const;
 bool operator!=(const FZSSettingsState& O) const {return !(*this==O);}
};

namespace ZSSettings {
 // Mouse look multiplier (1 = default feel) and invert Y, read by AZSRunner every frame.
 float MouseScale();
 bool InvertY();
 // Loads the saved controls into the cvars. Called once at startup (UZSGraphics::Initialize).
 void LoadControls();
}

class SZSSettings : public SCompoundWidget {
public:
 SLATE_BEGIN_ARGS(SZSSettings) {}
 SLATE_END_ARGS()

 // OnBack runs when the player leaves the page (BACK, Esc, or after APPLY + BACK).
 void Construct(const FArguments& InArgs, TFunction<void()> InOnBack);
 virtual bool SupportsKeyboardFocus() const override {return true;}
 virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
 // Layout pieces (see ZSSettings.cpp). A value box steps forward when clicked and has small
 // left / right arrows; Step(+1/-1) changes the pending state.
 TSharedRef<SWidget> PanelHeader(ZSUi::EIcon Glyph, const FText& Title);
 TSharedRef<SWidget> Row(const FText& Label, TSharedRef<SWidget> Control, float ControlWidth=320);
 TSharedRef<SWidget> ValueBox(TFunction<FText()> Value, TFunction<void(int32)> Step, TFunction<bool()> Enabled=nullptr,
                              TFunction<FSlateColor()> Color=nullptr, TSharedPtr<SWidget> Lead=nullptr, float Height=50);
 TSharedRef<SWidget> Slider(float Min, float Max, float StepSize, TFunction<float()> Get, TFunction<void(float)> Set, TFunction<FText()> Value, float ValueWidth);
 TSharedRef<SWidget> GraphicsPanel();
 TSharedRef<SWidget> ControlsPanel();
 void FindResolutions();
 void StepResolution(int32 Dir);
 void SetPreset(int32 P);
 void SetGroup(int32 G, int32 Level);
 FReply Apply();
 FReply Back();
 FReply Defaults();

 TFunction<void()> OnBack;
 FZSSettingsState Pending, Saved;
 TArray<FIntPoint> Resolutions;

 FButtonStyle ArrowStyle, ValueStyle, PrimaryStyle, BackStyle, QuietStyle;
 FSliderStyle SliderStyle;
 FSlateColorBrush White=FSlateColorBrush(FLinearColor::White);
};
