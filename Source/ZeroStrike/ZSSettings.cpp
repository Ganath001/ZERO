#include "ZSSettings.h"
#include "ZSRender.h"
#include "ZSMenu.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "ZSSettings"

using namespace ZSUi;

namespace {
const TCHAR* ControlsSection=TEXT("ZeroStrike.Controls");

TAutoConsoleVariable<float> CVarSens(TEXT("zs.input.Sensitivity"),1.f,TEXT("Mouse look multiplier, 1 is the default feel. Saved from the settings page."));
TAutoConsoleVariable<int32> CVarInvert(TEXT("zs.input.InvertY"),0,TEXT("1 inverts mouse look up and down."));

TAutoConsoleVariable<int32> AimCrosshairVar(TEXT("zs.ui.Crosshair"),0,TEXT("Crosshair Colour"));
TAutoConsoleVariable<int32> AimLengthVar(TEXT("zs.ui.CrosshairLength"),7,TEXT("Crosshair Length"));
TAutoConsoleVariable<int32> AimGapVar(TEXT("zs.ui.CrosshairGap"),4,TEXT("Crosshair Gap"));
TAutoConsoleVariable<int32> AimOutlineVar(TEXT("zs.ui.CrosshairOutline"),1,TEXT("Crosshair Outline"));
TAutoConsoleVariable<int32> AimDynamicVar(TEXT("zs.ui.CrosshairDynamic"),1,TEXT("Crosshair Movement"));
TAutoConsoleVariable<int32> AimDotVar(TEXT("zs.ui.CrosshairDot"),1,TEXT("Crosshair Centre dot"));
// Frame rate limit choices; 0 is unlimited.
const int32 Caps[]={30,60,75,120,144,165,240,360,0};
// Render scale choices; 0 follows the preset.
const int32 Scales[]={0,50,60,67,75,77,85,100};
const TCHAR* LevelNames[]={TEXT("LOW"),TEXT("MEDIUM"),TEXT("HIGH"),TEXT("ULTRA")};

// The engine scalability groups shown one by one, in Groups[] order.
struct FGroup {const TCHAR* Label; const TCHAR* Hint; int32 (UGameUserSettings::*Get)() const; void (UGameUserSettings::*Set)(int32);};
const FGroup GroupInfo[8]={
 {TEXT("View distance"),TEXT("How far small props and detail are drawn"),&UGameUserSettings::GetViewDistanceQuality,&UGameUserSettings::SetViewDistanceQuality},
 {TEXT("Shadows"),TEXT("High and Ultra use virtual shadow maps"),&UGameUserSettings::GetShadowQuality,&UGameUserSettings::SetShadowQuality},
 {TEXT("Textures"),TEXT("Texture resolution and streaming pool"),&UGameUserSettings::GetTextureQuality,&UGameUserSettings::SetTextureQuality},
 {TEXT("Effects"),TEXT("Particles, haze, translucency"),&UGameUserSettings::GetVisualEffectQuality,&UGameUserSettings::SetVisualEffectQuality},
 {TEXT("Post-processing"),TEXT("Bloom, ambient occlusion, sharpening"),&UGameUserSettings::GetPostProcessingQuality,&UGameUserSettings::SetPostProcessingQuality},
 {TEXT("Global illumination"),TEXT("Lumen bounce light on High and Ultra (biggest cost)"),&UGameUserSettings::GetGlobalIlluminationQuality,&UGameUserSettings::SetGlobalIlluminationQuality},
 {TEXT("Reflections"),TEXT("Lumen reflections on High and Ultra"),&UGameUserSettings::GetReflectionQuality,&UGameUserSettings::SetReflectionQuality},
 {TEXT("Materials"),TEXT("Shading detail on surfaces"),&UGameUserSettings::GetShadingQuality,&UGameUserSettings::SetShadingQuality},
};

UGameUserSettings* Settings(){return GEngine?GEngine->GetGameUserSettings():nullptr;}
UZSGraphics* Graphics(){
 UGameInstance* GI=GEngine&&GEngine->GameViewport?GEngine->GameViewport->GetGameInstance():nullptr;
 return GI?GI->GetSubsystem<UZSGraphics>():nullptr;
}

template<typename T,int32 N> int32 IndexOf(const T (&List)[N],T V){
 for(int32 I=0;I<N;++I) if(List[I]==V) return I;
 return -1;
}
// Next value in List from Current, wrapping. An unknown Current starts from the nearest entry.
template<typename T,int32 N> T Cycle(const T (&List)[N],T Current,int32 Dir){
 int32 I=IndexOf(List,Current);
 if(I<0) I=0;
 return List[(I+Dir+N)%N];
}
}

// ---------------------------------------------------------------------------------------------
// State

