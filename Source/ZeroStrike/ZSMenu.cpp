#include "ZSMenu.h"
#include "ZSSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "ZSMenu"

// ---------------------------------------------------------------------------------------------
// Shared kit

FLinearColor ZSUi::WithAlpha(FLinearColor C,float A){C.A*=A; return C;}

FSlateFontInfo ZSUi::Font(int32 Size,const ANSICHAR* Face,int32 Spacing){
 FSlateFontInfo F=FCoreStyle::GetDefaultFontStyle(Face,Size);
 F.LetterSpacing=Spacing;
 return F;
}

const FSlateBrush* ZSUi::Round(const FLinearColor& Fill,float Radius,const FLinearColor& Edge,float Width){
 // Brushes must outlive the widgets that point at them; one per distinct look, never freed.
 static TMap<FString,TUniquePtr<FSlateRoundedBoxBrush>> Cache;
 const FString Key=FString::Printf(TEXT("%s|%.2f|%s|%.2f"),*Fill.ToString(),Radius,*Edge.ToString(),Width);
 if(TUniquePtr<FSlateRoundedBoxBrush>* Found=Cache.Find(Key)) return Found->Get();
 TUniquePtr<FSlateRoundedBoxBrush>& B=Cache.Add(Key,MakeUnique<FSlateRoundedBoxBrush>(Fill,Radius,Edge,Width));
 return B.Get();
}

const FSlateBrush* ZSUi::White(){
 static FSlateColorBrush Brush(FLinearColor::White);
 return &Brush;
}

FButtonStyle ZSUi::Button(const FLinearColor& Fill,const FLinearColor& Hover,const FLinearColor& Press,const FLinearColor& Edge,const FLinearColor& HoverEdge,const FLinearColor& Fore,const FLinearColor& HoverFore,float Radius){
 FButtonStyle S;
 S.SetNormal(FSlateRoundedBoxBrush(Fill,Radius,Edge,1.f));
 S.SetHovered(FSlateRoundedBoxBrush(Hover,Radius,HoverEdge,1.5f));
 S.SetPressed(FSlateRoundedBoxBrush(Press,Radius,HoverEdge,1.5f));
 S.SetDisabled(FSlateRoundedBoxBrush(WithAlpha(Fill,.5f),Radius,WithAlpha(Edge,.4f),1.f));
 S.SetNormalPadding(FMargin(0)); S.SetPressedPadding(FMargin(0,1,0,0));
 S.SetNormalForeground(FSlateColor(Fore)); S.SetHoveredForeground(FSlateColor(HoverFore)); S.SetPressedForeground(FSlateColor(HoverFore));
 S.SetDisabledForeground(FSlateColor(FLinearColor(1,1,1,.25f)));
 return S;
}

TSharedRef<SWidget> ZSUi::Shine(float Radius,float Strength){
 // A faint lighter wash over the top third and a hairline just inside the top edge.
 return SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
  +SOverlay::Slot().VAlign(VAlign_Top)
  [
   SNew(SBox).HeightOverride(FMath::Max(Radius*2.2f,18.f))
   [SNew(SImage).Image(Round(FLinearColor(1,1,1,.028f*Strength),Radius))]
  ]
  +SOverlay::Slot().VAlign(VAlign_Top).Padding(FMargin(Radius*.8f,1,Radius*.8f,0))
  [
   SNew(SBox).HeightOverride(1)[SNew(SImage).Image(White()).ColorAndOpacity(FLinearColor(1,1,1,.16f*Strength))]
  ];
}

TSharedRef<SWidget> ZSUi::Glass(TSharedRef<SWidget> Content,const FLinearColor& Fill,const FLinearColor& Edge,float Radius,FMargin Pad){
 return SNew(SOverlay)
  +SOverlay::Slot()
  [
   SNew(SBorder).BorderImage(Round(Fill,Radius,Edge,Edge.A>0?1.f:0.f)).Padding(Pad)[Content]
  ]
  +SOverlay::Slot()[Shine(Radius)];
}

