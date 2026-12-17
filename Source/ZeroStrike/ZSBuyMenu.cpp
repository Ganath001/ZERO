#include "ZSBuyMenu.h"
#include "ZSMenu.h"
#include "ZSMode.h"
#include "ZSRunner.h"
#include "ZSWeapons.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"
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
const FLinearColor Red(1,.25f,.27f,1), Teal(.22f,.92f,.8f,1), Gold(1,.76f,.26f,1), ShieldBlue(.45f,.75f,1,1);
const FLinearColor Ink(.035f,.04f,.05f,1);

FSlateFontInfo BuyFont(int32 Size,const ANSICHAR* Face="Bold",int32 Spacing=0){
 FSlateFontInfo F=FCoreStyle::GetDefaultFontStyle(Face,Size);
 F.LetterSpacing=Spacing;
 return F;
}

FText Money(int32 Amount){
 return FText::FromString(FString::Printf(TEXT("$ %s"),*FText::AsNumber(Amount).ToString()));
}

float EaseOut(float X){X=FMath::Clamp(X,0.f,1.f); return 1-(1-X)*(1-X)*(1-X);}

float SlateDt(){return FSlateApplication::IsInitialized()?FMath::Min(FSlateApplication::Get().GetDeltaTime(),.1f):.016f;}

// Side-view outline of a gun, drawn from its placeholder shape (ZSWeapons::Shape): each box is
// filled with a soft tint and traced with a thin line, so the card reads like a schematic.
// Weapon < 0 draws a shield badge instead (-1 light, -2 heavy). Hot (0..1, eased here) slides
// the gun forward a little and brightens it.
class SZSGunGlyph : public SLeafWidget {
public:
 SLATE_BEGIN_ARGS(SZSGunGlyph) : _Weapon(0) {}
  SLATE_ARGUMENT(int32, Weapon)
  SLATE_ATTRIBUTE(bool, Hot)
  SLATE_ATTRIBUTE(FLinearColor, Accent)
 SLATE_END_ARGS()

 void Construct(const FArguments& In){Weapon=In._Weapon; Hot=In._Hot; Accent=In._Accent;}
 virtual FVector2D ComputeDesiredSize(float) const override {return FVector2D(200,62);}

