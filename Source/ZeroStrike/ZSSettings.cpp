#include "ZSSettings.h"
#include "ZSRender.h"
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

namespace {
const FLinearColor Bone(.93f,.91f,.87f,1), Dim(.93f,.91f,.87f,.55f), Faint(1,1,1,.35f), Red(1,.27f,.33f,1), Teal(.2f,.95f,.78f,1), Gold(1,.62f,.2f,1);
const FLinearColor Ink(.02f,.035f,.05f,1);
const TCHAR* ControlsSection=TEXT("ZeroStrike.Controls");

TAutoConsoleVariable<float> CVarSens(TEXT("zs.input.Sensitivity"),1.f,TEXT("Mouse look multiplier, 1 is the default feel. Saved from the settings page."));
TAutoConsoleVariable<int32> CVarInvert(TEXT("zs.input.InvertY"),0,TEXT("1 inverts mouse look up and down."));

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

FSlateFontInfo SFont(int32 Size,const ANSICHAR* Face="Bold",int32 Spacing=0){
 FSlateFontInfo F=FCoreStyle::GetDefaultFontStyle(Face,Size);
 F.LetterSpacing=Spacing;
 return F;
}

FButtonStyle MakeStyle(const FLinearColor& Normal,const FLinearColor& Hover,const FLinearColor& Press,const FLinearColor& Outline,const FLinearColor& HoverOutline,const FLinearColor& Fore,const FLinearColor& HoverFore,float Radius){
 FButtonStyle S;
 S.SetNormal(FSlateRoundedBoxBrush(Normal,Radius,Outline,1.f));
 S.SetHovered(FSlateRoundedBoxBrush(Hover,Radius,HoverOutline,1.5f));
 S.SetPressed(FSlateRoundedBoxBrush(Press,Radius,HoverOutline,1.5f));
 S.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(1,1,1,.02f),Radius,FLinearColor(1,1,1,.04f),1.f));
 S.SetNormalPadding(FMargin(0)); S.SetPressedPadding(FMargin(0,1,0,0));
 S.SetNormalForeground(FSlateColor(Fore)); S.SetHoveredForeground(FSlateColor(HoverFore)); S.SetPressedForeground(FSlateColor(HoverFore));
 S.SetDisabledForeground(FSlateColor(FLinearColor(1,1,1,.25f)));
 return S;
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
 return St;
}

bool FZSSettingsState::operator==(const FZSSettingsState& O) const{
 for(int32 G=0;G<8;++G) if(Groups[G]!=O.Groups[G]) return false;
 return WindowMode==O.WindowMode&&Resolution==O.Resolution&&FrameCap==O.FrameCap&&VSync==O.VSync&&ShowFps==O.ShowFps
  &&Preset==O.Preset&&RenderScale==O.RenderScale&&FMath::IsNearlyEqual(Sensitivity,O.Sensitivity,.001f)&&InvertY==O.InvertY;
}