TSharedRef<SWidget> ZSUi::Icon(EIcon Kind,TAttribute<FSlateColor> Color,float Size,float Thickness){
 return SNew(SZSIcon).Kind(Kind).Size(Size).Thickness(Thickness).Color(Color);
}

void SZSIcon::Construct(const FArguments& In){
 Kind=In._Kind; Size=In._Size; Thickness=In._Thickness; Color=In._Color;
 SetVisibility(EVisibility::HitTestInvisible);
}

int32 SZSIcon::OnPaint(const FPaintArgs& Args,const FGeometry& Geo,const FSlateRect& Cull,FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle& Style,bool bParentEnabled) const{
 using ZSUi::EIcon;
 const FVector2f Box(Geo.GetLocalSize());
 const float K=FMath::Min(Box.X,Box.Y);
 const FVector2f O((Box.X-K)/2,(Box.Y-K)/2);
 const FLinearColor C=Color.Get(FSlateColor(FLinearColor::White)).GetColor(Style)*Style.GetColorAndOpacityTint();
 const float T=Thickness;
 // Points are given in a 0..1 square.
 auto P=[&](float X,float Y){return O+FVector2f(X*K,Y*K);};
 auto Lines=[&](std::initializer_list<FVector2f> Pts,float Th,const FLinearColor& Col){
  TArray<FVector2f> A(Pts);
  FSlateDrawElement::MakeLines(Out,Layer,Geo.ToPaintGeometry(),A,ESlateDrawEffect::None,Col,true,Th);
 };
 auto L=[&](std::initializer_list<FVector2f> Pts){Lines(Pts,T,C);};
 auto Circle=[&](float CX,float CY,float R,float Th,float From=0,float Span=2*PI){
  TArray<FVector2f> A;
  const int32 N=FMath::Max(8,FMath::RoundToInt(28*Span/(2*PI)));
  for(int32 I=0;I<=N;++I){const float Ang=From+Span*I/N; A.Add(P(CX+FMath::Cos(Ang)*R,CY+FMath::Sin(Ang)*R));}
  FSlateDrawElement::MakeLines(Out,Layer,Geo.ToPaintGeometry(),A,ESlateDrawEffect::None,C,true,Th);
 };
 auto Dot=[&](float CX,float CY,float R){Circle(CX,CY,R*.5f,R*K);};  // a filled disc: a ring as thick as it is wide
 auto Hex=[&](float R){
  TArray<FVector2f> A;
  for(int32 I=0;I<=6;++I){const float Ang=-PI/2+I*PI/3; A.Add(P(.5f+FMath::Cos(Ang)*R,.5f+FMath::Sin(Ang)*R));}
  FSlateDrawElement::MakeLines(Out,Layer,Geo.ToPaintGeometry(),A,ESlateDrawEffect::None,C,true,T);
 };
 switch(Kind){
  case EIcon::Crosshair:
   Circle(.5f,.5f,.34f,T); Dot(.5f,.5f,.1f);
   L({P(.5f,.04f),P(.5f,.3f)}); L({P(.5f,.7f),P(.5f,.96f)}); L({P(.04f,.5f),P(.3f,.5f)}); L({P(.7f,.5f),P(.96f,.5f)});
   break;
  case EIcon::Hex: Hex(.47f); break;
  case EIcon::Star:
   L({P(.5f,.1f),P(.59f,.41f),P(.9f,.5f),P(.59f,.59f),P(.5f,.9f),P(.41f,.59f),P(.1f,.5f),P(.41f,.41f),P(.5f,.1f)});
   L({P(.5f,.25f),P(.5f,.75f)}); L({P(.25f,.5f),P(.75f,.5f)});
   break;
  case EIcon::Bullet:  // a round pointing up and right
   L({P(.25f,.85f),P(.15f,.75f),P(.55f,.35f),P(.75f,.22f),P(.82f,.18f),P(.78f,.25f),P(.65f,.45f),P(.25f,.85f)});
   L({P(.22f,.68f),P(.32f,.78f)});
   break;
  case EIcon::Gear:
   Circle(.5f,.5f,.26f,T*1.6f); Dot(.5f,.5f,.1f);
   for(int32 I=0;I<8;++I){const float A=I*PI/4; Lines({P(.5f+FMath::Cos(A)*.3f,.5f+FMath::Sin(A)*.3f),P(.5f+FMath::Cos(A)*.45f,.5f+FMath::Sin(A)*.45f)},K*.13f,C);}
   break;
  case EIcon::Exit:
   L({P(.55f,.18f),P(.18f,.18f),P(.18f,.82f),P(.55f,.82f)});
   L({P(.4f,.5f),P(.9f,.5f)}); L({P(.74f,.34f),P(.9f,.5f),P(.74f,.66f)});
   break;
  case EIcon::Crest:
   L({P(.5f,.06f),P(.88f,.2f),P(.86f,.55f),P(.5f,.94f),P(.14f,.55f),P(.12f,.2f),P(.5f,.06f)});
   break;
  case EIcon::Emblem:  // rank: crest, inner crest, three chevrons
   Lines({P(.5f,.04f),P(.9f,.18f),P(.88f,.56f),P(.5f,.96f),P(.12f,.56f),P(.1f,.18f),P(.5f,.04f)},T*1.6f,C);
   L({P(.5f,.16f),P(.78f,.26f),P(.77f,.54f),P(.5f,.82f),P(.23f,.54f),P(.22f,.26f),P(.5f,.16f)});
   for(int32 I=0;I<3;++I){const float Y=.34f+I*.13f; L({P(.33f,Y),P(.5f,Y+.1f),P(.67f,Y)});}
   break;
  case EIcon::Monitor:
   L({P(.08f,.14f),P(.92f,.14f),P(.92f,.68f),P(.08f,.68f),P(.08f,.14f)});
   L({P(.5f,.68f),P(.5f,.84f)}); L({P(.28f,.86f),P(.72f,.86f)});
   break;
  case EIcon::Check:
   Circle(.5f,.5f,.44f,T); L({P(.3f,.52f),P(.45f,.67f),P(.72f,.36f)});
   break;
  case EIcon::Back: L({P(.88f,.5f),P(.14f,.5f)}); L({P(.38f,.26f),P(.14f,.5f),P(.38f,.74f)}); break;
  case EIcon::Chevron: L({P(.28f,.4f),P(.5f,.62f),P(.72f,.4f)}); break;
  case EIcon::Left: L({P(.6f,.26f),P(.36f,.5f),P(.6f,.74f)}); break;
  case EIcon::Right: L({P(.4f,.26f),P(.64f,.5f),P(.4f,.74f)}); break;
  case EIcon::Close: L({P(.25f,.25f),P(.75f,.75f)}); L({P(.25f,.75f),P(.75f,.25f)}); break;
  case EIcon::Logo:  // the game's badge: a shield-triangle with a chevron inside
   L({P(.06f,.2f),P(.94f,.2f),P(.5f,.94f),P(.06f,.2f)}); L({P(.28f,.34f),P(.5f,.7f),P(.72f,.34f)});
   break;
  case EIcon::Infinity:
   Circle(.29f,.5f,.19f,T); Circle(.71f,.5f,.19f,T);
   break;
  case EIcon::Undo:
   Circle(.52f,.55f,.3f,T,-PI*.9f,PI*1.4f);
   L({P(.12f,.3f),P(.24f,.48f),P(.42f,.36f)});
   break;
 }
 return Layer+1;
}

