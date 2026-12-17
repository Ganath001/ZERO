#include "ZSLobby.h"
#include "ZSMenu.h"
#include "ZSMode.h"
#include "ZSRunner.h"
#include "ZSNetMatch.h"
#include "ZSArena.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "ZSLobby"

using namespace ZSUi;

namespace {
 FLinearColor Shade(const FLinearColor& C,float K,float A){return FLinearColor(C.R*K,C.G*K,C.B*K,A);}
 const AZSNetMatch* MatchOf(const TWeakObjectPtr<AZSMode>& M){return M.IsValid()?AZSNetMatch::Get(M.Get()):nullptr;}
 const AZSRunner* Me(const TWeakObjectPtr<AZSMode>& M){return M.IsValid()?M->Player.Get():nullptr;}
}

void SZSLobby::Construct(const FArguments& InArgs,TWeakObjectPtr<AZSMode> InMode,TFunction<void(int32)> InOnPick){
 Mode=InMode;
 OnPick=MoveTemp(InOnPick);
 const FLinearColor BlueC=AZSNetMatch::TeamColor(1), RedC=AZSNetMatch::TeamColor(0);
 Blue=ZSUi::Button(Shade(BlueC,.22f,.7f),Shade(BlueC,.34f,.8f),Shade(BlueC,.45f,.9f),BlueC,FLinearColor::White,Bone,FLinearColor::White,10);
 RedStyle=ZSUi::Button(Shade(RedC,.22f,.7f),Shade(RedC,.34f,.8f),Shade(RedC,.45f,.9f),RedC,FLinearColor::White,Bone,FLinearColor::White,10);
 Accept=ZSUi::Button(Shade(Teal,.2f,.75f),Shade(Teal,.32f,.85f),Shade(Teal,.42f,.9f),Teal,FLinearColor::White,Teal,FLinearColor::White,10);
 Quiet=ZSUi::Button(FLinearColor(.06f,.065f,.075f,.85f),FLinearColor(.1f,.105f,.115f,.9f),FLinearColor(.13f,.135f,.145f,.92f),FLinearColor(1,1,1,.12f),FLinearColor(1,1,1,.45f),Bone,FLinearColor::White,10);

 TWeakObjectPtr<AZSMode> M=Mode;
 auto HostOnly=[this]{return IsHost()?EVisibility::Visible:EVisibility::Collapsed;};
 auto GuestOnly=[this]{return IsHost()?EVisibility::Collapsed:EVisibility::Visible;};
 // A pick button that shows Chosen when its setting is the current one.
 auto Setting=[this](const FText& Label,int32 Action,float Width,TFunction<bool()> bOn){
  return SNew(SBox).WidthOverride(Width).HeightOverride(52)
  [
   SNew(SButton).ButtonStyle(&Quiet).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
   .ButtonColorAndOpacity_Lambda([bOn]{return bOn()?FSlateColor(FLinearColor(1,.85f,.45f,1)):FSlateColor(FLinearColor::White);})
   .OnClicked_Lambda([this,Action]{return Pick(Action);})
   [SNew(STextBlock).Text(Label).Font(Font(15,"Bold",100)).ColorAndOpacity_Lambda([bOn]{return bOn()?FSlateColor(Gold):FSlateColor(Bone);})]
  ];
 };

 ChildSlot
 [
  SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
  [
   Glass(
    SNew(SVerticalBox)
    // Title: the mode and what to do.
    +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,0,0,4)
    [SNew(STextBlock).Font(Font(40,"Bold",180)).ColorAndOpacity(Bone)
     .Text_Lambda([M]{const AZSNetMatch* Mt=MatchOf(M); return FText::FromString(Mt&&Mt->bComp?TEXT("LOBBY  -  COMPETITIVE"):TEXT("LOBBY  -  TEAMS"));})]
    +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,0,0,22)
    [SNew(STextBlock).Font(Font(14,"Regular",40)).ColorAndOpacity(Dim)
     .Text_Lambda([M]{
      const AZSNetMatch* Mt=MatchOf(M);
      return FText::FromString(Mt&&Mt->bComp
       ?TEXT("Rounds with the bomb, first to 7. Bots fill every empty slot.")
       :TEXT("Team deathmatch, first to 40 kills. Bots fill every empty slot."));})]
    // The two teams.
    +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
    [
     SNew(SHorizontalBox)
     +SHorizontalBox::Slot().AutoWidth().Padding(0,0,20,0)[TeamCard(1)]
     +SHorizontalBox::Slot().AutoWidth()[TeamCard(0)]
    ]
    // Your buttons.
    +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,22,0,0)
    [
     SNew(SHorizontalBox)
     +SHorizontalBox::Slot().AutoWidth().Padding(0,0,10,0)
     [Button(FText::GetEmpty(),&Accept,22,220,TAttribute<FText>::CreateLambda([M]{
       const AZSRunner* R=Me(M);
       return R&&R->bReady?LOCTEXT("NotReady","NOT READY"):LOCTEXT("Ready","READY");}))]
     +SHorizontalBox::Slot().AutoWidth().Padding(0,0,10,0)[Button(LOCTEXT("Invite","INVITE FRIENDS"),&Quiet,23,230)]
     +SHorizontalBox::Slot().AutoWidth()[Button(LOCTEXT("Leave","LEAVE"),&Quiet,24,140)]
    ]
    // Host: mode, bot difficulty, start.
    +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,26,0,0)
    [
     SNew(SVerticalBox).Visibility_Lambda(HostOnly)
     +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,0,0,10)
     [
      SNew(SHorizontalBox)
      +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,14,0)
      [SNew(STextBlock).Text(LOCTEXT("ModeLabel","MODE")).Font(Font(14,"Bold",120)).ColorAndOpacity(Dim)]
      +SHorizontalBox::Slot().AutoWidth().Padding(0,0,8,0)[Setting(LOCTEXT("Comp","COMPETITIVE"),25,190,[M]{const AZSNetMatch* Mt=MatchOf(M); return Mt&&Mt->bComp;})]
      +SHorizontalBox::Slot().AutoWidth().Padding(0,0,28,0)[Setting(LOCTEXT("Teams","TEAMS"),26,130,[M]{const AZSNetMatch* Mt=MatchOf(M); return Mt&&!Mt->bComp;})]
      +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,14,0)
      [SNew(STextBlock).Text(LOCTEXT("BotsLabel","BOTS")).Font(Font(14,"Bold",120)).ColorAndOpacity(Dim)]
      +SHorizontalBox::Slot().AutoWidth().Padding(0,0,8,0)[Setting(LOCTEXT("Easy","EASY"),27,110,[M]{const AZSNetMatch* Mt=MatchOf(M); return Mt&&Mt->BotLevel==0;})]
      +SHorizontalBox::Slot().AutoWidth().Padding(0,0,8,0)[Setting(LOCTEXT("Normal","NORMAL"),28,130,[M]{const AZSNetMatch* Mt=MatchOf(M); return Mt&&Mt->BotLevel==1;})]
      +SHorizontalBox::Slot().AutoWidth()[Setting(LOCTEXT("Hard","HARD"),29,110,[M]{const AZSNetMatch* Mt=MatchOf(M); return Mt&&Mt->BotLevel==2;})]
     ]
     +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
     [Button(FText::GetEmpty(),&Accept,30,380,TAttribute<FText>::CreateLambda([M]{
       int32 Ready=0,All=0;
       if(M.IsValid()) for(TActorIterator<AZSRunner> It(M->GetWorld());It;++It) if(It->Team<=1){++All; if(It->bReady) ++Ready;}
       return FText::FromString(FString::Printf(TEXT("START MATCH   (%d/%d READY)"),Ready,All));}))]
    ]
    +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,26,0,0)
    [
     SNew(STextBlock).Visibility_Lambda(GuestOnly).Font(Font(15,"Bold",80)).ColorAndOpacity(Teal)
     .Text_Lambda([M]{
      const AZSNetMatch* Mt=MatchOf(M);
      static const TCHAR* Levels[]={TEXT("EASY"),TEXT("NORMAL"),TEXT("HARD")};
      return FText::FromString(FString::Printf(TEXT("WAITING FOR THE HOST TO START   -   BOTS: %s"),Levels[Mt?FMath::Clamp<int32>(Mt->BotLevel,0,2):1]));})
    ]
    ,FLinearColor(.035f,.04f,.05f,.94f),FLinearColor(1,1,1,.14f),22,FMargin(44,36))
  ]
 ];
}

