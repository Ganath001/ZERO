#include "ZSBuyMenu.h"
#include "ZSMode.h"
#include "ZSRunner.h"
#include "ZSWeapons.h"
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

#define LOCTEXT_NAMESPACE "ZSBuyMenu"

namespace {
const FLinearColor Bone(.93f,.91f,.87f,1), Dim(.93f,.91f,.87f,.55f), Faint(.93f,.91f,.87f,.3f);
const FLinearColor Red(1,.27f,.33f,1), Teal(.2f,.95f,.78f,1), Gold(1,.62f,.2f,1), Shield(.45f,.75f,1,1);
const FLinearColor Ink(.02f,.035f,.05f,1);

FSlateFontInfo BuyFont(int32 Size,const ANSICHAR* Face="Bold",int32 Spacing=0){
 FSlateFontInfo F=FCoreStyle::GetDefaultFontStyle(Face,Size);
 F.LetterSpacing=Spacing;
 return F;
}

FText Money(int32 Amount){
 return FText::FromString(FString::Printf(TEXT("$ %s"),*FText::AsNumber(Amount).ToString()));
}
}

void SZSBuyMenu::Construct(const FArguments& InArgs,TWeakObjectPtr<AZSMode> InMode){
 Mode=InMode;
 CardStyle.SetNormal(FSlateRoundedBoxBrush(FLinearColor(1,1,1,.04f),6,FLinearColor(1,1,1,.09f),1.f));
 CardStyle.SetHovered(FSlateRoundedBoxBrush(FLinearColor(Gold.R,Gold.G,Gold.B,.13f),6,FLinearColor(Gold.R,Gold.G,Gold.B,.9f),1.5f));
 CardStyle.SetPressed(FSlateRoundedBoxBrush(FLinearColor(Gold.R,Gold.G,Gold.B,.26f),6,FLinearColor(Gold.R,Gold.G,Gold.B,.9f),1.5f));
 CardStyle.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(1,1,1,.02f),6,FLinearColor(1,1,1,.05f),1.f));
 CardStyle.SetNormalPadding(FMargin(0)); CardStyle.SetPressedPadding(FMargin(0,1,0,0));
 CardStyle.SetNormalForeground(FSlateColor(Bone)); CardStyle.SetHoveredForeground(FSlateColor(FLinearColor::White));
 CardStyle.SetPressedForeground(FSlateColor(FLinearColor::White)); CardStyle.SetDisabledForeground(FSlateColor(Faint));
 CloseStyle=CardStyle;
 CloseStyle.SetHovered(FSlateRoundedBoxBrush(FLinearColor(1,1,1,.1f),6,FLinearColor(1,1,1,.5f),1.5f));
 CloseStyle.SetPressed(FSlateRoundedBoxBrush(FLinearColor(1,1,1,.16f),6,FLinearColor(1,1,1,.5f),1.5f));

 // Header: title, phase and timer on the left; credits on the right.
 TSharedRef<SWidget> Header=SNew(SHorizontalBox)
  +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
  [
   SNew(SVerticalBox)
   +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("Title","ARMORY")).Font(BuyFont(40,"Bold",80)).ColorAndOpacity(Bone)]
   +SVerticalBox::Slot().AutoHeight().Padding(0,6,0,0)
   [
    SNew(STextBlock).Font(BuyFont(12,"Bold",200)).ColorAndOpacity(Gold)
    .Text_Lambda([this]{
      const AZSMode* M=Mode.Get();
      if(!M) return FText::GetEmpty();
      if(M->FreeShop()) return LOCTEXT("Free","EVERYTHING FREE OUTSIDE COMPETITIVE");
      const FString Phase=M->Econ.PistolRound()?TEXT("PISTOL ROUND"):FString::Printf(TEXT("ROUND %d"),M->Econ.Round);
      return FText::FromString(FString::Printf(TEXT("%s   -   BUY PHASE  %ds"),*Phase,FMath::CeilToInt(M->Econ.Buy)));
     })
   ]
  ]
  +SHorizontalBox::Slot().FillWidth(1)[SNew(SSpacer)]
  +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0,0,28,0)
  [
   SNew(SVerticalBox)
   +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[SNew(STextBlock).Text(LOCTEXT("Credits","CREDITS")).Font(BuyFont(10,"Bold",300)).ColorAndOpacity(Dim)]
   +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
   [
    SNew(STextBlock).Font(BuyFont(36,"Bold",40)).ColorAndOpacity(Gold)
    .Text_Lambda([this]{
      const AZSMode* M=Mode.Get();
      if(!M) return FText::GetEmpty();
      return M->FreeShop()?LOCTEXT("Inf","FREE"):Money(M->Econ.Credits);
     })
   ]
  ]
  +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)
  [
   SNew(SBox).WidthOverride(48).HeightOverride(48)
   [
    SNew(SButton).ButtonStyle(&CloseStyle).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
    .OnClicked_Lambda([this]{return Close();})
    [SNew(STextBlock).Text(LOCTEXT("X","X")).Font(BuyFont(16,"Bold")).ColorAndOpacity(FSlateColor::UseForeground())]
   ]
  ];

 TSharedRef<SWidget> Columns=SNew(SHorizontalBox)
  +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,14,0)[Column(LOCTEXT("Side","SIDEARMS"),{0,1})]
  +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,14,0)[Column(LOCTEXT("Smg","SMG"),{2})]
  +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,14,0)[Column(LOCTEXT("Rifle","RIFLES"),{3,4})]
  +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,14,0)[Column(LOCTEXT("Sniper","SNIPERS"),{5,6})]
  +SHorizontalBox::Slot().FillWidth(1)[Column(LOCTEXT("Shields","SHIELDS"),{ZSWeapons::Count,ZSWeapons::Count+1})];

 ChildSlot
 [
  SNew(SOverlay)
  +SOverlay::Slot()[SNew(SImage).Image(&White).ColorAndOpacity(FLinearColor(0,0,0,.35f))]
  +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
  [
   SNew(SBox).WidthOverride(1320)
   [
    SNew(SBackgroundBlur).BlurStrength(14).Padding(FMargin(0))
    [
     SNew(SBorder).BorderImage(&White).BorderBackgroundColor(FLinearColor(Ink.R,Ink.G,Ink.B,.86f)).Padding(FMargin(48,40,48,32))
     [
      SNew(SVerticalBox)
      +SVerticalBox::Slot().AutoHeight()[Header]
      +SVerticalBox::Slot().AutoHeight().Padding(0,18,0,26)[SNew(SBox).HeightOverride(2)[SNew(SImage).Image(&White).ColorAndOpacity(FLinearColor(Gold.R,Gold.G,Gold.B,.6f))]]
      +SVerticalBox::Slot().AutoHeight()[Columns]
      +SVerticalBox::Slot().AutoHeight().Padding(0,26,0,0)
      [
       SNew(STextBlock).Font(BuyFont(10,"Regular",150)).ColorAndOpacity(FLinearColor(1,1,1,.4f))
       .Text(LOCTEXT("Keys","CLICK TO BUY   -   B / ESC CLOSE   -   F READY UP   -   DIE AND YOU LOSE WHAT YOU BOUGHT"))
      ]
     ]
    ]
   ]
  ]
 ];
}