void FZSSettingsState::Apply() const{
 UGameUserSettings* S=Settings();
 UZSGraphics* G=Graphics();
 if(S){
  // Display. Windowed fullscreen always covers the monitor at its own resolution; the render
  // scale below sets how many pixels the 3D scene actually draws.
  const EWindowMode::Type Mode=EWindowMode::ConvertIntToWindowMode(WindowMode);
  S->SetFullscreenMode(Mode);
  S->SetScreenResolution(Mode==EWindowMode::WindowedFullscreen?S->GetDesktopResolution():Resolution);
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
 GConfig->SetFloat(ControlsSection,TEXT("Sensitivity"),Sensitivity,GGameUserSettingsIni);
 GConfig->SetBool(ControlsSection,TEXT("InvertY"),InvertY,GGameUserSettingsIni);
 GConfig->Flush(false,GGameUserSettingsIni);
}

float ZSSettings::MouseScale(){return FMath::Clamp(CVarSens.GetValueOnGameThread(),.1f,5.f);}
bool ZSSettings::InvertY(){return CVarInvert.GetValueOnGameThread()!=0;}
void ZSSettings::LoadControls(){
 float Sens=1.f; bool Invert=false;
 GConfig->GetFloat(ControlsSection,TEXT("Sensitivity"),Sens,GGameUserSettingsIni);
 GConfig->GetBool(ControlsSection,TEXT("InvertY"),Invert,GGameUserSettingsIni);
 CVarSens->Set(FMath::Clamp(Sens,.1f,5.f),ECVF_SetByGameSetting);
 CVarInvert->Set(Invert?1:0,ECVF_SetByGameSetting);
}

// ---------------------------------------------------------------------------------------------
// Widget

void SZSSettings::Construct(const FArguments& InArgs,TFunction<void()> InOnBack){
 OnBack=MoveTemp(InOnBack);
 Saved=Pending=FZSSettingsState::Current();
 FindResolutions();

 ArrowStyle=MakeStyle(FLinearColor(1,1,1,.04f),FLinearColor(1,1,1,.12f),FLinearColor(1,1,1,.2f),FLinearColor(1,1,1,.08f),FLinearColor(Teal.R,Teal.G,Teal.B,.8f),Dim,FLinearColor::White,6);
 ValueStyle=MakeStyle(FLinearColor(1,1,1,0),FLinearColor(1,1,1,.05f),FLinearColor(1,1,1,.1f),FLinearColor(0,0,0,0),FLinearColor(0,0,0,0),Bone,FLinearColor::White,6);
 PrimaryStyle=MakeStyle(FLinearColor(Red.R,Red.G,Red.B,.92f),Red,FLinearColor(.75f,.18f,.24f,1),FLinearColor(0,0,0,0),FLinearColor(1,1,1,.6f),FLinearColor::White,FLinearColor::White,6);
 QuietStyle=MakeStyle(FLinearColor(1,1,1,0),FLinearColor(1,1,1,.08f),FLinearColor(1,1,1,.14f),FLinearColor(1,1,1,.12f),FLinearColor(1,1,1,.45f),Dim,Bone,6);
 TabStyle=MakeStyle(FLinearColor(1,1,1,0),FLinearColor(1,1,1,.06f),FLinearColor(1,1,1,.1f),FLinearColor(0,0,0,0),FLinearColor(0,0,0,0),Dim,Bone,4);
 auto Thumb=[](const FLinearColor& C){FSlateBrush B=FSlateRoundedBoxBrush(C,8.f); B.SetImageSize(FVector2D(16,16)); return B;};
 SliderStyle=FSliderStyle()
  .SetNormalBarImage(FSlateRoundedBoxBrush(FLinearColor(1,1,1,.14f),2.f))
  .SetHoveredBarImage(FSlateRoundedBoxBrush(FLinearColor(1,1,1,.22f),2.f))
  .SetDisabledBarImage(FSlateRoundedBoxBrush(FLinearColor(1,1,1,.06f),2.f))
  .SetNormalThumbImage(Thumb(Teal))
  .SetHoveredThumbImage(Thumb(FLinearColor::White))
  .SetDisabledThumbImage(Thumb(FLinearColor(1,1,1,.2f)))
  .SetBarThickness(4.f);

 const bool bEditor=GIsEditor;
 ChildSlot
 [
  SNew(SOverlay)
  +SOverlay::Slot()[SNew(SImage).Image(&White).ColorAndOpacity(FLinearColor(0,0,0,.45f))]
  +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Fill).Padding(FMargin(40,56))
  [
   SNew(SBox).WidthOverride(1040)
   [
    SNew(SBackgroundBlur).BlurStrength(14).Padding(FMargin(0))
    [
     SNew(SBorder).BorderImage(&White).BorderBackgroundColor(FLinearColor(Ink.R,Ink.G,Ink.B,.9f)).Padding(FMargin(56,44,56,32))
     [
      SNew(SVerticalBox)
      // Header: title and tabs.
      +SVerticalBox::Slot().AutoHeight()
      [
       SNew(SHorizontalBox)
       +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
       [SNew(STextBlock).Text(LOCTEXT("Title","SETTINGS")).Font(SFont(34,"Bold",120)).ColorAndOpacity(Bone)]
       +SHorizontalBox::Slot().FillWidth(1)
       +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[TabButton(0,LOCTEXT("TabGfx","GRAPHICS"))]
       +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8,0,0,0)[TabButton(1,LOCTEXT("TabCtl","CONTROLS"))]
      ]
      +SVerticalBox::Slot().AutoHeight().Padding(0,16,0,6)
      [SNew(SBox).HeightOverride(1)[SNew(SImage).Image(&White).ColorAndOpacity(FLinearColor(1,1,1,.1f))]]
      // Body.
      +SVerticalBox::Slot().FillHeight(1)
      [
       SNew(SWidgetSwitcher).WidgetIndex_Lambda([this]{return Tab;})
       +SWidgetSwitcher::Slot()[GraphicsTab()]
       +SWidgetSwitcher::Slot()[ControlsTab()]
      ]
      +SVerticalBox::Slot().AutoHeight().Padding(0,6,0,18)
      [SNew(SBox).HeightOverride(1)[SNew(SImage).Image(&White).ColorAndOpacity(FLinearColor(1,1,1,.1f))]]
      // Footer.
      +SVerticalBox::Slot().AutoHeight()
      [
       SNew(SHorizontalBox)
       +SHorizontalBox::Slot().AutoWidth()
       [
        SNew(SBox).WidthOverride(190).HeightOverride(46)
        [
         SNew(SButton).ButtonStyle(&QuietStyle).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
         .OnClicked_Lambda([this]{return Defaults();})
         [SNew(STextBlock).Text(LOCTEXT("Defaults","RESET DEFAULTS")).Font(SFont(12,"Bold",150)).ColorAndOpacity(FSlateColor::UseForeground())]
        ]
       ]
       +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(20,0)
       [
        SNew(STextBlock).AutoWrapText(true).Font(SFont(10,"Regular",40)).ColorAndOpacity(Faint)
        .Text_Lambda([this,bEditor]{
          if(Pending!=Saved) return LOCTEXT("Unsaved","Unsaved changes. APPLY to keep them, BACK to discard.");
          return bEditor?LOCTEXT("Editor","In the editor, window mode and resolution only change in Standalone or a packaged build."):FText::GetEmpty();
         })
       ]
       +SHorizontalBox::Slot().AutoWidth()
       [
        SNew(SBox).WidthOverride(150).HeightOverride(46)
        [
         SNew(SButton).ButtonStyle(&QuietStyle).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
         .OnClicked_Lambda([this]{return Back();})
         [SNew(STextBlock).Text(LOCTEXT("Back","BACK")).Font(SFont(13,"Bold",200)).ColorAndOpacity(FSlateColor::UseForeground())]
        ]
       ]
       +SHorizontalBox::Slot().AutoWidth().Padding(12,0,0,0)
       [
        SNew(SBox).WidthOverride(170).HeightOverride(46)
        [
         SNew(SButton).ButtonStyle(&PrimaryStyle).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
         .IsEnabled_Lambda([this]{return Pending!=Saved;})
         .OnClicked_Lambda([this]{return Apply();})
         [SNew(STextBlock).Text(LOCTEXT("Apply","APPLY")).Font(SFont(13,"Bold",200)).ColorAndOpacity(FSlateColor::UseForeground())]
        ]
       ]
      ]
     ]
    ]
   ]
  ]
 ];
}

