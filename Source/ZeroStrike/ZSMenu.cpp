#include "ZSMenu.h"
#include "ZSSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "ZSMenu"

namespace {
const FLinearColor Bone(.93f,.91f,.87f,1), Dim(.93f,.91f,.87f,.55f), Red(1,.27f,.33f,1), Teal(.2f,.95f,.78f,1), Gold(1,.62f,.2f,1);
const FLinearColor Ink(.02f,.035f,.05f,1);

FSlateFontInfo MenuFont(int32 Size,const ANSICHAR* Face="Bold",int32 Spacing=0){
 FSlateFontInfo F=FCoreStyle::GetDefaultFontStyle(Face,Size);
 F.LetterSpacing=Spacing;
 return F;
}

FButtonStyle MakeStyle(const FLinearColor& Normal,const FLinearColor& Hover,const FLinearColor& Press,const FLinearColor& Outline,const FLinearColor& HoverOutline,const FLinearColor& Fore,const FLinearColor& HoverFore,float Radius){
 FButtonStyle S;
 S.SetNormal(FSlateRoundedBoxBrush(Normal,Radius,Outline,1.f));
 S.SetHovered(FSlateRoundedBoxBrush(Hover,Radius,HoverOutline,1.5f));
 S.SetPressed(FSlateRoundedBoxBrush(Press,Radius,HoverOutline,1.5f));
 S.SetDisabled(FSlateRoundedBoxBrush(Normal,Radius,Outline,1.f));
 S.SetNormalPadding(FMargin(0)); S.SetPressedPadding(FMargin(0,1,0,0));
 S.SetNormalForeground(FSlateColor(Fore)); S.SetHoveredForeground(FSlateColor(HoverFore)); S.SetPressedForeground(FSlateColor(HoverFore));
 return S;
}

struct FRank {int32 From; const TCHAR* Name;};
const FRank Ranks[]={{0,TEXT("RECRUIT")},{100,TEXT("OPERATIVE")},{250,TEXT("SPECIALIST")},{450,TEXT("VETERAN")},{700,TEXT("ELITE")},{1000,TEXT("ZERO")}};
}