TSharedRef<SWidget> SZSLobby::TeamCard(int32 Team){
 TWeakObjectPtr<AZSMode> M=Mode;
 const FLinearColor C=AZSNetMatch::TeamColor(Team);
 return Glass(
  SNew(SBox).WidthOverride(420).MinDesiredHeight(300)
  [
   SNew(SVerticalBox)
   +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,4)
   [SNew(STextBlock).Font(Font(26,"Bold",160)).ColorAndOpacity(C).Text(FText::FromString(AZSNetMatch::TeamName(Team)))]
   +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,14)
   [SNew(STextBlock).Font(Font(12,"Regular",40)).ColorAndOpacity(Dim)
    .Text_Lambda([M,Team]{
     const AZSNetMatch* Mt=MatchOf(M);
     const bool bAtk=Team==1;  // Blue attacks rounds 1-6
     return FText::FromString(Mt&&Mt->bComp?(bAtk?TEXT("ATTACKS FIRST (CARRIES THE BOMB)"):TEXT("DEFENDS FIRST")):TEXT(""));})]
   // People, with ready marks, then the bots that fill the rest.
   +SVerticalBox::Slot().FillHeight(1)
   [SNew(STextBlock).Font(Font(17,"Bold",40)).ColorAndOpacity(Bone).LineHeightPercentage(1.35f)
    .Text_Lambda([M,Team]{
     FString S;
     int32 People=0;
     if(M.IsValid()) for(TActorIterator<AZSRunner> It(M->GetWorld());It;++It) if(It->Team==Team){
      ++People;
      S+=FString::Printf(TEXT("%s%s%s\n"),*It->NetName(),It->bReady?TEXT("   READY"):TEXT(""),M->Player.Get()==*It?TEXT("   (YOU)"):TEXT(""));
     }
     const int32 Bots=FMath::Max(0,AZSNetMatch::TeamSize-People);
     if(Bots>0) S+=FString::Printf(TEXT("+ %d BOT%s"),Bots,Bots>1?TEXT("S"):TEXT(""));
     return FText::FromString(S);})]
   +SVerticalBox::Slot().AutoHeight().Padding(0,14,0,0)
   [Button(FText::FromString(FString::Printf(TEXT("JOIN %s"),AZSNetMatch::TeamName(Team))),Team==1?&Blue:&RedStyle,Team==1?20:21,372)]
  ],FLinearColor(.05f,.055f,.065f,.9f),WithAlpha(C,.45f),18,FMargin(24,20));
}