FZSSettingsState FZSSettingsState::Current(){
 FZSSettingsState St;
 if(UGameUserSettings* S=Settings()){
  St.WindowMode=int32(S->GetFullscreenMode());
  St.Resolution=S->GetScreenResolution();
  const FIntPoint Desktop=S->GetDesktopResolution();
  if(St.Resolution.X<1024||St.Resolution.Y<576||St.Resolution.X>Desktop.X||St.Resolution.Y>Desktop.Y)
   St.Resolution=FIntPoint(FMath::Min(Desktop.X,1280),FMath::Min(Desktop.Y,720));
  St.VSync=S->IsVSyncEnabled();
  for(int32 G=0;G<8;++G) St.Groups[G]=FMath::Clamp((S->*GroupInfo[G].Get)(),0,3);
 }
 if(UZSGraphics* G=Graphics()){
  St.Preset=int32(G->GetPreset());
  St.FrameCap=G->GetFrameCap();
  St.RenderScale=G->GetRenderScale();
  St.ShowFps=G->GetShowFps();
  St.VSync=G->GetVSync();
 }
 // Snap to the listed choices so the steppers start somewhere sensible.
 if(IndexOf(Caps,St.FrameCap)<0) St.FrameCap=0;
 if(IndexOf(Scales,St.RenderScale)<0) St.RenderScale=0;
 St.Sensitivity=ZSSettings::MouseScale();
 St.InvertY=ZSSettings::InvertY();
 St.AimCrosshair=AimCrosshairVar.GetValueOnGameThread();
 St.AimLength=AimLengthVar.GetValueOnGameThread();
 St.AimGap=AimGapVar.GetValueOnGameThread();
 St.AimOutline=AimOutlineVar.GetValueOnGameThread();
 St.AimDynamic=AimDynamicVar.GetValueOnGameThread();
 St.AimDot=AimDotVar.GetValueOnGameThread();
 return St;
}

bool FZSSettingsState::operator==(const FZSSettingsState& O) const{
 for(int32 G=0;G<8;++G) if(Groups[G]!=O.Groups[G]) return false;
 return WindowMode==O.WindowMode&&Resolution==O.Resolution&&FrameCap==O.FrameCap&&VSync==O.VSync&&ShowFps==O.ShowFps
  &&Preset==O.Preset&&RenderScale==O.RenderScale&&FMath::IsNearlyEqual(Sensitivity,O.Sensitivity,.001f)&&InvertY==O.InvertY
  &&AimCrosshair==O.AimCrosshair
  &&AimLength==O.AimLength
  &&AimGap==O.AimGap
  &&AimOutline==O.AimOutline
  &&AimDynamic==O.AimDynamic
  &&AimDot==O.AimDot;
}

void FZSSettingsState::Apply() const{
 UGameUserSettings* S=Settings();
 UZSGraphics* G=Graphics();
 if(S){
  // Display. Windowed fullscreen always covers the monitor at its own resolution; the render
  // scale below sets how many pixels the 3D scene actually draws.
  const EWindowMode::Type Mode=EWindowMode::ConvertIntToWindowMode(WindowMode);
  S->SetFullscreenMode(Mode);
  S->SetScreenResolution(Mode==EWindowMode::Windowed?Resolution:S->GetDesktopResolution());
  if(Preset==int32(EZSGraphicsPreset::Custom))
   for(int32 I=0;I<8;++I) (S->*GroupInfo[I].Set)(Groups[I]);
  S->ApplyResolutionSettings(false);
  S->ConfirmVideoMode();
 }
 if(G){
  G->SetVSync(VSync,false);
  G->SetFrameCap(FrameCap,false);
  G->SetShowFps(ShowFps,false);
  G->SetRenderScale(RenderScale,false);
  G->ApplyPreset(EZSGraphicsPreset(FMath::Clamp(Preset,0,4)),true);  // applies the groups, saves everything
 }else if(S) S->ApplySettings(false);
 CVarSens->Set(FMath::Clamp(Sensitivity,.1f,5.f),ECVF_SetByGameSetting);
 CVarInvert->Set(InvertY?1:0,ECVF_SetByGameSetting);
 AimCrosshairVar->Set(AimCrosshair,ECVF_SetByGameSetting);
 GConfig->SetInt(ControlsSection,TEXT("AimCrosshair"),AimCrosshair,GGameUserSettingsIni);
 AimLengthVar->Set(AimLength,ECVF_SetByGameSetting);
 GConfig->SetInt(ControlsSection,TEXT("AimLength"),AimLength,GGameUserSettingsIni);
 AimGapVar->Set(AimGap,ECVF_SetByGameSetting);
 GConfig->SetInt(ControlsSection,TEXT("AimGap"),AimGap,GGameUserSettingsIni);
 AimOutlineVar->Set(AimOutline,ECVF_SetByGameSetting);
 GConfig->SetInt(ControlsSection,TEXT("AimOutline"),AimOutline,GGameUserSettingsIni);
 AimDynamicVar->Set(AimDynamic,ECVF_SetByGameSetting);
 GConfig->SetInt(ControlsSection,TEXT("AimDynamic"),AimDynamic,GGameUserSettingsIni);
 AimDotVar->Set(AimDot,ECVF_SetByGameSetting);
 GConfig->SetInt(ControlsSection,TEXT("AimDot"),AimDot,GGameUserSettingsIni);
 GConfig->SetFloat(ControlsSection,TEXT("Sensitivity"),Sensitivity,GGameUserSettingsIni);
 GConfig->SetBool(ControlsSection,TEXT("InvertY"),InvertY,GGameUserSettingsIni);
 GConfig->Flush(false,GGameUserSettingsIni);
}