void SZSMenu::Construct(const FArguments& InArgs,TFunction<void(int32)> InOnPick){
 OnPick=MoveTemp(InOnPick);
 const FLinearColor Accents[3]={Red,Teal,Gold};
 for(int32 I=0;I<3;++I){
  const FLinearColor A=Accents[I];
  ModeStyle[I]=MakeStyle(FLinearColor(1,1,1,.035f),FLinearColor(A.R,A.G,A.B,.16f),FLinearColor(A.R,A.G,A.B,.3f),FLinearColor(1,1,1,.08f),FLinearColor(A.R,A.G,A.B,.9f),Bone,FLinearColor::White,16);
 }
 PrimaryStyle=MakeStyle(FLinearColor(Red.R,Red.G,Red.B,.92f),Red,FLinearColor(.75f,.18f,.24f,1),FLinearColor(0,0,0,0),FLinearColor(1,1,1,.6f),FLinearColor::White,FLinearColor::White,16);
 QuietStyle=MakeStyle(FLinearColor(1,1,1,0),FLinearColor(1,1,1,.08f),FLinearColor(1,1,1,.14f),FLinearColor(1,1,1,.12f),FLinearColor(1,1,1,.45f),Dim,Bone,16);

 int32 Tier=0; for(int32 I=0;I<(int32)UE_ARRAY_COUNT(Ranks);++I) if(InArgs._RP>=Ranks[I].From) Tier=I;
 const FText RankText=FText::FromString(FString::Printf(TEXT("%s   %d RP"),Ranks[Tier].Name,InArgs._RP));

 TSharedRef<SVerticalBox> Column=SNew(SVerticalBox)
  // Title.
  +SVerticalBox::Slot().AutoHeight()
  [
   SNew(SHorizontalBox)
   +SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Text(LOCTEXT("Zero","ZERO")).Font(MenuFont(56,"Bold",60)).ColorAndOpacity(Bone)]
   +SHorizontalBox::Slot().AutoWidth().Padding(16,0,0,0)[SNew(STextBlock).Text(LOCTEXT("Strike","STRIKE")).Font(MenuFont(56,"Bold",60)).ColorAndOpacity(Red)]
  ]
  +SVerticalBox::Slot().AutoHeight().Padding(0,6,0,0)
  [
   SNew(SHorizontalBox)
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(48).HeightOverride(3)[SNew(SImage).Image(&White).ColorAndOpacity(Red)]]
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14,0,0,0)[SNew(STextBlock).Text(LOCTEXT("Tag","TACTICAL SHOOTER  /  STILLPOINT UNDERGROUND")).Font(MenuFont(11,"Regular",200)).ColorAndOpacity(Dim)]
  ]
  +SVerticalBox::Slot().AutoHeight().Padding(0,56,0,14)
  [
   SNew(STextBlock).Text(LOCTEXT("Pick","SELECT MODE")).Font(MenuFont(11,"Bold",300)).ColorAndOpacity(Dim)
  ];

 if(InArgs._CanResume){
  Column->AddSlot().AutoHeight().Padding(0,0,0,18)
  [
   SNew(SBox).HeightOverride(56)
   [
    SNew(SButton).ButtonStyle(&PrimaryStyle).HAlign(HAlign_Center).VAlign(VAlign_Center)
    .OnClicked_Lambda([this]{return Pick(4);})
    [SNew(STextBlock).Text(LOCTEXT("Resume","RESUME")).Font(MenuFont(18,"Bold",200)).ColorAndOpacity(FSlateColor::UseForeground())]
   ]
  ];
 }
 Column->AddSlot().AutoHeight().Padding(0,0,0,12)[ModeButton(1,LOCTEXT("Comp","COMPETITIVE"),LOCTEXT("CompSub","5 sentinels  -  2 minute rounds  -  ranked RP"),LOCTEXT("CompTag","RANKED"),Red,InArgs._Current)];
 Column->AddSlot().AutoHeight().Padding(0,0,0,12)[ModeButton(2,LOCTEXT("Roam","FREE ROAM"),LOCTEXT("RoamSub","Face Veil in Stillpoint  -  respawns, no clock"),LOCTEXT("RoamTag","EXPLORE"),Teal,InArgs._Current)];
 Column->AddSlot().AutoHeight().Padding(0,0,0,12)[ModeButton(3,LOCTEXT("Range","RANGE"),LOCTEXT("RangeSub","Targets at 10 to 40 m that never shoot back"),LOCTEXT("RangeTag","PRACTICE"),Gold,InArgs._Current)];
 Column->AddSlot().FillHeight(1)[SNew(SSpacer)];
 Column->AddSlot().AutoHeight().Padding(0,0,0,16)
 [
  SNew(SHorizontalBox)
  +SHorizontalBox::Slot().AutoWidth()
  [
   SNew(SBox).WidthOverride(170).HeightOverride(44)
   [
    SNew(SButton).ButtonStyle(&QuietStyle).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
    .OnClicked_Lambda([this]{return OpenSettings();})
    [SNew(STextBlock).Text(LOCTEXT("Settings","SETTINGS")).Font(MenuFont(13,"Bold",200)).ColorAndOpacity(FSlateColor::UseForeground())]
   ]
  ]
  +SHorizontalBox::Slot().AutoWidth().Padding(10,0,0,0)
  [
   SNew(SBox).WidthOverride(120).HeightOverride(44)[PlainButton(5,LOCTEXT("Quit","QUIT"),&QuietStyle)]
  ]
  +SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right).VAlign(VAlign_Center)
  [
   SNew(STextBlock).Text(RankText).Font(MenuFont(12,"Bold",150)).ColorAndOpacity(Gold)
  ]
 ];
 Column->AddSlot().AutoHeight()
 [
  SNew(STextBlock).Text(InArgs._CanResume?LOCTEXT("KeysR","CLICK A MODE   -   1 2 3 QUICK PICK   -   ESC RESUME"):LOCTEXT("Keys","CLICK A MODE   -   1 2 3 QUICK PICK")).Font(MenuFont(10,"Regular",150)).ColorAndOpacity(FLinearColor(1,1,1,.35f))
 ];

 TSharedRef<SWidget> Main=SNew(SOverlay)
  // Dim the live scene, more on the left behind the column.
  +SOverlay::Slot()[SNew(SImage).Image(&White).ColorAndOpacity(FLinearColor(0,0,0,.30f))]
  +SOverlay::Slot().HAlign(HAlign_Left)
  [
   SNew(SBox).WidthOverride(640)
   [
    SNew(SBackgroundBlur).BlurStrength(14).Padding(FMargin(0))
    [
     SNew(SBorder).BorderImage(&White).BorderBackgroundColor(FLinearColor(Ink.R,Ink.G,Ink.B,.78f)).Padding(FMargin(72,88,72,48))
     [
      Column
     ]
    ]
   ]
  ]
  // Thin red edge on the column.
  +SOverlay::Slot().HAlign(HAlign_Left).Padding(640,0,0,0)
  [
   SNew(SBox).WidthOverride(2)[SNew(SImage).Image(&White).ColorAndOpacity(FLinearColor(Red.R,Red.G,Red.B,.7f))]
  ];

 // Page 0 the menu above, page 1 the settings page (built when first opened).
 ChildSlot
 [
  SAssignNew(Pages,SWidgetSwitcher).WidgetIndex(0)
  +SWidgetSwitcher::Slot()[Main]
  +SWidgetSwitcher::Slot()[SAssignNew(SettingsHost,SBox)]
 ];
}

