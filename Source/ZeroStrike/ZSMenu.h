#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Styling/SlateTypes.h"
#include "Brushes/SlateColorBrush.h"

// Zero Strike's main menu, as a real Slate widget: every button takes mouse hover and clicks,
// and the keyboard works too (1/2/3 pick a mode, Esc resumes). AZSHudPro puts it on screen
// while AZSMode::bMenuOpen is true, switches the input to UI-only with the cursor showing,
// and gives the game the mouse back when the menu closes.
//
// Picks reported to OnPick: 1 Competitive, 2 Free Roam, 3 Range, 4 Resume, 5 Quit.
// SETTINGS opens the settings page (ZSSettings.h) inside this widget; BACK returns here.
class SZSSettings;
class SWidgetSwitcher;

class SZSMenu : public SCompoundWidget {
public:
 SLATE_BEGIN_ARGS(SZSMenu) : _CanResume(false), _RP(0), _Current(0) {}
  SLATE_ARGUMENT(bool, CanResume)
  SLATE_ARGUMENT(int32, RP)
  SLATE_ARGUMENT(int32, Current)  // mode being played (0 none), shown as "PLAYING"
 SLATE_END_ARGS()

 void Construct(const FArguments& InArgs, TFunction<void(int32)> InOnPick);
 virtual bool SupportsKeyboardFocus() const override {return true;}
 virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
 TSharedRef<SWidget> ModeButton(int32 Action, const FText& Title, const FText& Sub, const FText& Tag, const FLinearColor& Accent, int32 Current);
 TSharedRef<SWidget> PlainButton(int32 Action, const FText& Label, const FButtonStyle* Style);
 FReply Pick(int32 Action);
 FReply OpenSettings();
 void CloseSettings();

 TSharedPtr<SWidgetSwitcher> Pages;  // 0 main menu, 1 settings
 TSharedPtr<SZSSettings> Settings;
 TSharedPtr<class SBox> SettingsHost;

 TFunction<void(int32)> OnPick;
 // Styles and brushes live here so the widgets can point at them.
 FButtonStyle ModeStyle[3];
 FButtonStyle PrimaryStyle, QuietStyle;
 FSlateColorBrush White=FSlateColorBrush(FLinearColor::White);
};