float ZSSettings::MouseScale(){return FMath::Clamp(CVarSens.GetValueOnGameThread(),.1f,5.f);}
bool ZSSettings::InvertY(){return CVarInvert.GetValueOnGameThread()!=0;}
void ZSSettings::LoadControls(){
 float Sens=1.f; bool Invert=false;
 int32 Value=0;
 if(GConfig->GetInt(ControlsSection,TEXT("AimCrosshair"),Value,GGameUserSettingsIni)) AimCrosshairVar->Set(FMath::Clamp(Value,0,3),ECVF_SetByGameSetting);
 if(GConfig->GetInt(ControlsSection,TEXT("AimLength"),Value,GGameUserSettingsIni)) AimLengthVar->Set(FMath::Clamp(Value,2,14),ECVF_SetByGameSetting);
 if(GConfig->GetInt(ControlsSection,TEXT("AimGap"),Value,GGameUserSettingsIni)) AimGapVar->Set(FMath::Clamp(Value,0,10),ECVF_SetByGameSetting);
 if(GConfig->GetInt(ControlsSection,TEXT("AimOutline"),Value,GGameUserSettingsIni)) AimOutlineVar->Set(FMath::Clamp(Value,0,1),ECVF_SetByGameSetting);
 if(GConfig->GetInt(ControlsSection,TEXT("AimDynamic"),Value,GGameUserSettingsIni)) AimDynamicVar->Set(FMath::Clamp(Value,0,1),ECVF_SetByGameSetting);
 if(GConfig->GetInt(ControlsSection,TEXT("AimDot"),Value,GGameUserSettingsIni)) AimDotVar->Set(FMath::Clamp(Value,0,1),ECVF_SetByGameSetting);
 GConfig->GetFloat(ControlsSection,TEXT("Sensitivity"),Sens,GGameUserSettingsIni);
 GConfig->GetBool(ControlsSection,TEXT("InvertY"),Invert,GGameUserSettingsIni);
 CVarSens->Set(FMath::Clamp(Sens,.1f,5.f),ECVF_SetByGameSetting);
 CVarInvert->Set(Invert?1:0,ECVF_SetByGameSetting);
}

// ---------------------------------------------------------------------------------------------
// Widget. Matches the settings mockup: logo top left, big SETTINGS title with a gold rule,
// GRAPHICS and CONTROLS glass panels side by side, APPLY (teal) and BACK (gold) pills below.