TSharedRef<SWidget> SZSMenu::ModeButton(int32 Action,const FText& Title,const FText& Sub,const FText& TagText,const FLinearColor& Accent,int32 Current){
 const bool Playing=Current==Action;
 return SNew(SBox).HeightOverride(92)
 [
  SNew(SButton).ButtonStyle(&ModeStyle[FMath::Clamp(Action-1,0,2)]).Cursor(EMouseCursor::Hand)
  .OnClicked_Lambda([this,Action]{return Pick(Action);})
  [
   SNew(SHorizontalBox)
   +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(5)[SNew(SImage).Image(&White).ColorAndOpacity(Accent)]]
   +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(22,0,0,0)
   [
    SNew(SVerticalBox)
    +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(Title).Font(MenuFont(24,"Bold",120)).ColorAndOpacity(FSlateColor::UseForeground())]
    +SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)[SNew(STextBlock).Text(Sub).Font(MenuFont(11,"Regular",40)).ColorAndOpacity(Dim)]
   ]
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12,0,8,0)
   [
    SNew(STextBlock).Text(Playing?LOCTEXT("Restart","RESTART"):TagText).Font(MenuFont(10,"Bold",200)).ColorAndOpacity(Accent)
   ]
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4,0,20,0)
   [
    SNew(STextBlock).Text(LOCTEXT("Play",">")).Font(MenuFont(22,"Bold")).ColorAndOpacity(FSlateColor::UseForeground())
   ]
  ]
 ];
}

TSharedRef<SWidget> SZSMenu::PlainButton(int32 Action,const FText& Label,const FButtonStyle* Style){
 return SNew(SButton).ButtonStyle(Style).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
  .OnClicked_Lambda([this,Action]{return Pick(Action);})
  [SNew(STextBlock).Text(Label).Font(MenuFont(13,"Bold",200)).ColorAndOpacity(FSlateColor::UseForeground())];
}

FReply SZSMenu::Pick(int32 Action){
 if(OnPick) OnPick(Action);
 return FReply::Handled();
}

FReply SZSMenu::OpenSettings(){
 if(!Pages.IsValid()||!SettingsHost.IsValid()) return FReply::Handled();
 // A fresh page each time, so it starts from what is saved now.
 TWeakPtr<SZSMenu> Weak=StaticCastSharedRef<SZSMenu>(AsShared());
 Settings=SNew(SZSSettings,[Weak]{if(TSharedPtr<SZSMenu> M=Weak.Pin()) M->CloseSettings();});
 SettingsHost->SetContent(Settings.ToSharedRef());
 Pages->SetActiveWidgetIndex(1);
 if(FSlateApplication::IsInitialized()) FSlateApplication::Get().SetKeyboardFocus(Settings,EFocusCause::SetDirectly);
 return FReply::Handled();
}

void SZSMenu::CloseSettings(){
 // The page stays alive (hidden) until the next open: this runs from inside its own BACK click.
 if(Pages.IsValid()) Pages->SetActiveWidgetIndex(0);
 if(FSlateApplication::IsInitialized()) FSlateApplication::Get().SetKeyboardFocus(SharedThis(this),EFocusCause::SetDirectly);
}

FReply SZSMenu::OnKeyDown(const FGeometry& MyGeometry,const FKeyEvent& InKeyEvent){
 // The settings page handles its own keys; nothing behind it reacts while it's open.
 if(Pages.IsValid()&&Pages->GetActiveWidgetIndex()==1) return FReply::Handled();
 const FKey K=InKeyEvent.GetKey();
 if(K==EKeys::One) return Pick(1);
 if(K==EKeys::Two) return Pick(2);
 if(K==EKeys::Three) return Pick(3);
 if(K==EKeys::Escape||K==EKeys::M) return Pick(4);
 return SCompoundWidget::OnKeyDown(MyGeometry,InKeyEvent);
}

#undef LOCTEXT_NAMESPACE