TSharedRef<SWidget> SZSBuyMenu::Column(const FText& Title,std::initializer_list<int32> Items){
 TSharedRef<SVerticalBox> Box=SNew(SVerticalBox)
  +SVerticalBox::Slot().AutoHeight().Padding(2,0,0,12)[SNew(STextBlock).Text(Title).Font(BuyFont(11,"Bold",300)).ColorAndOpacity(Dim)];
 for(int32 Item:Items) Box->AddSlot().AutoHeight().Padding(0,0,0,12)[Card(Item)];
 return Box;
}

FText SZSBuyMenu::Detail(int32 Item) const{
 if(Item>=ZSWeapons::Count) return FText::FromString(FString::Printf(TEXT("+%d SHIELD"),ZSWeapons::Shields[Item-ZSWeapons::Count].Amount));
 const FZSWeapon& W=ZSWeapons::List[Item];
 return FText::FromString(FString::Printf(TEXT("%d DMG   -   %d RDS   -   %d RPM"),W.Damage,W.Capacity,FMath::RoundToInt(60.f/W.Interval)));
}

TSharedRef<SWidget> SZSBuyMenu::Card(int32 Item){
 const FLinearColor Accent=Item>=ZSWeapons::Count?Shield:Item==ZSWeapons::Vermillion?Red:Gold;
 auto Owned=[this,Item]{const AZSMode* M=Mode.Get(); return M&&M->Owns(Item);};
 return SNew(SBox).HeightOverride(112)
 [
  SNew(SButton).ButtonStyle(&CardStyle).Cursor(EMouseCursor::Hand)
  .IsEnabled_Lambda([this,Item,Owned]{const AZSMode* M=Mode.Get(); return M&&!Owned()&&M->CanAfford(Item);})
  .OnClicked_Lambda([this,Item]{if(AZSMode* M=Mode.Get()) M->Purchase(Item); return FReply::Handled();})
  [
   SNew(SHorizontalBox)
   +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(4)[SNew(SImage).Image(&White).ColorAndOpacity(Accent)]]
   +SHorizontalBox::Slot().FillWidth(1).Padding(18,14,16,14)
   [
    SNew(SVerticalBox)
    +SVerticalBox::Slot().AutoHeight()
    [
     SNew(STextBlock).Text(FText::FromString(ZSWeapons::ItemName(Item))).Font(BuyFont(16,"Bold",80)).ColorAndOpacity(FSlateColor::UseForeground())
    ]
    +SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)
    [
     SNew(STextBlock).Text(Detail(Item)).Font(BuyFont(9,"Regular",60)).ColorAndOpacity(Dim)
    ]
    +SVerticalBox::Slot().FillHeight(1)[SNew(SSpacer)]
    +SVerticalBox::Slot().AutoHeight()
    [
     SNew(STextBlock).Font(BuyFont(15,"Bold",40))
     .Text_Lambda([this,Item,Owned]{
       const AZSMode* M=Mode.Get();
       if(Owned()) return LOCTEXT("Owned","OWNED");
       if(M&&M->FreeShop()) return LOCTEXT("FreeTag","FREE");
       return ZSWeapons::Price(Item)?Money(ZSWeapons::Price(Item)):LOCTEXT("Zero","FREE");
      })
     .ColorAndOpacity_Lambda([this,Item,Owned]{
       const AZSMode* M=Mode.Get();
       if(Owned()) return FSlateColor(Teal);
       return FSlateColor(M&&M->CanAfford(Item)?Gold:Red);
      })
    ]
   ]
  ]
 ];
}

FReply SZSBuyMenu::Close(){
 if(AZSMode* M=Mode.Get()) M->CloseBuy();
 return FReply::Handled();
}

FReply SZSBuyMenu::OnKeyDown(const FGeometry& MyGeometry,const FKeyEvent& InKeyEvent){
 const FKey K=InKeyEvent.GetKey();
 if(K==EKeys::B||K==EKeys::Escape) return Close();
 if(K==EKeys::F){if(AZSMode* M=Mode.Get()){M->SkipBuy(); M->CloseBuy();} return FReply::Handled();}
 return SCompoundWidget::OnKeyDown(MyGeometry,InKeyEvent);
}

#undef LOCTEXT_NAMESPACE