void SZSSettings::Construct(const FArguments& InArgs,TFunction<void()> InOnBack){
 OnBack=MoveTemp(InOnBack);
 Saved=Pending=FZSSettingsState::Current();
 FindResolutions();
 const FLinearColor BoxFill(.035f,.045f,.055f,.9f);
 ValueStyle=Button(BoxFill,FLinearColor(.06f,.075f,.09f,.95f),FLinearColor(.08f,.1f,.12f,.95f),FLinearColor(1,1,1,.22f),WithAlpha(Teal,.8f),Bone,FLinearColor::White,6);
 ArrowStyle=Button(FLinearColor(1,1,1,0),FLinearColor(1,1,1,.1f),FLinearColor(1,1,1,.18f),FLinearColor(0,0,0,0),FLinearColor(0,0,0,0),Dim,FLinearColor::White,4);
 PrimaryStyle=Button(FLinearColor(.03f,.2f,.18f,.9f),FLinearColor(.05f,.3f,.27f,.95f),FLinearColor(.07f,.38f,.34f,.95f),Teal,FLinearColor::White,Teal,FLinearColor::White,40);
 BackStyle=Button(FLinearColor(.06f,.065f,.07f,.9f),FLinearColor(.1f,.1f,.1f,.92f),FLinearColor(.13f,.13f,.13f,.94f),WithAlpha(Gold,.35f),Gold,Gold,FLinearColor(1,.85f,.45f,1),40);
 QuietStyle=Button(FLinearColor(1,1,1,0),FLinearColor(1,1,1,.08f),FLinearColor(1,1,1,.14f),FLinearColor(1,1,1,.14f),FLinearColor(1,1,1,.45f),Dim,Bone,8);
 auto Thumb=[](const FLinearColor& C){FSlateBrush B=FSlateRoundedBoxBrush(C,11.f); B.SetImageSize(FVector2D(22,22)); return B;};
 SliderStyle=FSliderStyle()
  .SetNormalBarImage(FSlateRoundedBoxBrush(FLinearColor(1,1,1,.16f),3.f))
  .SetHoveredBarImage(FSlateRoundedBoxBrush(FLinearColor(1,1,1,.24f),3.f))
  .SetDisabledBarImage(FSlateRoundedBoxBrush(FLinearColor(1,1,1,.06f),3.f))
  .SetNormalThumbImage(Thumb(Gold))
  .SetHoveredThumbImage(Thumb(FLinearColor(1,.88f,.55f,1)))
  .SetDisabledThumbImage(Thumb(FLinearColor(1,1,1,.2f)))
  .SetBarThickness(6.f);
 const bool bEditor=GIsEditor;

 // Header: logo on the left, the title in the middle with its gold rule.
 TSharedRef<SWidget> Header=SNew(SOverlay)
  +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center)
  [
   SNew(SHorizontalBox)
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Icon(EIcon::Logo,Gold,72,5.f)]
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(18,0,0,0)[SNew(STextBlock).Text(LOCTEXT("LogoZero","ZERO")).Font(Font(30,"Bold",200)).ColorAndOpacity(Bone)]
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14,0,0,0)[SNew(STextBlock).Text(LOCTEXT("LogoStrike","STRIKE")).Font(Font(30,"Bold",200)).ColorAndOpacity(Gold)]
  ]
  +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
  [
   SNew(SVerticalBox)
   +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(STextBlock).Text(LOCTEXT("Title","SETTINGS")).Font(Font(64,"Bold",80)).ColorAndOpacity(Bone)]
   +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,4,0,0)
   [
    SNew(SOverlay)
    +SOverlay::Slot().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(540).HeightOverride(2)[SNew(SImage).Image(Round(WithAlpha(Gold,.45f),1))]]
    +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(120).HeightOverride(3)[SNew(SImage).Image(Round(Gold,1.5f))]]
    +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(10).HeightOverride(10)[SNew(SImage).Image(Round(FLinearColor(1,.9f,.6f,1),5))]]
   ]
  ];

 const FLinearColor PanelFill(.04f,.05f,.06f,.86f), PanelEdge(1,1,1,.12f);
 TSharedRef<SWidget> Body=SNew(SHorizontalBox)
  +SHorizontalBox::Slot().FillWidth(1.55f).Padding(0,0,12,0)
  [
   SNew(SBackgroundBlur).BlurStrength(12).CornerRadius(FVector4(18,18,18,18)).Padding(0)
   [Glass(GraphicsPanel(),PanelFill,PanelEdge,18,FMargin(34,26,34,26))]
  ]
  +SHorizontalBox::Slot().FillWidth(1).Padding(12,0,0,0)
  [
   SNew(SBackgroundBlur).BlurStrength(12).CornerRadius(FVector4(18,18,18,18)).Padding(0)
   [Glass(SNew(SScrollBox)+SScrollBox::Slot().Padding(0,0,12,0)[ControlsPanel()],PanelFill,PanelEdge,18,FMargin(34,26,34,26))]
  ];

 auto Pill=[](const FButtonStyle* Style,EIcon Glyph,const FText& Label,TFunction<FReply()> Click,TFunction<bool()> Enabled,float GlowStrength){
  TSharedRef<SButton> B=SNew(SButton).ButtonStyle(Style).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
   .OnClicked_Lambda([Click]{return Click();})
   [
    SNew(SHorizontalBox)
    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Icon(Glyph,FSlateColor::UseForeground(),44,3.f)]
    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(26,0,0,0)
    [SNew(STextBlock).Text(Label).Font(Font(30,"Bold",300)).ColorAndOpacity(FSlateColor::UseForeground())]
   ];
  if(Enabled) B->SetEnabled(TAttribute<bool>::CreateLambda(MoveTemp(Enabled)));
  return SNew(SBox).WidthOverride(400).HeightOverride(96)
  [
   SNew(SOverlay)
   +SOverlay::Slot()[B]
   +SOverlay::Slot()[Shine(40,GlowStrength)]
  ];
 };

 TSharedRef<SWidget> Footer=SNew(SOverlay)
  +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center)
  [
   SNew(SVerticalBox)
   +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
   [
    SNew(SBox).WidthOverride(190).HeightOverride(42)
    [
     SNew(SButton).ButtonStyle(&QuietStyle).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
     .OnClicked_Lambda([this]{return Defaults();})
     [SNew(STextBlock).Text(LOCTEXT("Defaults","RESET DEFAULTS")).Font(Font(12,"Bold",150)).ColorAndOpacity(FSlateColor::UseForeground())]
    ]
   ]
   +SVerticalBox::Slot().AutoHeight().Padding(2,8,0,0)
   [
    SNew(SBox).WidthOverride(340)
    [
     SNew(STextBlock).AutoWrapText(true).Font(Font(11,"Regular",40)).ColorAndOpacity(Faint)
     .Text_Lambda([this,bEditor]{
       if(Pending!=Saved) return LOCTEXT("Unsaved","Unsaved changes. APPLY to keep them, BACK to discard.");
       return bEditor?LOCTEXT("Editor","In the editor, window mode and resolution only change in Standalone or a packaged build."):FText::GetEmpty();
      })
    ]
   ]
  ]
  +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
  [
   SNew(SHorizontalBox)
   +SHorizontalBox::Slot().AutoWidth().Padding(0,0,16,0)
   [Pill(&PrimaryStyle,EIcon::Check,LOCTEXT("Apply","APPLY"),[this]{return Apply();},[this]{return Pending!=Saved;},2.f)]
   +SHorizontalBox::Slot().AutoWidth().Padding(16,0,0,0)
   [Pill(&BackStyle,EIcon::Back,LOCTEXT("Back","BACK"),[this]{return Back();},nullptr,1.f)]
  ];

 ChildSlot
 [
  SNew(SOverlay)
  +SOverlay::Slot()[SNew(SImage).Image(&White).ColorAndOpacity(FLinearColor(.01f,.02f,.025f,.72f))]
  +SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill).Padding(FMargin(90,34,90,40))
  [
   SNew(SVerticalBox)
   +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,22)[Header]
   +SVerticalBox::Slot().FillHeight(1)[Body]
   +SVerticalBox::Slot().AutoHeight().Padding(0,28,0,0)[Footer]
  ]
 ];
}