 virtual int32 OnPaint(const FPaintArgs& Args,const FGeometry& Geo,const FSlateRect& Cull,FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle& Style,bool bParentEnabled) const override{
  HotAmt=FMath::FInterpTo(HotAmt,Hot.Get(false)?1.f:0.f,SlateDt(),14.f);
  const FLinearColor Tint=Style.GetColorAndOpacityTint();
  const FLinearColor A=Accent.Get(Gold);
  const FVector2f Size(Geo.GetLocalSize());
  auto Mul=[&](FLinearColor C){return C*Tint;};
  auto Poly=[&](const TArray<FVector2f>& P,FLinearColor C,float T,int32 L){
   FSlateDrawElement::MakeLines(Out,L,Geo.ToPaintGeometry(),P,ESlateDrawEffect::None,Mul(C),true,T);
  };

  if(Weapon<0){
   // Shield badge: a pointed crest with one (light) or two (heavy) chevrons.
   const float H=Size.Y*.9f, W=H*.8f, CX=Size.X*.5f+HotAmt*3, Top=(Size.Y-H)/2;
   TArray<FVector2f> Crest={{CX,Top},{CX+W/2,Top+H*.18f},{CX+W/2,Top+H*.55f},{CX,Top+H},{CX-W/2,Top+H*.55f},{CX-W/2,Top+H*.18f},{CX,Top}};
   Poly(Crest,FMath::Lerp(Alpha(A,.75f),A,HotAmt),1.6f,Layer+1);
   for(int32 I=0;I<-Weapon;++I){
    const float Y=Top+H*(.38f+.2f*I);
    Poly({{CX-W*.28f,Y},{CX,Y+H*.12f},{CX+W*.28f,Y}},Alpha(A,.55f+.45f*HotAmt),2.2f,Layer+1);
   }
   return Layer+1;
  }

  // Corners of every box, in cm, side view (X forward, Z up).
  const TArrayView<const FZSGunPart> Parts=ZSWeapons::Shape(Weapon);
  struct FBox {FVector2f C,Dir,N; float L,H; uint8 Tone;};
  TArray<FBox> Boxes;
  FVector2f Lo(1e9f,1e9f), Hi(-1e9f,-1e9f);
  for(const FZSGunPart& P:Parts){
   const float R=FMath::DegreesToRadians(P.Pitch);
   FBox B{FVector2f(P.X,P.Z),FVector2f(FMath::Cos(R),FMath::Sin(R)),FVector2f(-FMath::Sin(R),FMath::Cos(R)),P.L,P.H,P.Tone};
   for(float SX:{-.5f,.5f}) for(float SY:{-.5f,.5f}){
    const FVector2f V=B.C+B.Dir*(SX*P.L)+B.N*(SY*P.H);
    Lo=FVector2f(FMath::Min(Lo.X,V.X),FMath::Min(Lo.Y,V.Y)); Hi=FVector2f(FMath::Max(Hi.X,V.X),FMath::Max(Hi.Y,V.Y));
   }
   Boxes.Add(B);
  }
  // Fit, centred; Z up becomes screen up.
  const float Pad=4, Scale=FMath::Min((Size.X-2*Pad)/FMath::Max(Hi.X-Lo.X,1.f),(Size.Y-2*Pad)/FMath::Max(Hi.Y-Lo.Y,1.f));
  const FVector2f Off((Size.X-(Hi.X-Lo.X)*Scale)/2+HotAmt*6,(Size.Y-(Hi.Y-Lo.Y)*Scale)/2);
  auto ToScreen=[&](FVector2f V){return FVector2f(Off.X+(V.X-Lo.X)*Scale,Off.Y+(Hi.Y-V.Y)*Scale);};

  const FLinearColor Fill[3]={Alpha(Bone,.13f+.07f*HotAmt),Alpha(Bone,.07f+.05f*HotAmt),Alpha(A,.45f+.3f*HotAmt)};
  const FLinearColor Line=FMath::Lerp(Alpha(Bone,.6f),Bone,HotAmt);
  for(const FBox& B:Boxes){
   // A line as thick as the box is tall fills it.
   Poly({ToScreen(B.C-B.Dir*(B.L/2)),ToScreen(B.C+B.Dir*(B.L/2))},Fill[FMath::Min<int32>(B.Tone,2)],B.H*Scale,Layer);
  }
  for(const FBox& B:Boxes){
   const FVector2f HL=B.Dir*(B.L/2), HH=B.N*(B.H/2);
   Poly({ToScreen(B.C-HL-HH),ToScreen(B.C+HL-HH),ToScreen(B.C+HL+HH),ToScreen(B.C-HL+HH),ToScreen(B.C-HL-HH)},Line,1.2f,Layer+1);
  }
  return Layer+1;
 }

private:
 static FLinearColor Alpha(FLinearColor C,float X){C.A*=X; return C;}
 int32 Weapon=0;
 TAttribute<bool> Hot;
 TAttribute<FLinearColor> Accent;
 mutable float HotAmt=0;
};
}

