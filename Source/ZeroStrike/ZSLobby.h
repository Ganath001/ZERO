#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Styling/SlateTypes.h"

class AZSMode;

// The online lobby (Competitive and Teams games), before the match starts: both teams with who
// is ready and how many bots fill in, JOIN BLUE / JOIN RED, READY, INVITE FRIENDS and LEAVE.
// The host also picks the mode (Competitive or Teams) and the bots' difficulty, and starts the
// match. AZSHudPro shows it while AZSNetMatch::bLobby is true, with the mouse.
//
// Picks reported to OnPick: 20 join Blue, 21 join Red, 22 ready / not ready, 23 invite friends,
// 24 leave, 25 host: Competitive, 26 host: Teams, 27-29 host: bots easy / normal / hard,
// 30 host: start the match, 31 open the main menu (Esc).
class SZSLobby : public SCompoundWidget {
public:
 SLATE_BEGIN_ARGS(SZSLobby) {}
 SLATE_END_ARGS()

 void Construct(const FArguments& InArgs, TWeakObjectPtr<AZSMode> InMode, TFunction<void(int32)> InOnPick);
 virtual bool SupportsKeyboardFocus() const override {return true;}
 virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
 TSharedRef<SWidget> Button(const FText& Label, const FButtonStyle* Style, int32 Action, float Width, TAttribute<FText> Dynamic=TAttribute<FText>());
 TSharedRef<SWidget> TeamCard(int32 Team);
 FReply Pick(int32 Action);
 bool IsHost() const;

 TWeakObjectPtr<AZSMode> Mode;
 TFunction<void(int32)> OnPick;
 FButtonStyle Blue, RedStyle, Accept, Quiet;
};