TSharedRef<SWidget> SZSSettings::PanelHeader(EIcon Glyph,const FText& Title){
 return SNew(SVerticalBox)
  +SVerticalBox::Slot().AutoHeight()
  [
   SNew(SHorizontalBox)
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Icon(Glyph,Teal,46,2.5f)]
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(20,0,0,0)[SNew(STextBlock).Text(Title).Font(Font(24,"Bold",180)).ColorAndOpacity(Bone)]
  ]
  +SVerticalBox::Slot().AutoHeight().Padding(0,14,0,10)
  [SNew(SBox).HeightOverride(1)[SNew(SImage).Image(&White).ColorAndOpacity(FLinearColor(1,1,1,.16f))]];
}

TSharedRef<SWidget> SZSSettings::Row(const FText& Label,TSharedRef<SWidget> Control,float ControlWidth){
 return SNew(SBox).HeightOverride(60)
 [
  SNew(SHorizontalBox)
  +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
  [SNew(STextBlock).Text(Label).Font(Font(19,"Regular",20)).ColorAndOpacity(Bone)]
  +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
  [SNew(SBox).WidthOverride(ControlWidth)[Control]]
 ];
}

TSharedRef<SWidget> SZSSettings::ValueBox(TFunction<FText()> Value,TFunction<void(int32)> Step,TFunction<bool()> Enabled,TFunction<FSlateColor()> Color,TSharedPtr<SWidget> Lead,float Height){
 // A rounded box: clicking it steps forward; the small arrows at its right end step either way.
 auto Arrow=[this,Step](int32 Dir){
  return SNew(SBox).WidthOverride(28).HeightOverride(30)
  [
   SNew(SButton).ButtonStyle(&ArrowStyle).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
   .OnClicked_Lambda([Step,Dir]{Step(Dir); return FReply::Handled();})
   [Icon(Dir<0?EIcon::Left:EIcon::Right,FSlateColor::UseForeground(),20,2.f)]
  ];
 };
 TSharedRef<SHorizontalBox> Inside=SNew(SHorizontalBox);
 if(Lead.IsValid()) Inside->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,16,0)[Lead.ToSharedRef()];
 TSharedRef<STextBlock> Txt=SNew(STextBlock).Text_Lambda(MoveTemp(Value)).Font(Font(18,"Regular",20));
 if(Color) Txt->SetColorAndOpacity(TAttribute<FSlateColor>::CreateLambda(MoveTemp(Color)));
 else Txt->SetColorAndOpacity(FSlateColor::UseForeground());
 Inside->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Txt];

 TSharedRef<SWidget> Box=SNew(SBox).HeightOverride(Height)
 [
  SNew(SOverlay)
  +SOverlay::Slot()
  [
   SNew(SButton).ButtonStyle(&ValueStyle).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
   .ContentPadding(FMargin(18,0,66,0))
   .OnClicked_Lambda([Step]{Step(1); return FReply::Handled();})
   [Inside]
  ]
  +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0,0,6,0)
  [
   SNew(SHorizontalBox)
   +SHorizontalBox::Slot().AutoWidth()[Arrow(-1)]
   +SHorizontalBox::Slot().AutoWidth()[Arrow(1)]
  ]
  +SOverlay::Slot()[Shine(6,.6f)]
 ];
 if(Enabled) Box->SetEnabled(TAttribute<bool>::CreateLambda(MoveTemp(Enabled)));
 return Box;
}