// ---------------------------------------------------------------------------------------------
// Main menu

using namespace ZSUi;

namespace {

struct FRank {int32 From; const TCHAR* Name;};
const FRank Ranks[]={{0,TEXT("RECRUIT")},{100,TEXT("OPERATIVE")},{250,TEXT("SPECIALIST")},{450,TEXT("VETERAN")},{700,TEXT("ELITE")},{1000,TEXT("ZERO")}};

FLinearColor Shade(const FLinearColor& C,float K,float A){return FLinearColor(C.R*K,C.G*K,C.B*K,A);}
}

void SZSMenu::Construct(const FArguments& InArgs,TFunction<void(int32)> InOnPick){
 OnPick=MoveTemp(InOnPick);
 const FLinearColor Accents[3]={Red,Teal,Gold};
 for(int32 I=0;I<3;++I){
  const FLinearColor A=Accents[I];
  ModeStyle[I]=Button(Shade(A,.22f,.55f),Shade(A,.34f,.7f),Shade(A,.45f,.8f),WithAlpha(A,.55f),A,Bone,FLinearColor::White,12);
 }
 ResumeStyle=Button(Shade(Teal,.2f,.75f),Shade(Teal,.32f,.85f),Shade(Teal,.42f,.9f),Teal,FLinearColor::White,Teal,FLinearColor::White,10);
 QuietStyle=Button(FLinearColor(.06f,.065f,.075f,.85f),FLinearColor(.1f,.105f,.115f,.9f),FLinearColor(.13f,.135f,.145f,.92f),FLinearColor(1,1,1,.12f),FLinearColor(1,1,1,.45f),Bone,FLinearColor::White,10);

 // Title card.
 TSharedRef<SWidget> Title=Glass(
  SNew(SVerticalBox)
  +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("Zero","ZERO")).Font(Font(84,"Bold",40)).ColorAndOpacity(Bone)]
  +SVerticalBox::Slot().AutoHeight().Padding(0,-18,0,0)[SNew(STextBlock).Text(LOCTEXT("Strike","STRIKE")).Font(Font(84,"Bold",40)).ColorAndOpacity(Red)]
  +SVerticalBox::Slot().AutoHeight().Padding(2,10,0,0)[SNew(STextBlock).Text(LOCTEXT("Tag","TACTICAL SHOOTER / STILLPOINT UNDERGROUND")).Font(Font(15,"Bold",120)).ColorAndOpacity(Dim)]
  +SVerticalBox::Slot().AutoHeight().Padding(2,12,0,0).HAlign(HAlign_Left)
  [SNew(SBox).WidthOverride(136).HeightOverride(3)[SNew(SImage).Image(Round(Red,1.5f))]],
  FLinearColor(.045f,.05f,.06f,.82f),FLinearColor(1,1,1,.1f),16,FMargin(40,30,40,30));

 // Mode card: the three modes, then the small buttons.
 TSharedRef<SVerticalBox> Modes=SNew(SVerticalBox)
  +SVerticalBox::Slot().AutoHeight().Padding(8,0,0,12)[SNew(STextBlock).Text(LOCTEXT("Pick","SELECT MODE")).Font(Font(16,"Bold",120)).ColorAndOpacity(Dim)];
 Modes->AddSlot().AutoHeight().Padding(0,0,0,14)
 [ModeButton(1,LOCTEXT("Comp","COMPETITIVE"),LOCTEXT("CompSub","5 SENTINELS  \u2022  2 MIN ROUNDS  \u2022  RANKED RP"),Red,EIcon::Logo,EIcon::Hex,LOCTEXT("RP","RP"),InArgs._Current)];
 Modes->AddSlot().AutoHeight().Padding(0,0,0,14)
 [ModeButton(2,LOCTEXT("Roam","FREE ROAM"),LOCTEXT("RoamSub","EXPLORE  \u2022  FACE VEIL  \u2022  RESPAWNS, NO CLOCK"),Teal,EIcon::Crosshair,EIcon::Star,FText::GetEmpty(),InArgs._Current)];
 Modes->AddSlot().AutoHeight().Padding(0,0,0,22)
 [ModeButton(3,LOCTEXT("Range","RANGE"),LOCTEXT("RangeSub","TRAIN  \u2022  TEST  \u2022  TARGETS 10 TO 40 M"),Gold,EIcon::Crosshair,EIcon::Bullet,FText::GetEmpty(),InArgs._Current)];


 // Play online with friends (ZSNet.h): HOST starts a game they can join, JOIN finds one.
 {
  TSharedRef<SHorizontalBox> Net=SNew(SHorizontalBox);
  Net->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8,0,18,0)
  [SNew(STextBlock).Text(LOCTEXT("Online","PLAY ONLINE")).Font(Font(16,"Bold",120)).ColorAndOpacity(Dim)];
  if(InArgs._Online){
   // In a game: bring friends in, change sides, or go back to solo.
   Net->AddSlot().AutoWidth().Padding(0,0,10,0)[SmallButton(LOCTEXT("Invite","INVITE FRIENDS"),EIcon::Star,&ResumeStyle,[this]{return Pick(10);},236)];
   if(InArgs._Teams) Net->AddSlot().AutoWidth().Padding(0,0,10,0)[SmallButton(LOCTEXT("Switch","SWITCH TEAM"),EIcon::Undo,&QuietStyle,[this]{return Pick(11);},206)];
   Net->AddSlot().AutoWidth()[SmallButton(LOCTEXT("Leave","LEAVE"),EIcon::Exit,&QuietStyle,[this]{return Pick(8);},140)];
  }else{
   // Competitive: rounds with the bomb. Teams: deathmatch to 40. Bots fill every empty slot
   // in both. Free-for-all: friends only.
   Net->AddSlot().AutoWidth().Padding(0,0,10,0)[SmallButton(LOCTEXT("HostComp","HOST COMPETITIVE"),EIcon::Crest,&ResumeStyle,[this]{return Pick(12);},306)];
   Net->AddSlot().AutoWidth().Padding(0,0,10,0)[SmallButton(LOCTEXT("HostTeams","HOST TEAMS"),EIcon::Monitor,&QuietStyle,[this]{return Pick(6);},196)];
   Net->AddSlot().AutoWidth()[SmallButton(LOCTEXT("HostFfa","HOST FFA"),EIcon::Crosshair,&QuietStyle,[this]{return Pick(9);},166)];
  }
  Modes->AddSlot().AutoHeight().Padding(0,0,0,8)[Net];
  if(!InArgs._Online){
   // Join sits on its own line under the host buttons, lined up with them.
   TSharedRef<SHorizontalBox> JoinRow=SNew(SHorizontalBox);
   JoinRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8,0,18,0)
   [SNew(STextBlock).Text(LOCTEXT("OnlineSpacer","PLAY ONLINE")).Font(Font(16,"Bold",120)).ColorAndOpacity(FLinearColor::Transparent)];
   JoinRow->AddSlot().AutoWidth()[SmallButton(LOCTEXT("Join","JOIN A FRIEND'S GAME"),EIcon::Chevron,&QuietStyle,[this]{return Pick(7);},250)];
   Modes->AddSlot().AutoHeight().Padding(0,0,0,8)[JoinRow];
  }
  Modes->AddSlot().AutoHeight().Padding(8,0,0,18)
  [SNew(STextBlock).Text(InArgs._NetStatus).Font(Font(12,"Regular",40)).ColorAndOpacity(Teal).AutoWrapText(true)];
 }
 TSharedRef<SHorizontalBox> Row=SNew(SHorizontalBox);
 if(InArgs._CanResume){
  Row->AddSlot().AutoWidth().Padding(0,0,12,0)
  [
   SNew(SBox).WidthOverride(190).HeightOverride(64)
   [
    SNew(SOverlay)
    +SOverlay::Slot()
    [
     SNew(SButton).ButtonStyle(&ResumeStyle).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
     .OnClicked_Lambda([this]{return Pick(4);})
     [SNew(STextBlock).Text(LOCTEXT("Resume","RESUME")).Font(Font(18,"Bold",160)).ColorAndOpacity(FSlateColor::UseForeground())]
    ]
    +SOverlay::Slot()[Shine(10)]
   ]
  ];
 }
 Row->AddSlot().AutoWidth().Padding(0,0,12,0)[SmallButton(LOCTEXT("Settings","SETTINGS"),EIcon::Gear,&QuietStyle,[this]{return OpenSettings();},InArgs._CanResume?200:226)];
 Row->AddSlot().AutoWidth()[SmallButton(LOCTEXT("Quit","QUIT"),EIcon::Exit,&QuietStyle,[this]{return Pick(5);},InArgs._CanResume?150:200)];
 Modes->AddSlot().AutoHeight()[Row];

 TSharedRef<SWidget> ModeCard=Glass(Modes,FLinearColor(.045f,.05f,.06f,.82f),FLinearColor(1,1,1,.1f),16,FMargin(26,24,26,24));

 TSharedRef<SWidget> Main=SNew(SOverlay)
  // Dim the live scene a little, more toward the left behind the cards.
  +SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(FLinearColor(0,0,0,.32f))]
  // The column shrinks to fit short screens (with the PLAY ONLINE row it is taller than 1080
  // design pixels would allow), so SETTINGS / QUIT never fall off the bottom.
  +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Fill).Padding(FMargin(24,22,0,24))
  [
   SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left).VAlign(VAlign_Top)
   [
    SNew(SBox).WidthOverride(868)
    [
     SNew(SVerticalBox)
     +SVerticalBox::Slot().AutoHeight()[SNew(SBackgroundBlur).BlurStrength(12).CornerRadius(FVector4(16,16,16,16)).Padding(0)[Title]]
     +SVerticalBox::Slot().AutoHeight().Padding(0,18,0,0)[SNew(SBackgroundBlur).BlurStrength(12).CornerRadius(FVector4(16,16,16,16)).Padding(0)[ModeCard]]
    ]
   ]
  ]
  // Rank card, bottom right, clear of the mode card so it never covers the online buttons.
  +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0,0,34,44))
  [
   SNew(SBox).WidthOverride(620)[RankCard(InArgs._RP)]
  ]
  +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0,0,34,20))
  [
   SNew(STextBlock).Font(Font(11,"Regular",120)).ColorAndOpacity(FLinearColor(1,1,1,.38f))
   .Text(InArgs._CanResume?LOCTEXT("KeysR","CLICK A MODE   \u2022   1 2 3 QUICK PICK   \u2022   ESC RESUME"):LOCTEXT("Keys","CLICK A MODE   \u2022   1 2 3 QUICK PICK"))
  ];

 // Page 0 the menu above, page 1 the settings page (built when first opened).
 ChildSlot
 [
  SAssignNew(Pages,SWidgetSwitcher).WidgetIndex(0)
  +SWidgetSwitcher::Slot()[Main]
  +SWidgetSwitcher::Slot()[SAssignNew(SettingsHost,SBox)]
 ];
}