TSharedRef<SWidget> SZSSettings::TabButton(int32 Index,const FText& Label){
 return SNew(SBox).HeightOverride(40)
 [
  SNew(SButton).ButtonStyle(&TabStyle).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
  .OnClicked_Lambda([this,Index]{Tab=Index; return FReply::Handled();})
  [
   SNew(SVerticalBox)
   +SVerticalBox::Slot().AutoHeight().Padding(16,0,16,6)
   [
    SNew(STextBlock).Text(Label).Font(SFont(13,"Bold",200))
    .ColorAndOpacity_Lambda([this,Index]{return FSlateColor(Tab==Index?Bone:Dim);})
   ]
   +SVerticalBox::Slot().AutoHeight().Padding(16,0)
   [
    SNew(SBox).HeightOverride(2)
    [SNew(SImage).Image(&White).ColorAndOpacity_Lambda([this,Index]{return FSlateColor(Tab==Index?Red:FLinearColor(0,0,0,0));})]
   ]
  ]
 ];
}

TSharedRef<SWidget> SZSSettings::Section(const FText& Title){
 return SNew(SBox).Padding(FMargin(0,22,0,8))
 [
  SNew(SHorizontalBox)
  +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(22).HeightOverride(2)[SNew(SImage).Image(&White).ColorAndOpacity(Teal)]]
  +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12,0,0,0)[SNew(STextBlock).Text(Title).Font(SFont(11,"Bold",300)).ColorAndOpacity(Dim)]
 ];
}