TSharedRef<SWidget> SZSSettings::Slider(float Min,float Max,float StepSize,TFunction<float()> Get,TFunction<void(float)> Set,TFunction<FText()> Value,float ValueWidth){
 return SNew(SHorizontalBox)
  +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0,0,22,0)
  [
   SNew(SSlider).Style(&SliderStyle).MinValue(Min).MaxValue(Max).StepSize(StepSize).MouseUsesStep(true)
   .Cursor(EMouseCursor::Hand)
   .SliderBarColor(Teal)
   .Value_Lambda(MoveTemp(Get))
   .OnValueChanged_Lambda(MoveTemp(Set))
  ]
  +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
  [
   SNew(SBox).WidthOverride(ValueWidth).HeightOverride(50)
   [
    SNew(SBorder).BorderImage(Round(FLinearColor(.035f,.045f,.055f,.9f),6,FLinearColor(1,1,1,.22f),1.f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
    [SNew(STextBlock).Text_Lambda(MoveTemp(Value)).Font(Font(18,"Regular",20)).ColorAndOpacity(Bone)]
   ]
  ];
}

TSharedRef<SWidget> SZSSettings::GraphicsPanel(){
 TSharedRef<SVerticalBox> Rows=SNew(SVerticalBox);
 auto Add=[&Rows](TSharedRef<SWidget> W){Rows->AddSlot().AutoHeight()[W];};
 Add(Row(LOCTEXT("Window","Window Mode"),ValueBox(
  [this]{
   switch(Pending.WindowMode){
    case 0: return LOCTEXT("Full","Fullscreen");
    case 1: return LOCTEXT("Borderless","Windowed Fullscreen");
    default: return LOCTEXT("Windowed","Windowed");
   }
  },
  [this](int32 Dir){Pending.WindowMode=(Pending.WindowMode+Dir+3)%3;})));
 Add(Row(LOCTEXT("Res","Resolution"),ValueBox(
  [this]{
   if(Pending.WindowMode!=2){
    const FIntPoint D=Settings()?Settings()->GetDesktopResolution():Pending.Resolution;
    return FText::FromString(FString::Printf(TEXT("%dx%d  (native)"),D.X,D.Y));
   }
   return FText::FromString(FString::Printf(TEXT("%dx%d"),Pending.Resolution.X,Pending.Resolution.Y));
  },
  [this](int32 Dir){StepResolution(Dir);},
  [this]{return Pending.WindowMode==2;})));
 // Unlimited shows gold with an infinity sign, like the mockup.
 TSharedRef<SWidget> Inf=SNew(SBox).Visibility_Lambda([this]{return Pending.FrameCap<=0?EVisibility::HitTestInvisible:EVisibility::Collapsed;})
  [Icon(EIcon::Infinity,Gold,40,3.f)];
 Add(Row(LOCTEXT("Cap","FPS Limit"),ValueBox(
  [this]{return Pending.FrameCap<=0?LOCTEXT("Unlimited","Unlimited"):FText::FromString(FString::Printf(TEXT("%d FPS"),Pending.FrameCap));},
  [this](int32 Dir){Pending.FrameCap=Cycle(Caps,Pending.FrameCap,Dir);},
  nullptr,
  [this]{return FSlateColor(Pending.FrameCap<=0?Gold:Bone);},
  Inf)));
 Add(Row(LOCTEXT("VSync","VSync"),ValueBox(
  [this]{return Pending.VSync?LOCTEXT("On","On"):LOCTEXT("Off","Off");},
  [this](int32){Pending.VSync=!Pending.VSync;})));
 // FPS counter: a toggle switch inside the box.
 TSharedRef<SWidget> Toggle=SNew(SBox).WidthOverride(56).HeightOverride(28)
  [
   SNew(SOverlay)
   +SOverlay::Slot()
   [SNew(SImage).Image_Lambda([this]{return Pending.ShowFps?Round(FLinearColor(.06f,.42f,.38f,1),14):Round(FLinearColor(1,1,1,.12f),14);})]
   +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(3)
   [SNew(SBox).WidthOverride(22).HeightOverride(22).Visibility_Lambda([this]{return Pending.ShowFps?EVisibility::HitTestInvisible:EVisibility::Collapsed;})[SNew(SImage).Image(Round(Teal,11))]]
   +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(3)
   [SNew(SBox).WidthOverride(22).HeightOverride(22).Visibility_Lambda([this]{return Pending.ShowFps?EVisibility::Collapsed:EVisibility::HitTestInvisible;})[SNew(SImage).Image(Round(FLinearColor(.6f,.6f,.6f,1),11))]]
  ];
 Add(Row(LOCTEXT("Fps","FPS Counter"),ValueBox(
  [this]{return Pending.ShowFps?LOCTEXT("On","On"):LOCTEXT("Off","Off");},
  [this](int32){Pending.ShowFps=!Pending.ShowFps;},
  nullptr,nullptr,Toggle)));
 Add(Row(LOCTEXT("Preset","Quality Preset"),ValueBox(
  [this]{return FText::FromString(UZSGraphics::Name(EZSGraphicsPreset(FMath::Clamp(Pending.Preset,0,4))));},
  [this](int32 Dir){
   // Low..Ultra cycle; Custom is reached by changing a single group below.
   const int32 From=Pending.Preset>3?(Dir>0?-1:4):Pending.Preset;
   SetPreset((From+Dir+4)%4);
  })));
 // Render scale: a slider over the listed choices (index into Scales; 0 is the preset's own).
 Add(Row(LOCTEXT("Scale","Render Scale"),Slider(0,float(UE_ARRAY_COUNT(Scales)-1),1,
  [this]{return float(FMath::Max(0,IndexOf(Scales,Pending.RenderScale)));},
  [this](float V){Pending.RenderScale=Scales[FMath::Clamp(FMath::RoundToInt(V),0,int32(UE_ARRAY_COUNT(Scales))-1)];},
  [this]{
   const int32 Auto=UZSGraphics::PresetRenderScale(EZSGraphicsPreset(FMath::Clamp(Pending.Preset,0,4)));
   return Pending.RenderScale<=0?FText::FromString(FString::Printf(TEXT("Auto %d%%"),Auto)):FText::FromString(FString::Printf(TEXT("%d%%"),Pending.RenderScale));
  },180),600));

 // Scalability groups: gold label and rule, then a 4 x 2 grid.
 Rows->AddSlot().AutoHeight().Padding(0,16,0,10)
 [
  SNew(SHorizontalBox)
  +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(LOCTEXT("Groups","SCALABILITY GROUPS")).Font(Font(17,"Bold",120)).ColorAndOpacity(Gold)]
  +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(14,0,0,0)
  [SNew(SBox).HeightOverride(1)[SNew(SImage).Image(&White).ColorAndOpacity(WithAlpha(Gold,.55f))]]
 ];
 for(int32 RowI=0;RowI<2;++RowI){
  TSharedRef<SHorizontalBox> Grid=SNew(SHorizontalBox);
  for(int32 Col=0;Col<4;++Col){
   const int32 G=RowI*4+Col;
   Grid->AddSlot().FillWidth(1).Padding(Col?8:0,0,Col<3?8:0,0)
   [
    SNew(SVerticalBox).ToolTipText(FText::FromString(GroupInfo[G].Hint))
    +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,0,0,8)
    [SNew(STextBlock).Text(FText::FromString(GroupInfo[G].Label)).Font(Font(15,"Regular",20)).ColorAndOpacity(Bone)]
    +SVerticalBox::Slot().AutoHeight()
    [
     ValueBox([this,G]{return FText::FromString(FString(LevelNames[FMath::Clamp(Pending.Groups[G],0,3)]).Left(1)+FString(LevelNames[FMath::Clamp(Pending.Groups[G],0,3)]).Mid(1).ToLower());},
      [this,G](int32 Dir){SetGroup(G,(Pending.Groups[G]+Dir+4)%4);},nullptr,nullptr,nullptr,44)
    ]
   ];
  }
  Rows->AddSlot().AutoHeight().Padding(0,0,0,14)[Grid];
 }

 return SNew(SVerticalBox)
  +SVerticalBox::Slot().AutoHeight()[PanelHeader(EIcon::Monitor,LOCTEXT("TabGfx","GRAPHICS"))]
  +SVerticalBox::Slot().FillHeight(1)[SNew(SScrollBox)+SScrollBox::Slot().Padding(FMargin(0,0,12,0))[Rows]];
}