void SZSBuyMenu::Construct(const FArguments& InArgs,TWeakObjectPtr<AZSMode> InMode){
 Mode=InMode;
 CardStyle.SetNormal(FSlateRoundedBoxBrush(FLinearColor(.06f,.065f,.075f,.78f),12,FLinearColor(1,1,1,.1f),1.f));
 CardStyle.SetHovered(FSlateRoundedBoxBrush(FLinearColor(.2f,.15f,.05f,.82f),12,FLinearColor(Gold.R,Gold.G,Gold.B,.9f),1.5f));
 CardStyle.SetPressed(FSlateRoundedBoxBrush(FLinearColor(.28f,.21f,.07f,.88f),12,FLinearColor(Gold.R,Gold.G,Gold.B,1),1.5f));
 CardStyle.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(.04f,.045f,.05f,.6f),12,FLinearColor(1,1,1,.05f),1.f));
 CardStyle.SetNormalPadding(FMargin(0)); CardStyle.SetPressedPadding(FMargin(0,1,0,0));
 CardStyle.SetNormalForeground(FSlateColor(Bone)); CardStyle.SetHoveredForeground(FSlateColor(FLinearColor::White));
 CardStyle.SetPressedForeground(FSlateColor(FLinearColor::White)); CardStyle.SetDisabledForeground(FSlateColor(Faint));
 CloseStyle=CardStyle;
 CloseStyle.SetNormal(FSlateRoundedBoxBrush(FLinearColor(.06f,.065f,.075f,.85f),24,FLinearColor(1,1,1,.14f),1.f));
 CloseStyle.SetHovered(FSlateRoundedBoxBrush(FLinearColor(.12f,.125f,.135f,.9f),24,FLinearColor(1,1,1,.5f),1.5f));
 CloseStyle.SetPressed(FSlateRoundedBoxBrush(FLinearColor(.16f,.165f,.175f,.92f),24,FLinearColor(1,1,1,.5f),1.5f));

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
  +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,20,0)
  [
   SNew(SBorder).BorderImage(ZSUi::Round(FLinearColor(Gold.R,Gold.G,Gold.B,.12f),30,FLinearColor(Gold.R,Gold.G,Gold.B,.7f),1.f)).Padding(FMargin(26,6,30,6))
   [
   SNew(SHorizontalBox)
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,16,0)[SNew(STextBlock).Text(LOCTEXT("Credits","CREDITS")).Font(BuyFont(11,"Bold",250)).ColorAndOpacity(Dim)]
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
   [
    SNew(STextBlock).Font(BuyFont(30,"Bold",40)).ColorAndOpacity(Gold)
    .Text_Lambda([this]{
      const AZSMode* M=Mode.Get();
      if(!M) return FText::GetEmpty();
      if(M->FreeShop()) return LOCTEXT("Inf","FREE");
      // Rolls down to the new amount after a purchase instead of jumping.
      const float Real=M->Econ.Credits;
      ShownCredits=ShownCredits<0?Real:FMath::FInterpTo(ShownCredits,Real,SlateDt(),10.f);
      if(FMath::Abs(ShownCredits-Real)<1) ShownCredits=Real;
      return Money(FMath::RoundToInt(ShownCredits));
     })
   ]
   ]
  ]
  +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
  [
   SNew(SBox).WidthOverride(48).HeightOverride(48)
   [
    SNew(SButton).ButtonStyle(&CloseStyle).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
    .OnClicked_Lambda([this]{return Close();})
    [ZSUi::Icon(ZSUi::EIcon::Close,FSlateColor::UseForeground(),22,2.5f)]
   ]
  ];

 NextOrder=0;
 TSharedRef<SWidget> Columns=SNew(SHorizontalBox)
  +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,14,0)[Column(LOCTEXT("Side","SIDEARMS"),{0,1})]
  +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,14,0)[Column(LOCTEXT("Smg","SMG"),{2})]
  +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,14,0)[Column(LOCTEXT("Rifle","RIFLES"),{3,4})]
  +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,14,0)[Column(LOCTEXT("Sniper","SNIPERS"),{5,6})]
  +SHorizontalBox::Slot().FillWidth(1)[Column(LOCTEXT("Shields","SHIELDS"),{ZSWeapons::Count,ZSWeapons::Count+1})];

 ChildSlot
 [
  SNew(SOverlay)
  // The scene dims in as the panel arrives.
  +SOverlay::Slot()[SNew(SImage).Image(&White).ColorAndOpacity_Lambda([this]{return FSlateColor(FLinearColor(0,0,0,.35f*EaseOut(Intro.GetSequenceTime()/.22f)));})]
  +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
  [
   SNew(SBox).WidthOverride(1320)
   .RenderTransform_Lambda([this]{return TOptional<FSlateRenderTransform>(FSlateRenderTransform(FVector2f(0,18*(1-EaseOut(Intro.GetSequenceTime()/.26f)))));})
   [
    SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBorder")).Padding(0)
    .ColorAndOpacity_Lambda([this]{return FLinearColor(1,1,1,EaseOut(Intro.GetSequenceTime()/.22f));})
    [
     SNew(SBackgroundBlur).BlurStrength(14).CornerRadius(FVector4(18,18,18,18)).Padding(FMargin(0))
     [
      SNew(SOverlay)
      +SOverlay::Slot()
      [
      SNew(SBorder).BorderImage(ZSUi::Round(FLinearColor(Ink.R,Ink.G,Ink.B,.86f),18,FLinearColor(1,1,1,.1f),1.f)).Padding(FMargin(48,40,48,32))
      [
       SNew(SVerticalBox)
       +SVerticalBox::Slot().AutoHeight()[Header]
       +SVerticalBox::Slot().AutoHeight().Padding(0,18,0,26)
       [
        // Gold rule that draws across from the left.
        SNew(SBox).HeightOverride(2)
        .RenderTransformPivot(FVector2D(0,.5f))
        .RenderTransform_Lambda([this]{return TOptional<FSlateRenderTransform>(FSlateRenderTransform(FScale2f(FMath::Max(.001f,EaseOut((Intro.GetSequenceTime()-.05f)/.35f)),1.f)));})
        [SNew(SImage).Image(&White).ColorAndOpacity(FLinearColor(Gold.R,Gold.G,Gold.B,.6f))]
       ]
       +SVerticalBox::Slot().AutoHeight()[Columns]
       +SVerticalBox::Slot().AutoHeight().Padding(0,26,0,0)
       [
        SNew(STextBlock).Font(BuyFont(10,"Regular",150)).ColorAndOpacity(FLinearColor(1,1,1,.4f))
        .Text(LOCTEXT("Keys","CLICK TO BUY   \u2022   B / ESC CLOSE   \u2022   F READY UP   \u2022   DIE AND YOU LOSE WHAT YOU BOUGHT"))
       ]
      ]
      ]
      +SOverlay::Slot()[ZSUi::Shine(18)]
     ]
    ]
   ]
  ]
 ];

 Intro=FCurveSequence();
 Intro.AddCurve(0,.9f,ECurveEaseFunction::Linear);  // read as plain seconds; easing is per element
 Intro.Play(AsShared());
}