TSharedRef<SWidget> SZSLobby::Button(const FText& Label,const FButtonStyle* Style,int32 Action,float Width,TAttribute<FText> Dynamic){
 TAttribute<FText> Text=Dynamic.IsSet()?Dynamic:TAttribute<FText>(Label);
 return SNew(SBox).WidthOverride(Width).HeightOverride(58)
 [
  SNew(SButton).ButtonStyle(Style).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
  .OnClicked_Lambda([this,Action]{return Pick(Action);})
  [SNew(STextBlock).Text(Text).Font(Font(16,"Bold",120)).ColorAndOpacity(FSlateColor::UseForeground())]
 ];
}

bool SZSLobby::IsHost() const {
 const AZSMode* M=Mode.Get();
 return M&&M->GetNetMode()!=NM_Client;
}

FReply SZSLobby::Pick(int32 Action){
 if(OnPick) OnPick(Action);
 return FReply::Handled();
}

FReply SZSLobby::OnKeyDown(const FGeometry& MyGeometry,const FKeyEvent& InKeyEvent){
 const FKey K=InKeyEvent.GetKey();
 if(K==EKeys::Escape||K==EKeys::M) return Pick(31);
 return SCompoundWidget::OnKeyDown(MyGeometry,InKeyEvent);
}

#undef LOCTEXT_NAMESPACE