TSharedRef<SWidget> SZSSettings::ControlsPanel(){
 auto Setting=[this](const FText& Label,int32* Field,int32 Min,int32 Max){
  return Row(Label,ValueBox([Field,Max]{
   if(Max==3){
    static const TCHAR* Names[]={TEXT("White"),TEXT("Cyan"),TEXT("Yellow"),TEXT("Red")};
    return FText::FromString(Names[FMath::Clamp(*Field,0,3)]);
   }
   if(Max==1) return *Field?LOCTEXT("AimOn","On"):LOCTEXT("AimOff","Off");
   return FText::AsNumber(*Field);
  },[Field,Min,Max](int32 Dir){const int32 Count=Max-Min+1; *Field=Min+(*Field-Min+Count+Dir)%Count;}),202);
 };
 return SNew(SVerticalBox)
  +SVerticalBox::Slot().AutoHeight()[PanelHeader(EIcon::Crosshair,LOCTEXT("TabCtl","CONTROLS"))]
  +SVerticalBox::Slot().AutoHeight().Padding(0,8,0,8)
  [SNew(STextBlock).Text(LOCTEXT("Sens","Sensitivity")).Font(Font(19,"Regular",20)).ColorAndOpacity(Bone)
   .ToolTipText(LOCTEXT("SensHint","Look speed. 1.00 is the default; aiming down sights scales with it"))]
  +SVerticalBox::Slot().AutoHeight()
  [
   Slider(.1f,5.f,.01f,
    [this]{return Pending.Sensitivity;},
    [this](float V){Pending.Sensitivity=FMath::RoundToFloat(V*100.f)/100.f;},
    [this]{return FText::FromString(FString::Printf(TEXT("%.2f"),Pending.Sensitivity));},150)
  ]
  +SVerticalBox::Slot().AutoHeight().Padding(0,22,0,0)
  [
   SNew(SHorizontalBox).ToolTipText(LOCTEXT("InvertHint","Mouse forward looks down"))
   +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
   [SNew(STextBlock).Text(LOCTEXT("Invert","Invert Y")).Font(Font(19,"Regular",20)).ColorAndOpacity(Bone)]
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
   [
    SNew(SBox).WidthOverride(260).HeightOverride(54)
    [
     SNew(SOverlay)
     +SOverlay::Slot()
     [
      SNew(SButton).ButtonStyle(&ValueStyle).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
      .ContentPadding(FMargin(22,0,18,0))
      .OnClicked_Lambda([this]{Pending.InvertY=!Pending.InvertY; return FReply::Handled();})
      [
       SNew(SHorizontalBox)
       +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
       [SNew(STextBlock).Text_Lambda([this]{return Pending.InvertY?LOCTEXT("On","On"):LOCTEXT("Off","Off");}).Font(Font(18,"Regular",20)).ColorAndOpacity(FSlateColor::UseForeground())]
       +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Icon(EIcon::Undo,Gold,34,2.5f)]
      ]
     ]
     +SOverlay::Slot()[Shine(6,.6f)]
    ]
   ]
  ]
  +SVerticalBox::Slot().AutoHeight().Padding(0,16,0,6)[PanelHeader(EIcon::Crosshair,LOCTEXT("AimHeader","CROSSHAIR"))]
  +SVerticalBox::Slot().AutoHeight()[Setting(LOCTEXT("AimCrosshair","Colour"),&Pending.AimCrosshair,0,3)]
  +SVerticalBox::Slot().AutoHeight()[Setting(LOCTEXT("AimLength","Length"),&Pending.AimLength,2,14)]
  +SVerticalBox::Slot().AutoHeight()[Setting(LOCTEXT("AimGap","Gap"),&Pending.AimGap,0,10)]
  +SVerticalBox::Slot().AutoHeight()[Setting(LOCTEXT("AimOutline","Outline"),&Pending.AimOutline,0,1)]
  +SVerticalBox::Slot().AutoHeight()[Setting(LOCTEXT("AimDynamic","Movement"),&Pending.AimDynamic,0,1)]
  +SVerticalBox::Slot().AutoHeight()[Setting(LOCTEXT("AimDot","Centre dot"),&Pending.AimDot,0,1)]
  +SVerticalBox::Slot().FillHeight(1);
}