float SZSBuyMenu::CardIn(int32 Order) const{
 return EaseOut((Intro.GetSequenceTime()-.1f-Order*.04f)/.25f);
}

TSharedRef<SWidget> SZSBuyMenu::Column(const FText& Title,std::initializer_list<int32> Items){
 TSharedRef<SVerticalBox> Box=SNew(SVerticalBox)
  +SVerticalBox::Slot().AutoHeight().Padding(2,0,0,12)
  [
   SNew(SHorizontalBox)
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(18).HeightOverride(2)[SNew(SImage).Image(ZSUi::Round(Gold,1))]]
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10,0,0,0)[SNew(STextBlock).Text(Title).Font(BuyFont(12,"Bold",300)).ColorAndOpacity(Dim)]
  ];
 for(int32 Item:Items) Box->AddSlot().AutoHeight().Padding(0,0,0,12)[Card(Item)];
 return Box;
}

FText SZSBuyMenu::Detail(int32 Item) const{
 if(Item>=ZSWeapons::Count) return FText::FromString(FString::Printf(TEXT("+%d SHIELD"),ZSWeapons::Shields[Item-ZSWeapons::Count].Amount));
 const FZSWeapon& W=ZSWeapons::List[Item];
 return FText::FromString(FString::Printf(TEXT("%d DMG   -   %d RDS   -   %d RPM"),W.Damage,W.Capacity,FMath::RoundToInt(60.f/W.Interval)));
}

