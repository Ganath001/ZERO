#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Styling/SlateTypes.h"
#include "Brushes/SlateColorBrush.h"

class AZSMode;

// The buy menu (B): every gun and shield as a clickable card, grouped in columns (sidearms,
// SMG, rifles, snipers, shields), with your credits and the buy-phase timer on top. Same clean
// look as the main menu (ZSMenu.h). AZSHudPro shows it while AZSMode::bBuyOpen is true with
// UI-only input and the cursor showing. Click a card to buy; B, Esc or the X closes it.
// Prices, owned and affordable states are read live from the game mode every frame.
class SZSBuyMenu : public SCompoundWidget {
public:
 SLATE_BEGIN_ARGS(SZSBuyMenu) {}
 SLATE_END_ARGS()

 void Construct(const FArguments& InArgs, TWeakObjectPtr<AZSMode> InMode);
 virtual bool SupportsKeyboardFocus() const override {return true;}
 virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
 TSharedRef<SWidget> Column(const FText& Title, std::initializer_list<int32> Items);
 TSharedRef<SWidget> Card(int32 Item);
 FText Detail(int32 Item) const;
 FReply Close();

 TWeakObjectPtr<AZSMode> Mode;
 FButtonStyle CardStyle, CloseStyle;
 FSlateColorBrush White=FSlateColorBrush(FLinearColor::White);
};