TSharedRef<SWidget> SZSMenu::ModeButton(int32 Action,const FText& Title,const FText& Sub,const FLinearColor& Accent,EIcon TileIcon,EIcon BadgeIcon,const FText& BadgeText,int32 Current){
 const bool Playing=Current==Action;
 // Tag under the details: RANKED (a red dot) for Competitive, RESTART for the mode being played.
 TSharedRef<SWidget> TagW=SNullWidget::NullWidget;
 if(Playing||Action==1){
  TagW=SNew(SHorizontalBox)
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(10).HeightOverride(10)[SNew(SImage).Image(Round(Accent,5))]]
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8,0,0,0)
   [SNew(STextBlock).Text(Playing?LOCTEXT("Restart","PLAYING  \u2022  RESTART"):LOCTEXT("Ranked","RANKED")).Font(Font(14,"Bold",100)).ColorAndOpacity(Accent)];
 }
 // Hex badge on the right, with text (RP) or an icon inside.
 TSharedRef<SWidget> BadgeInner=BadgeText.IsEmpty()
  ?StaticCastSharedRef<SWidget>(Icon(BadgeIcon,Accent,46,2.5f))
  :StaticCastSharedRef<SWidget>(SNew(STextBlock).Text(BadgeText).Font(Font(30,"Bold",0)).ColorAndOpacity(Accent));
 TSharedRef<SWidget> Badge=SNew(SOverlay)
  +SOverlay::Slot()[Icon(EIcon::Hex,Accent,98,2.5f)]
  +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[BadgeInner];

 return SNew(SBox).HeightOverride(148)
 [
  SNew(SOverlay)
  +SOverlay::Slot()
  [
   SNew(SButton).ButtonStyle(&ModeStyle[FMath::Clamp(Action-1,0,2)]).Cursor(EMouseCursor::Hand)
   .OnClicked_Lambda([this,Action]{return Pick(Action);})
   [
    SNew(SHorizontalBox)
    // Icon tile.
    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(22,0,0,0)
    [
     SNew(SBox).WidthOverride(112).HeightOverride(112)
     [
      SNew(SBorder).BorderImage(Round(Shade(Accent,.12f,.55f),10,WithAlpha(Accent,.5f),1.f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
      [Icon(TileIcon,Accent,Action==1?62:72,Action==1?4.f:2.5f)]
     ]
    ]
    // Name, details, tag.
    +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(36,0,12,0)
    [
     SNew(SVerticalBox)
     +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(Title).Font(Font(30,"Bold",60)).ColorAndOpacity(FSlateColor::UseForeground())]
     +SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)[SNew(STextBlock).Text(Sub).Font(Font(15,"Bold",80)).ColorAndOpacity(Dim)]
     +SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)[TagW]
    ]
    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,28,0)[Badge]
   ]
  ]
  +SOverlay::Slot()[Shine(12)]
 ];
}