TSharedRef<SWidget> SZSSettings::StepRow(const FText& Label,const FText& Hint,TFunction<FText()> Value,TFunction<void(int32)> Step,TFunction<bool()> Enabled){
 auto Arrow=[this,Step](int32 Dir,const FText& Glyph){
  return SNew(SBox).WidthOverride(42).HeightOverride(40)
  [
   SNew(SButton).ButtonStyle(&ArrowStyle).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
   .OnClicked_Lambda([Step,Dir]{Step(Dir); return FReply::Handled();})
   [SNew(STextBlock).Text(Glyph).Font(SFont(14,"Bold")).ColorAndOpacity(FSlateColor::UseForeground())]
  ];
 };
 TSharedRef<SWidget> Row=SNew(SBox).HeightOverride(58)
 [
  SNew(SHorizontalBox)
  +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
  [
   SNew(SVerticalBox)
   +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(Label).Font(SFont(15,"Bold",40)).ColorAndOpacity(Bone)]
   +SVerticalBox::Slot().AutoHeight().Padding(0,3,0,0)[SNew(STextBlock).Text(Hint).Font(SFont(10,"Regular",30)).ColorAndOpacity(Faint)]
  ]
  +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
  [
   SNew(SBox).WidthOverride(380)
   [
    SNew(SHorizontalBox)
    +SHorizontalBox::Slot().AutoWidth()[Arrow(-1,LOCTEXT("Prev","<"))]
    +SHorizontalBox::Slot().FillWidth(1).Padding(6,0)
    [
     SNew(SBox).HeightOverride(40)
     [
      SNew(SButton).ButtonStyle(&ValueStyle).HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
      .OnClicked_Lambda([Step]{Step(1); return FReply::Handled();})
      [SNew(STextBlock).Text_Lambda(MoveTemp(Value)).Font(SFont(13,"Bold",150)).ColorAndOpacity(FSlateColor::UseForeground())]
     ]
    ]
    +SHorizontalBox::Slot().AutoWidth()[Arrow(1,LOCTEXT("Next",">"))]
   ]
  ]
 ];
 if(Enabled) Row->SetEnabled(TAttribute<bool>::CreateLambda(MoveTemp(Enabled)));
 return Row;
}

TSharedRef<SWidget> SZSSettings::SliderRow(const FText& Label,const FText& Hint,float Min,float Max,float StepSize,TFunction<float()> Get,TFunction<void(float)> Set,TFunction<FText()> Value){
 return SNew(SBox).HeightOverride(58)
 [
  SNew(SHorizontalBox)
  +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
  [
   SNew(SVerticalBox)
   +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(Label).Font(SFont(15,"Bold",40)).ColorAndOpacity(Bone)]
   +SVerticalBox::Slot().AutoHeight().Padding(0,3,0,0)[SNew(STextBlock).Text(Hint).Font(SFont(10,"Regular",30)).ColorAndOpacity(Faint)]
  ]
  +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
  [
   SNew(SBox).WidthOverride(380)
   [
    SNew(SHorizontalBox)
    +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(4,0,16,0)
    [
     SNew(SSlider).Style(&SliderStyle).MinValue(Min).MaxValue(Max).StepSize(StepSize).MouseUsesStep(true)
     .Cursor(EMouseCursor::Hand)
     .Value_Lambda(MoveTemp(Get))
     .OnValueChanged_Lambda(MoveTemp(Set))
    ]
    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
    [
     SNew(SBox).WidthOverride(70).HAlign(HAlign_Right)
     [SNew(STextBlock).Text_Lambda(MoveTemp(Value)).Font(SFont(13,"Bold",100)).ColorAndOpacity(Bone)]
    ]
   ]
  ]
 ];
}