void SZSSettings::FindResolutions(){
 Resolutions.Reset();
 TArray<FIntPoint> Found;
 UKismetSystemLibrary::GetSupportedFullscreenResolutions(Found);
 // Common sizes too, so windowed mode always has choices (and 4K shows on a 4K desktop even if
 // the driver lists nothing). Larger than the desktop only when the monitor reports it.
 const FIntPoint Desktop=Settings()?Settings()->GetDesktopResolution():FIntPoint(1920,1080);
 const FIntPoint Common[]={{1280,720},{1366,768},{1600,900},{1920,1080},{2560,1080},{2560,1440},{3440,1440},{3840,2160}};
 for(const FIntPoint& C:Common) if(C.X<=Desktop.X&&C.Y<=Desktop.Y) Found.Add(C);
 Found.Add(Desktop);
 for(const FIntPoint& R:Found) if(R.X>=1024&&R.Y>=576&&R.X<=Desktop.X&&R.Y<=Desktop.Y) Resolutions.AddUnique(R);
 Resolutions.Sort([](const FIntPoint& A,const FIntPoint& B){return A.X!=B.X?A.X<B.X:A.Y<B.Y;});
 if(!Resolutions.Contains(Pending.Resolution)){
  Resolutions.Add(Pending.Resolution);
  Resolutions.Sort([](const FIntPoint& A,const FIntPoint& B){return A.X!=B.X?A.X<B.X:A.Y<B.Y;});
 }
}

void SZSSettings::StepResolution(int32 Dir){
 if(!Resolutions.Num()) return;
 int32 I=Resolutions.IndexOfByKey(Pending.Resolution);
 if(I<0) I=0;
 Pending.Resolution=Resolutions[(I+Dir+Resolutions.Num())%Resolutions.Num()];
}

void SZSSettings::SetPreset(int32 P){
 Pending.Preset=FMath::Clamp(P,0,3);
 for(int32& G:Pending.Groups) G=Pending.Preset;
}

void SZSSettings::SetGroup(int32 G,int32 Level){
 Pending.Groups[G]=Level;
 // Back to a named preset when every group agrees again.
 bool Same=true;
 for(int32 I=1;I<8;++I) Same&=Pending.Groups[I]==Pending.Groups[0];
 Pending.Preset=Same?Pending.Groups[0]:int32(EZSGraphicsPreset::Custom);
}

FReply SZSSettings::Apply(){
 Pending.Apply();
 Saved=Pending=FZSSettingsState::Current();
 FindResolutions();
 return FReply::Handled();
}

FReply SZSSettings::Back(){
 Pending=Saved;
 if(OnBack) OnBack();
 return FReply::Handled();
}

FReply SZSSettings::Defaults(){
 const FZSSettingsState Keep=Pending;
 Pending=FZSSettingsState();
 // Defaults keep the display you're on; they reset quality, pacing and controls.
 Pending.WindowMode=Keep.WindowMode;
 Pending.Resolution=Keep.Resolution;
 SetPreset(int32(EZSGraphicsPreset::High));
 return FReply::Handled();
}

FReply SZSSettings::OnKeyDown(const FGeometry& MyGeometry,const FKeyEvent& InKeyEvent){
 const FKey K=InKeyEvent.GetKey();
 if(K==EKeys::Escape||K==EKeys::M) return Back();
 if(K==EKeys::Enter&&Pending!=Saved) return Apply();
 // Swallow everything else so the main menu's quick keys (1 2 3) don't fire behind the page.
 return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