TSharedRef<SWidget> SZSMenu::SmallButton(const FText& Label,EIcon Glyph,const FButtonStyle* Style,TFunction<FReply()> OnClick,float Width){
 return SNew(SBox).WidthOverride(Width).HeightOverride(64)
 [
  SNew(SOverlay)
  +SOverlay::Slot()
  [
   SNew(SButton).ButtonStyle(Style).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
   .OnClicked_Lambda([OnClick]{return OnClick();})
   [
    SNew(SHorizontalBox)
    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Icon(Glyph,FSlateColor::UseForeground(),30,2.5f)]
    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14,0,0,0)
    [SNew(STextBlock).Text(Label).Font(Font(17,"Bold",120)).ColorAndOpacity(FSlateColor::UseForeground())]
   ]
  ]
  +SOverlay::Slot()[Shine(10)]
 ];
}

TSharedRef<SWidget> SZSMenu::RankCard(int32 RP){
 int32 Tier=0; for(int32 I=0;I<(int32)UE_ARRAY_COUNT(Ranks);++I) if(RP>=Ranks[I].From) Tier=I;
 const bool Top=Tier+1>=(int32)UE_ARRAY_COUNT(Ranks);
 const float Frac=Top?1.f:float(RP-Ranks[Tier].From)/float(Ranks[Tier+1].From-Ranks[Tier].From);
 return SNew(SBackgroundBlur).BlurStrength(12).CornerRadius(FVector4(14,14,14,14)).Padding(0)
 [
  Glass(
   SNew(SHorizontalBox)
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Icon(EIcon::Emblem,Bone,88,2.5f)]
   +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(34,0,10,0)
   [
    SNew(SVerticalBox)
    +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Ranks[Tier].Name)).Font(Font(28,"Bold",60)).ColorAndOpacity(Bone)]
    +SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)
    [
     SNew(SHorizontalBox)
     +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
     [SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d RP"),RP))).Font(Font(24,"Bold",40)).ColorAndOpacity(Red)]
     +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(24,0,8,0)
     [
      SNew(SBox).HeightOverride(6)
      [
       SNew(SOverlay)
       +SOverlay::Slot()[SNew(SImage).Image(Round(FLinearColor(1,1,1,.14f),3))]
       +SOverlay::Slot().HAlign(HAlign_Fill)
       [
        SNew(SHorizontalBox)
        +SHorizontalBox::Slot().FillWidth(FMath::Max(Frac,.001f))[SNew(SImage).Image(Round(Red,3))]
        +SHorizontalBox::Slot().FillWidth(FMath::Max(1-Frac,.001f))
       ]
      ]
     ]
    ]
   ],
   FLinearColor(.045f,.05f,.06f,.86f),FLinearColor(1,1,1,.1f),14,FMargin(40,20,40,20))
 ];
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