TSharedRef<SWidget> SZSSettings::GraphicsTab(){
 TSharedRef<SVerticalBox> Rows=SNew(SVerticalBox);
 auto Add=[&Rows](TSharedRef<SWidget> W){Rows->AddSlot().AutoHeight()[W];};

 Add(Section(LOCTEXT("Display","DISPLAY")));
 Add(StepRow(LOCTEXT("Window","Window mode"),LOCTEXT("WindowHint","Windowed fullscreen alt-tabs instantly; fullscreen has the lowest latency"),
  [this]{
   switch(Pending.WindowMode){
    case 0: return LOCTEXT("Full","FULLSCREEN");
    case 1: return LOCTEXT("Borderless","WINDOWED FULLSCREEN");
    default: return LOCTEXT("Windowed","WINDOWED");
   }
  },
  [this](int32 Dir){Pending.WindowMode=(Pending.WindowMode+Dir+3)%3;}));
 Add(StepRow(LOCTEXT("Res","Resolution"),LOCTEXT("ResHint","Every mode your monitor reports, up to 4K (3840 x 2160) and above"),
  [this]{
   if(Pending.WindowMode==1){
    const FIntPoint D=Settings()?Settings()->GetDesktopResolution():Pending.Resolution;
    return FText::FromString(FString::Printf(TEXT("%d x %d  (NATIVE)"),D.X,D.Y));
   }
   return FText::FromString(FString::Printf(TEXT("%d x %d"),Pending.Resolution.X,Pending.Resolution.Y));
  },
  [this](int32 Dir){StepResolution(Dir);},
  [this]{return Pending.WindowMode!=1;}));
 Add(StepRow(LOCTEXT("Cap","Frame rate limit"),LOCTEXT("CapHint","Unlimited renders as fast as your PC can; set near your monitor's refresh to save power"),
  [this]{return Pending.FrameCap<=0?LOCTEXT("Unlimited","UNLIMITED"):FText::FromString(FString::Printf(TEXT("%d FPS"),Pending.FrameCap));},
  [this](int32 Dir){Pending.FrameCap=Cycle(Caps,Pending.FrameCap,Dir);}));
 Add(StepRow(LOCTEXT("VSync","VSync"),LOCTEXT("VSyncHint","Stops tearing but adds input lag and caps FPS at your refresh rate"),
  [this]{return Pending.VSync?LOCTEXT("On","ON"):LOCTEXT("Off","OFF");},
  [this](int32){Pending.VSync=!Pending.VSync;}));
 Add(StepRow(LOCTEXT("Fps","FPS counter"),LOCTEXT("FpsHint","Frame rate and frame time under the minimap"),
  [this]{return Pending.ShowFps?LOCTEXT("On","ON"):LOCTEXT("Off","OFF");},
  [this](int32){Pending.ShowFps=!Pending.ShowFps;}));

 Add(Section(LOCTEXT("Quality","QUALITY")));
 Add(StepRow(LOCTEXT("Preset","Quality preset"),LOCTEXT("PresetHint","Sets every option below at once"),
  [this]{return FText::FromString(FString(UZSGraphics::Name(EZSGraphicsPreset(FMath::Clamp(Pending.Preset,0,4)))).ToUpper());},
  [this](int32 Dir){
   // Low..Ultra cycle; Custom is reached by changing a single option below.
   const int32 From=Pending.Preset>3?(Dir>0?-1:4):Pending.Preset;
   SetPreset((From+Dir+4)%4);
  }));
 Add(StepRow(LOCTEXT("Scale","Render scale"),LOCTEXT("ScaleHint","3D resolution before TSR upscales it. Lower is faster, 100% is sharpest"),
  [this]{
   const int32 Auto=UZSGraphics::PresetRenderScale(EZSGraphicsPreset(FMath::Clamp(Pending.Preset,0,4)));
   return Pending.RenderScale<=0?FText::FromString(FString::Printf(TEXT("AUTO  (%d%%)"),Auto)):FText::FromString(FString::Printf(TEXT("%d%%"),Pending.RenderScale));
  },
  [this](int32 Dir){Pending.RenderScale=Cycle(Scales,Pending.RenderScale,Dir);}));
 for(int32 G=0;G<8;++G){
  Add(StepRow(FText::FromString(GroupInfo[G].Label),FText::FromString(GroupInfo[G].Hint),
   [this,G]{return FText::FromString(LevelNames[FMath::Clamp(Pending.Groups[G],0,3)]);},
   [this,G](int32 Dir){SetGroup(G,(Pending.Groups[G]+Dir+4)%4);}));
 }
 Rows->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(12)];
 return SNew(SScrollBox)+SScrollBox::Slot().Padding(FMargin(0,0,14,0))[Rows];
}

TSharedRef<SWidget> SZSSettings::ControlsTab(){
 TSharedRef<SVerticalBox> Rows=SNew(SVerticalBox);
 Rows->AddSlot().AutoHeight()[Section(LOCTEXT("Mouse","MOUSE"))];
 Rows->AddSlot().AutoHeight()
 [
  SliderRow(LOCTEXT("Sens","Sensitivity"),LOCTEXT("SensHint","Look speed. 1.00 is the default; aiming down sights scales with it"),
   .1f,5.f,.01f,
   [this]{return Pending.Sensitivity;},
   [this](float V){Pending.Sensitivity=FMath::RoundToFloat(V*100.f)/100.f;},
   [this]{return FText::FromString(FString::Printf(TEXT("%.2f"),Pending.Sensitivity));})
 ];
 Rows->AddSlot().AutoHeight()
 [
  StepRow(LOCTEXT("Invert","Invert vertical look"),LOCTEXT("InvertHint","Mouse forward looks down"),
   [this]{return Pending.InvertY?LOCTEXT("On","ON"):LOCTEXT("Off","OFF");},
   [this](int32){Pending.InvertY=!Pending.InvertY;})
 ];
 return SNew(SScrollBox)+SScrollBox::Slot().Padding(FMargin(0,0,14,0))[Rows];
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
 for(const FIntPoint& R:Found) if(R.X>=1024&&R.Y>=576) Resolutions.AddUnique(R);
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