TSharedRef<SWidget> SZSBuyMenu::Card(int32 Item){
 const bool bShield=Item>=ZSWeapons::Count;
 const FLinearColor Accent=bShield?ShieldBlue:Gold;  // Gold Striker shares the gold accent
 const int32 Order=NextOrder++;
 auto Owned=[this,Item]{const AZSMode* M=Mode.Get(); return M&&M->Owns(Item);};
 // The button is made after its contents, so the outline reads its hover through this holder.
 TSharedRef<TWeakPtr<SButton>> Holder=MakeShared<TWeakPtr<SButton>>();
 TSharedPtr<SButton> Button;

 TSharedRef<SWidget> Body=SNew(SOverlay)
  +SOverlay::Slot()
  [
   SAssignNew(Button,SButton).ButtonStyle(&CardStyle).Cursor(EMouseCursor::Hand)
   .IsEnabled_Lambda([this,Item,Owned]{const AZSMode* M=Mode.Get(); return M&&!Owned()&&M->CanAfford(Item);})
   .OnClicked_Lambda([this,Item]{
     if(AZSMode* M=Mode.Get()) if(M->Purchase(Item)){Flash=Item; FlashAt=FPlatformTime::Seconds();}
     return FReply::Handled();
    })
   [
    SNew(SVerticalBox)
    +SVerticalBox::Slot().AutoHeight().Padding(18,1,18,0)[SNew(SBox).HeightOverride(2)[SNew(SImage).Image(ZSUi::Round(FLinearColor(Accent.R,Accent.G,Accent.B,.7f),1))]]
    +SVerticalBox::Slot().FillHeight(1).Padding(18,10,16,12)
    [
     SNew(SVerticalBox)
     +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,8)
     [
      SNew(SBox).HeightOverride(62)
      [
       SNew(SZSGunGlyph).Weapon(bShield?-(Item-ZSWeapons::Count+1):Item)
       .Hot_Lambda([Holder]{TSharedPtr<SButton> B=Holder->Pin(); return B.IsValid()&&B->IsHovered()&&B->IsEnabled();})
       .Accent_Lambda([this,Item,Accent,Owned]{
         const AZSMode* M=Mode.Get();
         if(Owned()) return Teal;
         return M&&M->CanAfford(Item)?Accent:FLinearColor(Accent.R,Accent.G,Accent.B,.35f);
        })
      ]
     ]
     +SVerticalBox::Slot().AutoHeight()
     [
      SNew(STextBlock).Text(FText::FromString(ZSWeapons::ItemName(Item))).Font(BuyFont(15,"Bold",80)).ColorAndOpacity(FSlateColor::UseForeground())
     ]
     +SVerticalBox::Slot().AutoHeight().Padding(0,3,0,0)
     [
      SNew(STextBlock).Text(Detail(Item)).Font(BuyFont(9,"Regular",60)).ColorAndOpacity(Dim)
     ]
     +SVerticalBox::Slot().FillHeight(1)[SNew(SSpacer)]
     +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
     [
      SNew(SBorder).Padding(FMargin(14,3,14,3))
      .BorderImage_Lambda([this,Item,Owned]{
        const AZSMode* M=Mode.Get();
        if(Owned()) return ZSUi::Round(FLinearColor(Teal.R,Teal.G,Teal.B,.14f),14,FLinearColor(Teal.R,Teal.G,Teal.B,.6f),1.f);
        return M&&M->CanAfford(Item)?ZSUi::Round(FLinearColor(Gold.R,Gold.G,Gold.B,.12f),14,FLinearColor(Gold.R,Gold.G,Gold.B,.6f),1.f)
                                    :ZSUi::Round(FLinearColor(Red.R,Red.G,Red.B,.12f),14,FLinearColor(Red.R,Red.G,Red.B,.55f),1.f);
       })
      [
      SNew(STextBlock).Font(BuyFont(14,"Bold",40))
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
   ]
  ]
  +SOverlay::Slot()[ZSUi::Shine(12)]
  // Purchase flash: a teal glow that fades out over half a second.
  +SOverlay::Slot()
  [
   SNew(SImage).Image(&FlashBrush).Visibility(EVisibility::HitTestInvisible)
   .ColorAndOpacity_Lambda([this,Item]{
     const float Age=float(FPlatformTime::Seconds()-FlashAt);
     return FSlateColor(FLinearColor(Teal.R,Teal.G,Teal.B,Flash==Item?.3f*FMath::Clamp(1-Age/.5f,0.f,1.f):0.f));
    })
  ];
 *Holder=Button;

 // Cards rise and fade in one after another.
 return SNew(SBox).HeightOverride(170)
  .RenderTransform_Lambda([this,Order]{return TOptional<FSlateRenderTransform>(FSlateRenderTransform(FVector2f(0,14*(1-CardIn(Order)))));})
  [
   SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBorder")).Padding(0)
   .ColorAndOpacity_Lambda([this,Order]{return FLinearColor(1,1,1,CardIn(Order));})
   [Body]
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
