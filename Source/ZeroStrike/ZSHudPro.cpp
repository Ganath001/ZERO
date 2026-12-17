#include "ZSHudPro.h"
#include "ZSVfxRules.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"

#include "ZSMode.h"
#include "ZSRunner.h"
#include "ZSSplit.h"
#include "ZSNet.h"
#include "ZSNetMatch.h"
#include "ZSLobby.h"
#include "ZSArena.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "ZSEcho.h"
#include "Camera/PlayerCameraManager.h"
#include "ZSSentinel.h"
#include "ZSWeapons.h"
#include "ZSLights.h"
#include "ZSStillpointLayout.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GlobalRenderResources.h"
#include "HAL/IConsoleManager.h"
#include "Rendering/SlateRenderer.h"
#include "InputCoreTypes.h"
#include "ZSMenu.h"
#include "ZSBuyMenu.h"
#include "ZSRender.h"
#include "Misc/App.h"
#include "RenderCore.h"
#include "RHI.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SBox.h"
#include "Engine/Console.h"
#include "UnrealClient.h"
#include "GameFramework/GameUserSettings.h"

// HUD size on top of the resolution scaling (1 = default). Console: zs.ui.HudScale 0.8
static TAutoConsoleVariable<float> CVarHudScale(TEXT("zs.ui.HudScale"),1.f,TEXT("HUD size, 0.6-1.4 (1 = default)."),ECVF_Default);
static int32 ReadAimCrosshair(){static auto* Var=IConsoleManager::Get().FindConsoleVariable(TEXT("zs.ui.Crosshair")); return Var->GetInt();}
static int32 ReadAimLength(){static auto* Var=IConsoleManager::Get().FindConsoleVariable(TEXT("zs.ui.CrosshairLength")); return Var->GetInt();}
static int32 ReadAimGap(){static auto* Var=IConsoleManager::Get().FindConsoleVariable(TEXT("zs.ui.CrosshairGap")); return Var->GetInt();}
static int32 ReadAimOutline(){static auto* Var=IConsoleManager::Get().FindConsoleVariable(TEXT("zs.ui.CrosshairOutline")); return Var->GetInt();}
static int32 ReadAimDynamic(){static auto* Var=IConsoleManager::Get().FindConsoleVariable(TEXT("zs.ui.CrosshairDynamic")); return Var->GetInt();}
static int32 ReadAimDot(){static auto* Var=IConsoleManager::Get().FindConsoleVariable(TEXT("zs.ui.CrosshairDot")); return Var->GetInt();}

namespace {
// Palette. Ink panels, bone text, teal for you, red for them, the game's own gold for the
// objective and power, amber for emergency lighting.
const FLinearColor Ink(.018f,.032f,.048f,.82f);
const FLinearColor InkSoft(.018f,.032f,.048f,.0f);
const FLinearColor Bone(.93f,.91f,.87f,1);
const FLinearColor Dim(.93f,.91f,.87f,.45f);
const FLinearColor Red(1,.27f,.33f,1);
const FLinearColor Teal(.2f,.95f,.78f,1);
const FLinearColor Gold(1,.76f,.26f,1);
const FLinearColor Amber(1,.62f,.12f,1);
const FLinearColor Black(0,0,0,1);

FLinearColor Alpha(FLinearColor C,float A){C.A*=FMath::Clamp(A,0.f,1.f); return C;}
FLinearColor WithA(FLinearColor C,float A){C.A=A; return C;}
float Ease(float X){X=FMath::Clamp(X,0.f,1.f); return 1-(1-X)*(1-X)*(1-X);}

// Stillpoint pixel <-> world, matching ZSArena.cpp (pixel up = +X, pixel right = +Y, 9 cm/px).
FVector2D PxToWorld(ZSStillpointLayout::FPx P){
 using namespace ZSStillpointLayout;
 return FVector2D(-(P.Y-MapCentre.Y)*PxToCm,(P.X-MapCentre.X)*PxToCm);
}
FVector2D WorldToPx(const FVector& V){
 using namespace ZSStillpointLayout;
 return FVector2D(V.Y/PxToCm+MapCentre.X,-V.X/PxToCm+MapCentre.Y);
}

// Competitive score and money (FZSEconomy), and the player's loadout and shield.
// (HasDrill is the HUD's name for "a scored Competitive match with money".)
void ReadEconomy(AZSHudPro::FView& V,const AZSMode* M,const AZSRunner* R){
 const FZSEconomy& E=M->Econ;
 V.HasDrill=M->Play==EZSPlay::Competitive;
 V.Wins=E.Wins; V.Losses=E.Losses; V.Credits=E.Credits; V.Buy=E.Buy; V.Won=E.Won;
 V.MatchDone=E.Complete(); V.Round=E.Round; V.Income=E.LastIncome; V.Pistol=E.PistolRound();
 V.Shield=R->Shield; V.Gear[0]=R->Gear[0]; V.Gear[1]=R->Gear[1]; V.Hand=R->Slot;
 V.BuyOpen=M->bBuyOpen;
}

// Fills the codex/gameplay-only parts of the view when those members exist. The
// requires-expressions are checked per instantiation, so the branches compile away on main.
template<class TMode,class TRunner>
void ReadOptional(AZSHudPro::FView& V,const TMode* M,const TRunner* R){
 if constexpr(requires{M->Zone;}) V.Zone=M->Zone;
 if constexpr(requires{R->Sensitivity; R->HipFOV; R->Motion;}){
  V.HasSettings=true; V.Sens=R->Sensitivity; V.Fov=R->HipFOV; V.Motion=R->Motion;
 }
}

// Bomb state, mapped onto the HUD's objective fields: Zone = site you can plant in (1 A, 2 B),
// Hold = plant progress (s), Link = fuse left (s), Site = where it was planted.
void ReadBomb(AZSHudPro::FView& V,const AZSMode* M){
 const FZSBomb& B=M->Bomb;
 V.Planted=B.IsPlanted();
 V.Attack=M->PlayerAttacks(); V.Carrying=M->PlayerCarries(); V.Dropped=B.State==EZSBomb::Dropped;
 V.Halftime=M->Play==EZSPlay::Competitive&&M->Econ.Halftime();
 V.YouDefuse=M->IsPlayerDefusing();
 V.CanDefuse=!V.Attack&&V.Planted&&M->Player&&FVector::Dist2D(M->Player->GetActorLocation(),M->BombLocation())<=FZSBomb::DefuseReach;
 V.Zone=V.Carrying&&M->PlantSite>=0?M->PlantSite+1:0;
 V.Hold=V.Carrying?B.Plant:0; V.Planting=V.Hold>0;  // a sentinel's plant shows nothing
 V.Link=V.Planted?B.Fuse:0;
 V.Site=B.Site>=0?B.Site+1:0;
 V.Defusing=M->IsDefusing(); V.Defuse=B.Defuse; V.HalfDefused=B.bHalf;
 V.End=uint8(M->LastEnd);
}

const TCHAR* SiteName(int32 Zone){return Zone==1?TEXT("A"):Zone==2?TEXT("B"):TEXT("");}
}

// ---------------------------------------------------------------------------------------------
// Drawing kit

void AZSHudPro::BeginPlay(){
 Super::BeginPlay();
 // Repair old saved display sizes once in standalone, preserving explicit launch overrides.
 if(GetWorld()->WorldType==EWorldType::Game && GEngine &&
    !FParse::Param(FCommandLine::Get(),TEXT("windowed")) &&
    !FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen")) &&
    !FCString::Stristr(FCommandLine::Get(),TEXT("ResX="))){
  if(UGameUserSettings* Settings=GEngine->GetGameUserSettings()){
   const FIntPoint Desktop=Settings->GetDesktopResolution();
   const FIntPoint Saved=Settings->GetScreenResolution();
   const bool Windowed=Settings->GetFullscreenMode()==EWindowMode::Windowed;
   if(Desktop.X>0 && Desktop.Y>0 && (Windowed ? (Saved.X<1024||Saved.Y<576) : Saved!=Desktop)){
    if(Windowed) Settings->SetFullscreenMode(EWindowMode::WindowedFullscreen);
    Settings->SetScreenResolution(Desktop);
    Settings->ApplyResolutionSettings(false);
    Settings->ConfirmVideoMode();
    Settings->SaveSettings();
   }
  }
 }
 // The runtime Roboto composite font (UMG's default) draws crisp at any size, unlike the
 // engine's small cached bitmap fonts. Falls back to the large engine font if missing.
 Roboto=LoadObject<UFont>(nullptr,TEXT("/Engine/EngineFonts/Roboto.Roboto"));
 if(!Roboto&&GEngine) Roboto=GEngine->GetLargeFont();
}

FSlateFontInfo AZSHudPro::Font(float Size,bool Bold) const{
 // Size is roughly the line height in pixels; Slate sizes are points at 96 dpi.
 return FSlateFontInfo(Roboto.Get(),FMath::Max(1.f,Size*.75f),Bold?FName(TEXT("Bold")):FName(TEXT("Regular")));
}

FVector2D AZSHudPro::Measure(const FString& T,const FSlateFontInfo& F) const{
 if(!FSlateApplication::IsInitialized()) return FVector2D(T.Len()*F.Size*.6f,F.Size*1.33f);
 return FVector2D(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(T,F));
}

FVector2D AZSHudPro::Text(const FString& T,float X,float Y,float Size,const FLinearColor& C,EAlign Align,bool Bold,float Shadow){
 if(T.IsEmpty()||C.A<=.001f) return FVector2D::ZeroVector;
 const FSlateFontInfo F=Font(Size,Bold);
 const FVector2D Sz=Measure(T,F);
 const float DX=Align==EAlign::Left?0:Align==EAlign::Centre?-Sz.X*.5f:-Sz.X;
 FCanvasTextItem Item(FVector2D(FMath::RoundToFloat(X+DX),FMath::RoundToFloat(Y-Sz.Y*.5f)),FText::FromString(T),F,C);
 if(Shadow>0) Item.EnableShadow(FLinearColor(0,0,0,Shadow*C.A),FVector2D(1,2));
 Canvas->DrawItem(Item);
 return Sz;
}

void AZSHudPro::Quad(FVector2D A,FVector2D B,FVector2D C,FVector2D D,FLinearColor CA,FLinearColor CB,FLinearColor CC,FLinearColor CD){
 // A B on top, D C on the bottom (clockwise).
 FCanvasUVTri T0,T1;
 T0.V0_Pos=A; T0.V1_Pos=B; T0.V2_Pos=C; T0.V0_Color=CA; T0.V1_Color=CB; T0.V2_Color=CC;
 T1.V0_Pos=A; T1.V1_Pos=C; T1.V2_Pos=D; T1.V0_Color=CA; T1.V1_Color=CC; T1.V2_Color=CD;
 FCanvasTriangleItem Item(FVector2D::ZeroVector,FVector2D::ZeroVector,FVector2D::ZeroVector,GWhiteTexture);
 Item.TriangleList.Add(T0); Item.TriangleList.Add(T1);
 Item.BlendMode=SE_BLEND_Translucent;
 Canvas->DrawItem(Item);
}

void AZSHudPro::HGrad(float X,float Y,float W,float H,FLinearColor L,FLinearColor R){
 Quad(FVector2D(X,Y),FVector2D(X+W,Y),FVector2D(X+W,Y+H),FVector2D(X,Y+H),L,R,R,L);
}

void AZSHudPro::Diamond(float X,float Y,float R,FLinearColor C){
 Quad(FVector2D(X,Y-R),FVector2D(X+R,Y),FVector2D(X,Y+R),FVector2D(X-R,Y),C,C,C,C);
}

void AZSHudPro::Ring(float X,float Y,float R0,float R1,float From,float Frac,FLinearColor C,int32 Segments){
 Frac=FMath::Clamp(Frac,0.f,1.f);
 const int32 N=FMath::Max(1,FMath::CeilToInt(Segments*Frac));
 FCanvasTriangleItem Item(FVector2D::ZeroVector,FVector2D::ZeroVector,FVector2D::ZeroVector,GWhiteTexture);
 for(int32 I=0;I<N;++I){
  const float A0=From+2*PI*Frac*I/N, A1=From+2*PI*Frac*(I+1)/N;
  const FVector2D D0(FMath::Sin(A0),-FMath::Cos(A0)), D1(FMath::Sin(A1),-FMath::Cos(A1));
  const FVector2D O(X,Y);
  FCanvasUVTri T0,T1;
  T0.V0_Pos=O+D0*R0; T0.V1_Pos=O+D0*R1; T0.V2_Pos=O+D1*R1;
  T1.V0_Pos=O+D0*R0; T1.V1_Pos=O+D1*R1; T1.V2_Pos=O+D1*R0;
  T0.V0_Color=T0.V1_Color=T0.V2_Color=C; T1.V0_Color=T1.V1_Color=T1.V2_Color=C;
  Item.TriangleList.Add(T0); Item.TriangleList.Add(T1);
 }
 Item.BlendMode=SE_BLEND_Translucent;
 Canvas->DrawItem(Item);
}

void AZSHudPro::Frame(float X,float Y,float W,float H,float T,FLinearColor C){
 DrawRect(C,X,Y,W,T); DrawRect(C,X,Y+H-T,W,T); DrawRect(C,X,Y+T,T,H-2*T); DrawRect(C,X+W-T,Y+T,T,H-2*T);
}

float AZSHudPro::KeyCap(const FString& Key,float X,float Y,float Size,bool Lit){
 // X, Y is the cap's centre. Wider caps for words like SHIFT.
 const FSlateFontInfo F=Font(Size*.58f);
 const float W=FMath::Max(Size,(float)Measure(Key,F).X+Size*.6f);
 Panel(X-W/2,Y-Size/2,W,Size,Size*.2f,Alpha(FLinearColor(.06f,.07f,.08f,1),Lit?.92f:.6f),Alpha(Bone,Lit?.5f:.2f),.08f);
 Text(Key,X,Y-Size*.02f,Size*.58f,Lit?Bone:Dim,EAlign::Centre,true,0);
 return W;
}

void AZSHudPro::Line(float X0,float Y0,float X1,float Y1,float T,FLinearColor C,bool Outline){
 if(Outline) DrawLine(X0,Y0,X1,Y1,FLinearColor(0,0,0,.55f*C.A),T+2);
 DrawLine(X0,Y0,X1,Y1,C,T);
}

// Glass kit. Every panel is a rounded (or chamfered) shape filled with a soft vertical gradient,
// a faint highlight across its top and a thin edge that is brightest along the top. Radii are
// per corner, clockwise from top-left; a negative radius cuts that corner at 45 degrees instead.
void AZSHudPro::Shape(TArray<FVector2D>& Out,float X,float Y,float W,float H,FRadii R) const{
 constexpr int32 Segs=6;
 Out.Reset();
 const float Max=FMath::Max(0.f,FMath::Min(W,H)*.5f);
 const float Rs[4]={R.TL,R.TR,R.BR,R.BL};
 const FVector2D Corner[4]={FVector2D(X,Y),FVector2D(X+W,Y),FVector2D(X+W,Y+H),FVector2D(X,Y+H)};
 const FVector2D In[4]={FVector2D(1,1),FVector2D(-1,1),FVector2D(-1,-1),FVector2D(1,-1)};
 for(int32 C=0;C<4;++C){
  const float Rad=FMath::Min(FMath::Abs(Rs[C]),Max);
  if(Rs[C]<0){
   // Chamfer: one point on the edge coming in, one on the edge going out.
   const FVector2D V(0,In[C].Y*Rad), Hz(In[C].X*Rad,0);
   Out.Add(Corner[C]+(C%2==0?V:Hz));
   Out.Add(Corner[C]+(C%2==0?Hz:V));
  }else{
   const FVector2D Centre=Corner[C]+In[C]*Rad;
   const float A0=PI+C*HALF_PI;  // TL starts pointing left; each corner turns a quarter further
   for(int32 I=0;I<=Segs;++I){
    const float A=A0+HALF_PI*I/Segs;
    Out.Add(Centre+FVector2D(FMath::Cos(A),FMath::Sin(A))*Rad);
   }
  }
 }
}

void AZSHudPro::FillShape(const TArray<FVector2D>& P,float Y,float H,FLinearColor Top,FLinearColor Bottom,float Shine){
 if(P.Num()<3||(Top.A<=.001f&&Bottom.A<=.001f&&Shine<=0)) return;
 FVector2D Mid(0,0); for(const FVector2D& Q:P) Mid+=Q; Mid/=P.Num();
 auto Col=[&](const FVector2D& Q){
  const float T=FMath::Clamp(float(Q.Y-Y)/FMath::Max(H,1.f),0.f,1.f);
  FLinearColor K=FMath::Lerp(Top,Bottom,T);
  // The highlight: the top third leans toward white.
  const float Sh=Shine*FMath::Clamp(1-T*2.6f,0.f,1.f);
  K.R=FMath::Lerp(K.R,1.f,Sh); K.G=FMath::Lerp(K.G,1.f,Sh); K.B=FMath::Lerp(K.B,1.f,Sh);
  K.A=FMath::Min(1.f,K.A+Sh*.35f*Top.A);
  return K;
 };
 const FLinearColor MidC=Col(Mid);
 FCanvasTriangleItem Item(FVector2D::ZeroVector,FVector2D::ZeroVector,FVector2D::ZeroVector,GWhiteTexture);
 for(int32 I=0;I<P.Num();++I){
  const FVector2D& A=P[I]; const FVector2D& B=P[(I+1)%P.Num()];
  if(FVector2D::DistSquared(A,B)<.0001f) continue;
  FCanvasUVTri T; T.V0_Pos=Mid; T.V1_Pos=A; T.V2_Pos=B; T.V0_Color=MidC; T.V1_Color=Col(A); T.V2_Color=Col(B);
  Item.TriangleList.Add(T);
 }
 Item.BlendMode=SE_BLEND_Translucent;
 Canvas->DrawItem(Item);
}

void AZSHudPro::StrokeShape(const TArray<FVector2D>& Outer,const TArray<FVector2D>& Inner,float Y,float H,FLinearColor C,float BottomFade){
 if(C.A<=.001f||Outer.Num()!=Inner.Num()||Outer.Num()<3) return;
 auto Col=[&](const FVector2D& Q){return Alpha(C,FMath::Lerp(1.f,BottomFade,FMath::Clamp(float(Q.Y-Y)/FMath::Max(H,1.f),0.f,1.f)));};
 FCanvasTriangleItem Item(FVector2D::ZeroVector,FVector2D::ZeroVector,FVector2D::ZeroVector,GWhiteTexture);
 for(int32 I=0;I<Outer.Num();++I){
  const int32 J=(I+1)%Outer.Num();
  const FLinearColor CI=Col(Outer[I]), CJ=Col(Outer[J]);
  FCanvasUVTri T0,T1;
  T0.V0_Pos=Outer[I]; T0.V1_Pos=Outer[J]; T0.V2_Pos=Inner[J]; T0.V0_Color=CI; T0.V1_Color=CJ; T0.V2_Color=CJ;
  T1.V0_Pos=Outer[I]; T1.V1_Pos=Inner[J]; T1.V2_Pos=Inner[I]; T1.V0_Color=CI; T1.V1_Color=CJ; T1.V2_Color=CI;
  Item.TriangleList.Add(T0); Item.TriangleList.Add(T1);
 }
 Item.BlendMode=SE_BLEND_Translucent;
 Canvas->DrawItem(Item);
}

void AZSHudPro::Panel(float X,float Y,float W,float H,FRadii R,FLinearColor Fill,FLinearColor Edge,float Shine){
 if(W<=0||H<=0) return;
 TArray<FVector2D> Outer,Inner;
 Shape(Outer,X,Y,W,H,R);
 // Bottom of the gradient: the same tint, a little darker and denser.
 const FLinearColor Bottom(Fill.R*.55f,Fill.G*.55f,Fill.B*.55f,FMath::Min(1.f,Fill.A*1.08f));
 FillShape(Outer,Y,H,Fill,Bottom,Shine);
 if(Edge.A>.001f){
  const float T=FMath::Max(1.f,Px);
  auto In=[T](float V){return V<0?FMath::Min(V+T*.4f,0.f):FMath::Max(V-T,0.f);};
  Shape(Inner,X+T,Y+T,W-2*T,H-2*T,FRadii{In(R.TL),In(R.TR),In(R.BR),In(R.BL)});
  StrokeShape(Outer,Inner,Y,H,Edge,.4f);
 }
}

void AZSHudPro::Panel(float X,float Y,float W,float H,float R,FLinearColor Fill,FLinearColor Edge,float Shine){
 Panel(X,Y,W,H,FRadii{R,R,R,R},Fill,Edge,Shine);
}

void AZSHudPro::Pill(float X,float Y,float W,float H,FLinearColor Fill,FLinearColor Edge,float Shine){
 Panel(X,Y,W,H,H*.5f,Fill,Edge,Shine);
}

void AZSHudPro::PillBar(float X,float Y,float W,float H,float Frac,FLinearColor Back,FLinearColor Front){
 Pill(X,Y,W,H,Back,FLinearColor(0,0,0,0),0);
 const float F=W*FMath::Clamp(Frac,0.f,1.f);
 if(F>.5f){
  TArray<FVector2D> P; Shape(P,X,Y,F,H,FRadii{H*.5f,H*.5f,H*.5f,H*.5f});
  FillShape(P,Y,H,Front,FLinearColor(Front.R*.8f,Front.G*.8f,Front.B*.8f,Front.A),.25f);
 }
}

void AZSHudPro::Poly(const TArray<FVector2D>& P,FLinearColor C){
 // Star-shaped polygons (seen whole from their average point): a fan from the middle.
 if(P.Num()<3||C.A<=.001f) return;
 FVector2D Mid(0,0); for(const FVector2D& Q:P) Mid+=Q; Mid/=P.Num();
 FCanvasTriangleItem Item(FVector2D::ZeroVector,FVector2D::ZeroVector,FVector2D::ZeroVector,GWhiteTexture);
 for(int32 I=0;I<P.Num();++I){
  FCanvasUVTri T; T.V0_Pos=Mid; T.V1_Pos=P[I]; T.V2_Pos=P[(I+1)%P.Num()]; T.V0_Color=T.V1_Color=T.V2_Color=C;
  Item.TriangleList.Add(T);
 }
 Item.BlendMode=SE_BLEND_Translucent;
 Canvas->DrawItem(Item);
}

void AZSHudPro::GunGlyph(int32 Id,float X,float Y,float W,float H,FLinearColor C){
 // Side view from the gun's placeholder shape (ZSWeapons::Shape), muzzle to the right,
 // fitted and centred in the box. Dark parts are dimmer so the silhouette keeps some detail.
 if(Id<0||Id>=ZSWeapons::Count||C.A<=.001f) return;
 const TArrayView<const FZSGunPart> Parts=ZSWeapons::Shape(Id);
 FVector2D Lo(1e9,1e9),Hi(-1e9,-1e9);
 auto Corners=[](const FZSGunPart& P,FVector2D Out[4]){
  const float R=FMath::DegreesToRadians(P.Pitch);
  const FVector2D D(FMath::Cos(R),FMath::Sin(R)), N(-FMath::Sin(R),FMath::Cos(R)), Ctr(P.X,P.Z);
  Out[0]=Ctr-D*(P.L/2)+N*(P.H/2); Out[1]=Ctr+D*(P.L/2)+N*(P.H/2); Out[2]=Ctr+D*(P.L/2)-N*(P.H/2); Out[3]=Ctr-D*(P.L/2)-N*(P.H/2);
 };
 for(const FZSGunPart& P:Parts){
  FVector2D Q[4]; Corners(P,Q);
  for(const FVector2D& V:Q){Lo.X=FMath::Min(Lo.X,V.X); Lo.Y=FMath::Min(Lo.Y,V.Y); Hi.X=FMath::Max(Hi.X,V.X); Hi.Y=FMath::Max(Hi.Y,V.Y);}
 }
 const float K=FMath::Min(W/FMath::Max(Hi.X-Lo.X,1.),H/FMath::Max(Hi.Y-Lo.Y,1.));
 const FVector2D Off(X+(W-(Hi.X-Lo.X)*K)/2,Y+(H-(Hi.Y-Lo.Y)*K)/2);
 auto ToScreen=[&](const FVector2D& V){return FVector2D(Off.X+(V.X-Lo.X)*K,Off.Y+(Hi.Y-V.Y)*K);};
 for(int32 Pass=0;Pass<2;++Pass) for(const FZSGunPart& P:Parts){
  if((P.Tone==1)!=(Pass==0)) continue;  // dark parts first, body and accents on top
  FVector2D Q[4]; Corners(P,Q);
  const FLinearColor PC=P.Tone==1?Alpha(C,.62f):C;
  Quad(ToScreen(Q[0]),ToScreen(Q[1]),ToScreen(Q[2]),ToScreen(Q[3]),PC,PC,PC,PC);
 }
}

void AZSHudPro::TeamMark(float X,float Y,float R,float T,FLinearColor C){
 // Zero Strike's badge: a downward shield-triangle with a chevron inside.
 const FVector2D A(X-R,Y-R*.62f),B(X+R,Y-R*.62f),D(X,Y+R);
 Line(A.X,A.Y,B.X,B.Y,T,C,false); Line(B.X,B.Y,D.X,D.Y,T,C,false); Line(D.X,D.Y,A.X,A.Y,T,C,false);
 Line(X-R*.5f,Y-R*.3f,X,Y+R*.42f,T,C,false); Line(X,Y+R*.42f,X+R*.5f,Y-R*.3f,T,C,false);
}

void AZSHudPro::Crest(float X,float Y,float R,FLinearColor Fill,FLinearColor Edge){
 // Shield crest, pointed at the bottom.
 auto Pts=[&](float Rad){
  return TArray<FVector2D>{FVector2D(X,Y-Rad),FVector2D(X+Rad*.85f,Y-Rad*.66f),FVector2D(X+Rad*.82f,Y+Rad*.1f),
   FVector2D(X+Rad*.45f,Y+Rad*.68f),FVector2D(X,Y+Rad),FVector2D(X-Rad*.45f,Y+Rad*.68f),FVector2D(X-Rad*.82f,Y+Rad*.1f),FVector2D(X-Rad*.85f,Y-Rad*.66f)};
 };
 Poly(Pts(R),Edge);
 Poly(Pts(R-FMath::Max(1.5f,1.5f*Px)),Fill);
}

// ---------------------------------------------------------------------------------------------
// Frame

void AZSHudPro::DrawHUD(){
 Super::DrawHUD();
 if(!Canvas||!Roboto) return;
 auto* A=Cast<AZSRunner>(GetOwningPawn());
 auto* M=GetWorld()?AZSMode::Find(this):nullptr;
 if(!A||!M) return;
 if(uint8(M->Play)==3 && !M->bMenuOpen && PlayerOwner &&
    (PlayerOwner->IsInputKeyDown(EKeys::F8)||FParse::Param(FCommandLine::Get(),TEXT("ZSShowArt")))){
  if(!RosterArt) RosterArt=UKismetRenderingLibrary::ImportFileAsTexture2D(this,FPaths::ProjectContentDir()/TEXT("RosterArt/Lineup.png"));
  if(RosterArt){
   float W=Canvas->ClipX,H=Canvas->ClipY;
   float Fit=FMath::Min(W/RosterArt->GetSizeX(),H/RosterArt->GetSizeY());
   float IW=Fit*RosterArt->GetSizeX(),IH=Fit*RosterArt->GetSizeY();
   DrawRect(FLinearColor::Black,0,0,W,H);
   DrawTexture(RosterArt,(W-IW)/2,(H-IH)/2,IW,IH,0,0,1,1);
   return;
  }
 }

 FView V;
 V.W=Canvas->ClipX; V.H=Canvas->ClipY; V.CX=V.W/2; V.CY=V.H/2;
 V.S=FMath::Clamp(FMath::Min(V.W/1920.f,V.H/1080.f)*.82f*FMath::Clamp(CVarHudScale.GetValueOnGameThread(),.6f,1.4f),.3f,4.f);
 V.Dt=FMath::Min(GetWorld()->GetDeltaSeconds(),.1f); V.T=GetWorld()->GetTimeSeconds();
 V.Warmup=M->Warmup; V.Live=M->IsRoundLive(); V.Result=M->IsShowingResult();
 V.Clock=M->Clock; V.Left=M->Left; V.Total=M->Sentinels.Num(); V.RP=M->RP;
 V.Attempts=M->Attempts; V.Contacts=M->Contacts;
 V.HP=A->HP; V.Slot=FMath::Clamp(A->Weapon(),0,ZSWeapons::Count-1);  // weapon id in hand
 V.Mag=A->Rounds[FMath::Clamp(A->Slot,0,1)]; V.Capacity=FMath::Max(1,ZSWeapons::List[V.Slot].Capacity);
 V.Smokes=A->Smokes; V.Flashes=A->Flashes; V.UtilityWait=A->UtilityWait; V.FreeUtility=M->Play!=EZSPlay::Competitive;
 V.Loading=A->Loading; V.DashWait=A->DashWait; V.Cool=A->Cool; V.HitFlash=A->HitFlash; V.bHitHead=A->bHitHead; V.bHitKill=A->bHitKill; V.HurtFlash=A->HurtFlash;
 V.Speed=A->GetVelocity().Size2D(); V.Spread=A->Spread; V.Loc=A->GetActorLocation();
 if(APlayerController* PC=GetOwningPlayerController()) V.Yaw=PC->GetControlRotation().Yaw;
 ReadEconomy(V,M,A);
 ReadOptional(V,M,A);
 ReadBomb(V,M);
 V.MenuOpen=M->bMenuOpen; V.Play=uint8(M->Play); V.ModeAge=M->ModeAge; V.MenuAge=M->MenuAge; V.RangeKills=M->RangeKills;

 Px=V.S;
 Track(V,M,A);
 SplitOf=A->Split.Get();
 SyncMenu(M);
 SyncBuy(M);
 SyncLobby(M);
 SyncViewportInput();
 if(V.MenuOpen) return;  // the Slate menu covers the screen
 // Keep the standings above the combat HUD without changing input or pausing.
 if(M->Play==EZSPlay::Competitive&&!M->bBuyOpen&&PlayerOwner&&PlayerOwner->IsInputKeyDown(EKeys::Tab)){
  const float Unit=FMath::Min(V.W/1380.f,V.H/810.f);
  const float X0=V.CX-620*Unit,Y0=V.CY-315*Unit;
  auto Box=[&](float X,float Y,float W,float H,FLinearColor TableTint){DrawRect(TableTint,X0+X*Unit,Y0+Y*Unit,W*Unit,H*Unit);};
  const FLinearColor Mint(.17f,.95f,.82f),Rose(1.f,.36f,.34f),Pale(.67f,.79f,.86f);
  auto Label=[&](const FString& T0,float X,float Y,float Height,FLinearColor TableTint,EAlign Align){
   Text(T0,X0+X*Unit,Y0+Y*Unit,Height*Unit,TableTint,Align);
  };
  Box(0,0,1240,630,FLinearColor(.007f,.014f,.025f,.96f));
  Box(0,0,1240,4,Mint);
  Label(TEXT("ROUND IMPACT"),30,46,36,Bone,EAlign::Left);
  Label(TEXT("COMPETITIVE   /   MATCH TOTALS"),1208,46,22,Pale,EAlign::Right);
  const TCHAR* Head[]={TEXT("K"),TEXT("A"),TEXT("D"),TEXT("FIRST K"),TEXT("FIRST D"),TEXT("UTIL"),TEXT("PLANT"),TEXT("DEFUSE"),TEXT("SCORE")};
  Label(TEXT("OPERATOR"),30,101,21,Pale,EAlign::Left);
  auto Col=[](int J){return 340.f+J*99.f;};
  for(int J=0;J<9;++J)Label(Head[J],Col(J),101,20,Pale,EAlign::Centre);
  TArray<int32> Order;
  for(int I=0;I<FZSImpact::Seats;++I)Order.Add(I);
  const FZSImpact& Table=M->Impact;
  Order.StableSort([&](int L,int R){return Table.Rows[L].Score>Table.Rows[R].Score;});
  for(int Rank=0;Rank<Order.Num();++Rank){
   const int Id=Order[Rank];
   const auto& Row=Table.Rows[Id];
   const float Y0Row=129.f+Rank*38.f;
   const FLinearColor TableTint=FZSImpact::Friendly(Id)?Mint:Rose;
   Box(18,Y0Row,1204,35,Alpha(TableTint,Id==0?.16f:.055f));
   Box(18,Y0Row,4,35,TableTint);
   FString Who=Id==0?TEXT("YOU"):Id>=6?FString::Printf(TEXT("ALLY %02d"),Id-5):Id==1?TEXT("VEIL"):FString::Printf(TEXT("SENTINEL %02d"),Id);
   Label(Who,36,Y0Row+17,25,TableTint,EAlign::Left);
   const int Stats[]={Row.Kills,Row.Assists,Row.Deaths,Row.FirstKills,Row.FirstDeaths,Row.Utility,Row.Plants,Row.Defuses,Row.Score};
   for(int J=0;J<9;++J)Label(FString::FromInt(Stats[J]),Col(J),Y0Row+17,J==8?31:25,J==8?TableTint:Bone,EAlign::Centre);
  }
  Label(TEXT("Kill +100    Assist +50    Death -30    First kill +25    First death -15    Utility +5 (3 max)    Plant / defuse +40"),30,540,21,Pale,EAlign::Left);
  Label(TEXT("Win +20    Loss -5    Last-alive kills only score on a round win."),30,589,23,Bone,EAlign::Left);
  Label(FString::Printf(TEXT("YOU   +%d PENDING"),Table.Rows[0].Pending),1206,589,22,Mint,EAlign::Right);
  return;
 }
 DrawVignettes(V);
 DrawSplitScreen(V,A);
 DrawSplitWorld(V,A);
 DrawAllies(V,M);
 DrawMinimap(V,M);
 if(V.Play==uint8(EZSPlay::Online)) DrawOnline(V); else DrawTopStrip(V);
 DrawKillFeed(V);
 DrawVitals(V);
 DrawAbilities(V);
 DrawWeapon(V);
 DrawPrompts(V);
 DrawCards(V);
 DrawCrosshair(V);
 DrawBanners(V);
 DrawFps(V);
}

// FPS counter (settings page, GRAPHICS > FPS counter): under the minimap, averaged over half a
// second so it's readable. Uses the real frame time, not the clamped HUD one.
void AZSHudPro::DrawFps(const FView& V){
 const UZSGraphics* G=GetGameInstance()?GetGameInstance()->GetSubsystem<UZSGraphics>():nullptr;
 if(!G||!G->GetShowFps()) return;
 FpsTime+=FApp::GetDeltaTime(); ++FpsFrames;
 // Where the frame goes, the same numbers as "stat unit": game thread (gameplay, bots, HUD),
 // render thread (draw calls) and GPU. The slowest of the three sets the frame rate.
 GameMsSum+=FPlatformTime::ToMilliseconds(GGameThreadTime);
 DrawMsSum+=FPlatformTime::ToMilliseconds(GRenderThreadTime);
 GpuMsSum+=FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
 if(FpsTime>=.5f){
  FpsShown=FpsFrames/FpsTime; MsShown=1000.f*FpsTime/FpsFrames;
  GameMs=GameMsSum/FpsFrames; DrawMs=DrawMsSum/FpsFrames; GpuMs=GpuMsSum/FpsFrames;
  FpsTime=0; FpsFrames=0; GameMsSum=DrawMsSum=GpuMsSum=0;
 }
 const FLinearColor C=FpsShown>=110?Teal:FpsShown>=55?Bone:Red;
 const float X=40*V.S, Y=368*V.S;
 Text(FString::Printf(TEXT("%d FPS   %.1f MS"),FMath::RoundToInt(FpsShown),MsShown),X,Y,13*V.S,C,EAlign::Left,true);
 // Second line: the three timings, the one holding the frame rate back in amber.
 const float Worst=FMath::Max3(GameMs,DrawMs,GpuMs);
 auto Part=[&](const TCHAR* Label,float Ms,float At){
  const bool Limit=Ms>0&&Ms>=Worst&&MsShown>7.f;  // only worth flagging below ~140 fps
  return float(At+Text(FString::Printf(TEXT("%s %.1f"),Label,Ms),At,Y+17*V.S,11*V.S,Limit?Amber:Alpha(Bone,.7f),EAlign::Left,true).X+12*V.S);
 };
 float At=X;
 At=Part(TEXT("CPU"),GameMs,At);
 At=Part(TEXT("DRAW"),DrawMs,At);
 if(GpuMs>0) Part(TEXT("GPU"),GpuMs,At);
}

void AZSHudPro::Track(FView& V,const AZSMode* M,const AZSRunner* A){
 // Health: the bar snaps down quickly and a pale "damage chip" drains after it.
 if(V.HP>=TrailHP) TrailHP=V.HP;
 else if(V.HP>=PrevHP) TrailHP=FMath::FInterpConstantTo(TrailHP,(float)V.HP,V.Dt,60.f);
 ShownHP=FMath::FInterpTo(ShownHP,(float)V.HP,V.Dt,18.f);
 if(V.HP>ShownHP) ShownHP=V.HP;
 PrevHP=V.HP;

 KillPulse=FMath::Max(0.f,KillPulse-V.Dt*1.1f);
 StreakTimer=FMath::Max(0.f,StreakTimer-V.Dt);
 if(StreakTimer<=0&&KillPulse<=0) Streak=0;

 // Round start and result edges.
 // (Only a fresh round counts: closing the menu mid-round also makes the round live again.)
 if(V.Live&&!PrevLive&&V.Clock>=AZSMode::RoundSeconds-.5f){RoundAge=0; RoundKills=0; ++RoundNumber;}
 if(V.Result&&!PrevResult){
  ResultAge=0; ResultKills=RoundKills;
  LastWon=V.HasDrill?V.Won:(V.Left==0&&V.HP>0);
 }
 if((V.Warmup&&!V.HasDrill)||V.Play!=1) RoundNumber=0;
 PrevLive=V.Live; PrevResult=V.Result;
 RoundAge+=V.Dt; ResultAge+=V.Dt;

 // Kills: a sentinel that went down since last frame.
 const int32 N=M->Sentinels.Num();
 if(WasDown.Num()!=N){
  WasDown.SetNum(N); Spotted.SetNumZeroed(N);
  for(int32 I=0;I<N;++I) WasDown[I]=M->Sentinels[I]&&M->Sentinels[I]->IsDown();
 }
 const FVector Eye=A->EyeLocation();
 FCollisionQueryParams Q(SCENE_QUERY_STAT(ZSHudSpot),false,A);
 for(int32 I=0;I<N;++I){
  const AZSSentinel* S=M->Sentinels[I];
  if(!S) continue;
  const bool Down=S->IsDown();
  if(Down&&!WasDown[I]&&V.Play!=2&&S->ActorHasTag(FName(TEXT("ZS.LocalElimination")))){  // Free Roam hides the bots, which isn't a kill
   FFeed F; F.Victim=V.Play==3?FString::Printf(TEXT("TARGET %02d"),I+1):FString::Printf(TEXT("SENTINEL %02d"),I+1); F.Weapon=ZSWeapons::List[V.Slot].Name; F.WeaponId=V.Slot;
   Feed.Insert(F,0); if(Feed.Num()>5) Feed.SetNum(5);
   Streak=StreakTimer>0?Streak+1:1; StreakTimer=4; KillPulse=1; ++RoundKills;
  }
  WasDown[I]=Down;
  // Minimap: a sentinel shows while the player has line of sight to it, and fades after.
  bool Seen=false;
  if(!Down){
   const FVector At=S->GetActorLocation();
   if(FVector::DistSquared(Eye,At)<FMath::Square(6000.f)){
    FCollisionQueryParams QS=Q; QS.AddIgnoredActor(S);
    Seen=!GetWorld()->LineTraceTestByChannel(Eye,At,ECC_Visibility,QS);
   }
  }
  Spotted[I]=Seen?1.5f:FMath::Max(0.f,Spotted[I]-V.Dt);
  if(Down) Spotted[I]=0;
 }
 for(FFeed& F:Feed) F.Age+=V.Dt;
 Feed.RemoveAll([](const FFeed& F){return F.Age>6;});

 // Nearest breaker panel in reach (same 2 m as AZSLightRig::UseDistance, plus a little).
 NearBreaker=-1; float Best=FMath::Square(AZSLightRig::UseDistance+60);
 for(int32 I=0;I<(int32)UE_ARRAY_COUNT(ZSStillpointLayout::Breakers);++I){
  const FVector2D P=PxToWorld(ZSStillpointLayout::Breakers[I].At);
  const float D=FVector2D::DistSquared(P,FVector2D(V.Loc));
  if(D<Best){Best=D; NearBreaker=I;}
 }
 bDark=AZSLightRig::IsDarkAt(GetWorld(),V.Loc);
}

// ---------------------------------------------------------------------------------------------
// Screen edges: damage, low health, blackout

void AZSHudPro::DrawVignettes(const FView& V){
 const float W=V.W,H=V.H;
 auto Edges=[&](FLinearColor C,float Depth){
  const FLinearColor Z=Alpha(C,0);
  HGrad(0,0,W*Depth,H,C,Z);
  HGrad(W*(1-Depth),0,W*Depth,H,Z,C);
  Quad(FVector2D(0,0),FVector2D(W,0),FVector2D(W,H*Depth),FVector2D(0,H*Depth),C,C,Z,Z);
  Quad(FVector2D(0,H*(1-Depth)),FVector2D(W,H*(1-Depth)),FVector2D(W,H),FVector2D(0,H),Z,Z,C,C);
 };
 if(bDark) Edges(FLinearColor(0,0,0,.55f),.22f);
 if(V.HurtFlash>0) Edges(Alpha(Red,.4f*V.HurtFlash/.2f),.14f);
 if(V.HP>0&&V.HP<35){
  const float Beat=FMath::Pow(FMath::Abs(FMath::Sin(V.T*3.2f)),6.f);
  Edges(Alpha(Red,.1f+.18f*Beat),.12f);
 }
}

// ---------------------------------------------------------------------------------------------
// Top: your side's score pill (teal), the round clock, their side's score pill (red)

void AZSHudPro::DrawTopStrip(const FView& V){
 const float S=V.S,X=V.CX,Y=26*S,WingW=324*S,H=82*S,ClockW=180*S,Gap=12*S,BoxW=104*S;
 const FLinearColor TealInk(.02f,.13f,.12f,.86f), TealBox(.05f,.42f,.36f,.92f);
 const FLinearColor RedInk(.15f,.03f,.04f,.86f), RedBox(.48f,.07f,.1f,.92f);

 // One wing: an angled outer end, the score box on the inner end, a label and the badge.
 auto Wing=[&](bool Left,const FString& Label,const FString& Value,FLinearColor Accent,FLinearColor InkC,FLinearColor BoxC){
  const float WX=Left?X-ClockW/2-Gap-WingW:X+ClockW/2+Gap;
  const float Cut=-28*S, R=12*S;
  Panel(WX,Y,WingW,H,Left?FRadii{Cut,R,R,Cut}:FRadii{R,Cut,Cut,R},InkC,Alpha(Accent,.55f),.06f);
  const float BX=Left?WX+WingW-BoxW:WX;
  Panel(BX,Y,BoxW,H,Left?FRadii{0,R,R,0}:FRadii{R,0,0,R},BoxC,FLinearColor(0,0,0,0),.12f);
  DrawRect(Alpha(Accent,.9f),Left?BX:BX+BoxW-2*S,Y+8*S,2*S,H-16*S);
  const float Num=Value.Len()<=2?60*S:Value.Len()==3?44*S:34*S;
  Text(Value,BX+BoxW/2,Y+H*.5f,Num,Bone,EAlign::Centre);
  const float LX=Left?BX-62*S:BX+BoxW+62*S;
  Text(Label,LX,Y+H*.5f,Label.Len()>4?24*S:34*S,Accent,EAlign::Centre);
  TeamMark(Left?LX-74*S:LX+74*S,Y+H*.5f,17*S,3*S,Accent);
 };

 const bool Comp=V.Play==1&&V.HasDrill;
 if(V.Play==3){
  Wing(true,TEXT("ELIMS"),FString::FromInt(V.RangeKills),Teal,TealInk,TealBox);
  Wing(false,TEXT("ACC"),FString::Printf(TEXT("%d%%"),100*V.Contacts/FMath::Max(V.Attempts,1)),Gold,FLinearColor(.14f,.08f,.02f,.86f),FLinearColor(.45f,.27f,.04f,.92f));
 }else if(V.Play==2){
  Wing(true,TEXT("YOU"),V.HP>0?TEXT("+"):TEXT("-"),Teal,TealInk,TealBox);
  Wing(false,V.Left>0?TEXT("VEIL"):TEXT("RESPAWN"),FString::FromInt(V.Left),Red,RedInk,RedBox);
 }else if(Comp){
  Wing(true,V.Attack?TEXT("ATK"):TEXT("DEF"),FString::FromInt(V.Wins),Teal,TealInk,TealBox);
  Wing(false,V.Attack?TEXT("DEF"):TEXT("ATK"),FString::FromInt(V.Losses),Red,RedInk,RedBox);
 }else{
  Wing(true,TEXT("RP"),FString::FromInt(V.RP),Teal,TealInk,TealBox);
  Wing(false,TEXT("LEFT"),FString::FromInt(V.Left),Red,RedInk,RedBox);
 }

 // Enemies still up: small pips under their wing; hollow with a slash once down.
 if(V.Play==1){
  const float PY=Y+H+16*S, PX0=X+ClockW/2+Gap+WingW/2-(V.Total-1)*12*S;
  for(int32 I=0;I<V.Total;++I){
   const float PX=PX0+I*24*S;
   const bool Up=I<WasDown.Num()?!WasDown[I]:true;
   Diamond(PX,PY,8*S,Alpha(Ink,.9f));
   if(Up) Diamond(PX,PY,6*S,Red);
   else{Diamond(PX,PY,6*S,Alpha(Red,.15f)); Line(PX-5*S,PY+5*S,PX+5*S,PY-5*S,1.5f*S,Alpha(Bone,.6f),false);}
  }
 }

 // Clock.
 const float CX0=X-ClockW/2;
 FString Big,Small; FLinearColor BigC=Bone,Accent=Alpha(Bone,.25f),SmallC=Alpha(Bone,.8f);
 if(V.Play==2){Big=TEXT("ROAM"); Small=TEXT("ESC  MENU"); SmallC=Teal;}
 else if(V.Play==3){Big=TEXT("RANGE"); Small=TEXT("ESC  MENU"); SmallC=Gold;}
 else if(V.Warmup){Big=TEXT("WARM UP"); Small=V.MatchDone?(V.Wins>V.Losses?TEXT("MATCH WON"):TEXT("MATCH LOST")):TEXT("PRACTICE");}
 else if(V.Buy>0){Big=FString::Printf(TEXT("0:%02d"),FMath::CeilToInt(V.Buy)); Small=TEXT("BUY PHASE"); BigC=Gold; SmallC=Gold; Accent=Alpha(Gold,.6f);}
 else if(V.Planted&&!V.Result){
  // The fuse replaces the round clock; it pulses faster as it runs down.
  Big=V.Link>=10?FString::Printf(TEXT("%d"),FMath::CeilToInt(V.Link)):FString::Printf(TEXT("%.1f"),V.Link);
  Small=FString::Printf(TEXT("BOMB  SITE %s"),SiteName(V.Site));
  const float P=.5f+.5f*FMath::Cos(V.T*(V.Link<10?14:6)); BigC=FMath::Lerp(Red,Bone,P*.3f); SmallC=Red; Accent=Alpha(Red,.7f);
 }
 else if(V.Result){Big=TEXT("--:--"); Small=TEXT("ROUND OVER");}
 else{
  const int32 C=FMath::CeilToInt(V.Clock);
  Big=FString::Printf(TEXT("%d:%02d"),C/60,C%60);
  Small=RoundNumber>0||V.HasDrill?FString::Printf(TEXT("ROUND %d"),V.HasDrill?V.Wins+V.Losses+1:RoundNumber):TEXT("ROUND");
  if(V.Clock<=10){const float P=.5f+.5f*FMath::Cos(V.T*8); BigC=FMath::Lerp(Red,Bone,P*.35f); Accent=Alpha(Red,.7f);}
 }
 Panel(CX0,Y,ClockW,H,22*S,FLinearColor(.045f,.05f,.06f,.9f),Accent,.08f);
 const bool Word=V.Warmup||V.Play==2||V.Play==3;
 Text(Big,X,Y+H*.4f,Word?30*S:48*S,BigC,EAlign::Centre);
 Text(Small,X,Y+H*.78f,15*S,SmallC,EAlign::Centre);
 if(V.Planted&&!V.Result) PillBar(CX0+24*S,Y+H-7*S,ClockW-48*S,3*S,V.Link/FZSBomb::FuseSeconds,Alpha(Ink,.8f),Red);

 // You: a diamond under the clock, filled by your health.
 const float YY=Y+H+26*S;
 if(V.Play==1||V.Play==2){
  Diamond(X,YY,11*S,Alpha(Bone,.75f)); Diamond(X,YY,9*S,Alpha(Ink,.95f));
  Diamond(X,YY,6*S*FMath::Sqrt(FMath::Clamp(ShownHP/100.f,0.f,1.f)),V.HP>0?Bone:Alpha(Dim,.3f));
  Text(TEXT("YOU"),X,YY+26*S,15*S,Alpha(Bone,.85f),EAlign::Centre);
 }

 // Objective line under the strip during a live round.
 const float GY=Y+H+(V.Play==1?82:24)*S;
 if(V.Live&&!V.Planted){
  const FString Goal=!V.HasDrill?FString(TEXT("ELIMINATE ALL SENTINELS"))
   :!V.Attack?FString(TEXT("DEFEND A AND B   -   STOP THE PLANT OR ELIMINATE THEM"))
   :V.Carrying?FString(TEXT("YOU HAVE THE BOMB   -   PLANT ON A / B   (G DROP)"))
   :V.Dropped?FString(TEXT("BOMB DROPPED   -   WALK OVER IT TO PICK IT UP"))
   :FString(TEXT("PLANT THE BOMB ON A / B   OR   ELIMINATE ALL SENTINELS"));
  Text(Goal,X,GY,13*S,Alpha(V.Dropped&&V.Attack?Amber:Bone,.6f),EAlign::Centre);
 }else if(V.Live&&V.Planted){
  const float P=.6f+.4f*FMath::Sin(V.T*10);
  const FString Goal=!V.Attack
   ?(V.YouDefuse?FString::Printf(TEXT("DEFUSING   %.1f / %.0f"),V.Defuse,FZSBomb::DefuseSeconds)
     :FString::Printf(TEXT("BOMB PLANTED ON %s   -   DEFUSE IT"),SiteName(V.Site)))
   :V.Defusing?FString::Printf(TEXT("DEFUSING   -   STOP THEM   %.1f / %.0f"),V.Defuse,FZSBomb::DefuseSeconds)
   :FString::Printf(TEXT("BOMB PLANTED ON %s   -   DEFEND IT"),SiteName(V.Site));
  Text(Goal,X,GY,14*S,Alpha(Red,V.Defusing?P:.9f),EAlign::Centre);
  // Defuse bar with the half-way checkpoint tick.
  if(V.Defuse>0){
   const float BW=240*S, BY=GY+14*S;
   PillBar(X-BW/2,BY,BW,6*S,V.Defuse/FZSBomb::DefuseSeconds,Alpha(Ink,.8f),V.Defusing?Red:Dim);
   DrawRect(Alpha(Bone,V.HalfDefused?1.f:.5f),X-1*S,BY-3*S,2*S,12*S);
  }
 }
}

// ---------------------------------------------------------------------------------------------
// Minimap: Stillpoint from its layout data, north up, spotted enemies only

void AZSHudPro::DrawMinimap(const FView& V,const AZSMode* M){
 using namespace ZSStillpointLayout;
 if(V.Play==3) return;  // the Range is off the Stillpoint map
 const float S=V.S,BX=36*S,BY=58*S,BW=330*S,BH=290*S,Pad=16*S;
 const float MinX=45,MinY=45,MaxX=1085,MaxY=850;
 const float K=FMath::Min((BW-2*Pad)/(MaxX-MinX),(BH-2*Pad)/(MaxY-MinY));
 const float OX=BX+(BW-(MaxX-MinX)*K)/2-MinX*K, OY=BY+(BH-(MaxY-MinY)*K)/2-MinY*K;
 auto P=[&](FPx Q){return FVector2D(OX+Q.X*K,OY+Q.Y*K);};
 auto PV=[&](const FVector2D& Q){return FVector2D(OX+Q.X*K,OY+Q.Y*K);};

 // Label above: a location pin and the map's name.
 const float LY=BY-20*S;
 Ring(BX+8*S,LY-2*S,0,6*S,0,1,Alpha(Bone,.85f),18);
 Quad(FVector2D(BX+3*S,LY+1*S),FVector2D(BX+13*S,LY+1*S),FVector2D(BX+8*S,LY+9*S),FVector2D(BX+8*S,LY+9*S),Alpha(Bone,.85f),Alpha(Bone,.85f),Alpha(Bone,.85f),Alpha(Bone,.85f));
 Ring(BX+8*S,LY-2*S,0,2.2f*S,0,1,Ink,10);
 Text(TEXT("STILLPOINT"),BX+22*S,LY,16*S,Alpha(Bone,.85f));
 if(bDark) Text(TEXT("POWER OUT"),BX+BW,LY,13*S,Amber,EAlign::Right);

 Panel(BX,BY,BW,BH,14*S,FLinearColor(.06f,.07f,.08f,.74f),Alpha(Bone,.16f),.05f);

 // Sites: soft filled octagons (convex, so a fan works) with teal letter badges.
 auto Site=[&](const FPx* Pts,int32 N,FPx Letter,const TCHAR* L){
  const FVector2D C=P(Letter);
  for(int32 I=0;I<N;++I){
   const FVector2D A0=P(Pts[I]),A1=P(Pts[(I+1)%N]);
   Quad(C,A0,A1,A1,Alpha(Bone,.12f),Alpha(Bone,.12f),Alpha(Bone,.12f),Alpha(Bone,.12f));
   DrawLine(A0.X,A0.Y,A1.X,A1.Y,Alpha(Bone,.3f),1*S);
  }
  Ring(C.X,C.Y,0,11*S,0,1,Alpha(Ink,.9f),24);
  Ring(C.X,C.Y,0,9.5f*S,0,1,Teal,24);
  Text(L,C.X,C.Y,14*S,FLinearColor(.02f,.08f,.07f,1),EAlign::Centre,true,0);
 };

 for(const FBlock& B:Blocks){
  const FVector2D A0=P({B.L,B.T}),A1=P({B.R,B.B});
  DrawRect(Alpha(Bone,B.H>1.5f?.3f:.17f),A0.X,A0.Y,A1.X-A0.X,A1.Y-A0.Y);
 }
 for(const FZSPoly& W:Walls){
  for(int32 I=0;I<W.N-(W.Closed?0:1);++I){
   const FVector2D A0=P(W.P[I]),A1=P(W.P[(I+1)%W.N]);
   DrawLine(A0.X,A0.Y,A1.X,A1.Y,Alpha(Bone,.55f),1.5f*S);
  }
 }
 Site(SiteA,(int32)UE_ARRAY_COUNT(SiteA),LetterA,TEXT("A"));
 Site(SiteB,(int32)UE_ARRAY_COUNT(SiteB),LetterB,TEXT("B"));
 for(const auto& Bar:Barriers){
  const FVector2D A0=P(Bar[0]),A1=P(Bar[1]);
  DrawLine(A0.X,A0.Y,A1.X,A1.Y,FLinearColor(.25f,.6f,1,.7f),1.5f*S);
 }
 Text(TEXT("ATK"),P(SpawnAttack).X,P(SpawnAttack).Y,10*S,Alpha(Teal,.75f),EAlign::Centre,true,0);
 Text(TEXT("DEF"),P(SpawnDefend).X,P(SpawnDefend).Y,10*S,Alpha(Red,.75f),EAlign::Centre,true,0);
 // Breakers: amber ticks, brighter when in reach.
 for(int32 I=0;I<(int32)UE_ARRAY_COUNT(Breakers);++I){
  const FVector2D Q=P(Breakers[I].At);
  Diamond(Q.X,Q.Y,(I==NearBreaker?4.5f:3)*S,Alpha(Amber,I==NearBreaker?1:.5f));
 }

 // Spotted sentinels.
 for(int32 I=0;I<M->Sentinels.Num()&&I<Spotted.Num();++I){
  if(Spotted[I]<=0||!M->Sentinels[I]) continue;
  const FVector2D Q=PV(WorldToPx(M->Sentinels[I]->GetActorLocation()));
  const float A=FMath::Min(1.f,Spotted[I]/.5f);
  Ring(Q.X,Q.Y,0,6*S,0,1,Alpha(Black,.7f*A),16);
  Ring(Q.X,Q.Y,0,4.5f*S,0,1,Alpha(Red,A),16);
 }

 // Teammates: teal dots.
 for(const AZSSentinel* Ally:M->Allies){
  if(!Ally||Ally->IsDown()) continue;
  const FVector2D Q=PV(WorldToPx(Ally->GetActorLocation()));
  Ring(Q.X,Q.Y,0,5.5f*S,0,1,Alpha(Black,.7f),16);
  Ring(Q.X,Q.Y,0,4*S,0,1,Teal,16);
 }

 // Dropped bomb (your side's): amber. Planted bomb: a blinking red marker.
 if(V.Dropped&&V.Attack){
  const FVector2D Q=PV(WorldToPx(M->BombLocation()));
  Diamond(Q.X,Q.Y,7*S,Alpha(Black,.8f));
  Diamond(Q.X,Q.Y,5.5f*S,Amber);
 }
 if(V.Planted){
  const FVector2D Q=PV(WorldToPx(M->BombLocation()));
  const float A=.55f+.45f*FMath::Sin(V.T*9);
  Diamond(Q.X,Q.Y,7*S,Alpha(Black,.8f));
  Diamond(Q.X,Q.Y,5.5f*S,Alpha(Red,A));
 }

 // You: a soft view cone and a white arrow. World yaw 0 faces +X, which is pixel up.
 const FVector2D Me=PV(WorldToPx(V.Loc));
 const float Yaw=FMath::DegreesToRadians(V.Yaw);
 auto Dir=[&](float R){return FVector2D(FMath::Sin(R),-FMath::Cos(R));};
 const FVector2D L=Me+Dir(Yaw-.6f)*40*S, R=Me+Dir(Yaw+.6f)*40*S;
 Quad(Me,L,R,R,Alpha(Bone,.22f),Alpha(Bone,0),Alpha(Bone,0),Alpha(Bone,0));
 const FVector2D Tip=Me+Dir(Yaw)*10*S, BL=Me+Dir(Yaw+2.5f)*7*S, BR=Me+Dir(Yaw-2.5f)*7*S, Notch=Me-Dir(Yaw)*2*S;
 Quad(Tip,BR,Notch,BL,Black,Black,Black,Black);
 const FVector2D Tip2=Me+Dir(Yaw)*8*S, BL2=Me+Dir(Yaw+2.5f)*5.5f*S, BR2=Me+Dir(Yaw-2.5f)*5.5f*S;
 Quad(Tip2,BR2,Notch,BL2,FLinearColor::White,FLinearColor::White,FLinearColor::White,FLinearColor::White);
}

void AZSHudPro::DrawAllies(const FView& V,const AZSMode* M){
 const float S=V.S;
 for(const AZSSentinel* Ally:M->Allies){
  if(!Ally||Ally->IsDown()) continue;
  FVector2D Q;
  if(!ToScreen(Ally->GetActorLocation()+FVector(0,0,125),Q)) continue;
  const float D=(float)FVector::Dist(Ally->GetActorLocation(),V.Loc);
  const float R=FMath::Lerp(6.f,3.5f,FMath::Clamp(D/3000.f,0.f,1.f))*S;
  Diamond(Q.X,Q.Y,R+1.5f*S,Alpha(Black,.6f));
  Diamond(Q.X,Q.Y,R,Alpha(Teal,.95f));
 }
}

// ---------------------------------------------------------------------------------------------
// Kill feed, top right: killer, the gun's silhouette, victim, victim badge

void AZSHudPro::DrawKillFeed(const FView& V){
 const float S=V.S,Right=V.W-28*S,RowH=40*S,GunW=80*S,Badge=30*S;
 for(int32 I=0;I<Feed.Num();++I){
  const FFeed& F=Feed[I];
  const float In=Ease(F.Age/.18f), Out=1-FMath::Clamp((F.Age-5.4f)/.6f,0.f,1.f), A=In*Out;
  const float Y=108*S+I*(RowH+8*S);
  const FSlateFontInfo FF=Font(19*S);
  const float WK=Measure(TEXT("YOU"),FF).X, WV=Measure(F.Victim,FF).X;
  const float Wd=16*S+WK+16*S+GunW+16*S+WV+12*S+Badge+6*S, X=Right-Wd+(1-In)*40*S, MY=Y+RowH/2;
  Panel(X,Y,Wd,RowH,6*S,Alpha(FLinearColor(.03f,.12f,.11f,1),.82f*A),Alpha(Teal,(I==0&&F.Age<1.2f?.9f-.5f*F.Age/1.2f:.3f)*A),.06f);
  float CX=X+16*S;
  CX+=Text(TEXT("YOU"),CX,MY,19*S,Alpha(Teal,A)).X+16*S;
  GunGlyph(F.WeaponId,CX,MY-10*S,GunW,20*S,Alpha(Bone,A));
  CX+=GunW+16*S;
  CX+=Text(F.Victim,CX,MY,19*S,Alpha(Red,A)).X+12*S;
  // Victim badge: a sentinel mark in a small red-tinted tile.
  Panel(CX,MY-Badge/2,Badge,Badge,5*S,Alpha(FLinearColor(.3f,.04f,.06f,1),.9f*A),Alpha(Red,.5f*A),.1f);
  Diamond(CX+Badge/2,MY-2*S,7*S,Alpha(Red,A)); DrawRect(Alpha(Red,.8f*A),CX+Badge/2-5*S,MY+7*S,10*S,3*S);
 }
}

// ---------------------------------------------------------------------------------------------
// Bottom left: shield pill, big health number, health pill

void AZSHudPro::DrawVitals(const FView& V){
 const float S=V.S,X=40*S,B=V.H-46*S;

 // Shield pill with its crest.
 const float SY=B-190*S, SH=46*S, SX=X+48*S, SW=236*S;
 const bool HasShield=V.Shield>0;
 const FLinearColor SC=HasShield?Teal:Alpha(Bone,.4f);
 Pill(SX,SY,SW,SH,HasShield?FLinearColor(.03f,.17f,.15f,.85f):FLinearColor(.06f,.07f,.08f,.75f),Alpha(SC,.6f));
 if(HasShield) PillBar(SX+38*S,SY+SH-7*S,SW-62*S,3*S,V.Shield/50.f,Alpha(Ink,.6f),Teal);
 Text(TEXT("SHIELD"),SX+40*S,SY+SH/2,24*S,SC);
 Text(FString::FromInt(FMath::Max(0,V.Shield)),SX+SW-22*S,SY+SH/2,32*S,HasShield?Bone:Dim,EAlign::Right);
 Crest(X+30*S,SY+SH/2,30*S,FLinearColor(.03f,.12f,.11f,.98f),Alpha(SC,.85f));
 Crest(X+30*S,SY+SH/2+1*S,16*S,Alpha(SC,.95f),Alpha(SC,.95f));
 // Credits sit above the shield in a Competitive match.
 if(V.HasDrill) Text(FString::Printf(TEXT("$ %d"),V.Credits),X+4*S,SY-24*S,20*S,Gold);

 // Health: the big number, then a pill that fills with health (pale damage chip behind).
 const bool Low=V.HP<35;
 const FLinearColor HC=V.HP<=0?Dim:Low?Red:Bone;
 const float HY=B-62*S;
 const FVector2D Num=Text(FString::FromInt(FMath::Max(0,V.HP)),X+4*S,HY,118*S,HC);
 const float IX=X+4*S+Num.X+30*S;
 // Health icon: a syringe-like cross bar.
 Line(IX-10*S,HY+12*S,IX+10*S,HY-8*S,5*S,Alpha(Bone,.9f),false);
 Line(IX+4*S,HY-14*S,IX+16*S,HY-2*S,3*S,Alpha(Bone,.9f),false);
 Ring(IX-11*S,HY+13*S,0,3.5f*S,0,1,Alpha(Bone,.9f),12);
 const float PX=IX+22*S, PW=170*S, PH=34*S, PY=HY-PH/2+4*S;
 Pill(PX,PY,PW,PH,FLinearColor(.05f,.06f,.07f,.72f),Alpha(Bone,.38f));
 const float Inset=3*S;
 if(TrailHP>ShownHP) PillBar(PX+Inset,PY+Inset,(PW-2*Inset)*FMath::Clamp(TrailHP/100.f,0.f,1.f),PH-2*Inset,1,FLinearColor(0,0,0,0),Alpha(Bone,.16f));
 PillBar(PX+Inset,PY+Inset,PW-2*Inset,PH-2*Inset,ShownHP/100.f,FLinearColor(0,0,0,0),Low?Alpha(Red,.55f):Alpha(Teal,.22f));
 Text(TEXT("HEALTH"),PX+PW/2,PY+PH/2,19*S,Alpha(Bone,.92f),EAlign::Centre);
}

// ---------------------------------------------------------------------------------------------
// Bottom centre: ability cards (Q dash, X body swap, E breaker, 4 smoke, 5 flash)

void AZSHudPro::DrawAbilities(const FView& V){
 const float S=V.S,W=150*S,H=166*S,Y=V.H-46*S-H,Gap=14*S,Cut=-16*S;
 auto Card=[&](float X,const TCHAR* Key,const TCHAR* Name,float Cooldown,float Total,bool Usable,FLinearColor C,int32 Icon,float Flash=0){
  const bool Ready=Cooldown<=0&&Usable;
  Panel(X,Y,W,H,FRadii{Cut,Cut,Cut,Cut},FLinearColor(.055f,.062f,.07f,.8f),Flash>0?Alpha(Red,FMath::Max(.3f,Flash)):Alpha(Bone,Ready?.3f:.16f),.06f);
  if(Cooldown>0){
   const float F=FMath::Clamp(Cooldown/Total,0.f,1.f);
   Panel(X+2*S,Y+2*S+(H-4*S)*(1-F),W-4*S,(H-4*S)*F,FRadii{0,0,Cut*.85f,Cut*.85f},Alpha(Bone,.08f),FLinearColor(0,0,0,0),0);
  }
  const float MX=X+W/2,MY=Y+H*.44f;
  const FLinearColor IC=Ready?C:Alpha(Bone,.3f);
  if(Icon==0){  // dash: two rounded dashes
   Pill(MX-34*S,MY-6*S,24*S,12*S,IC,FLinearColor(0,0,0,0),.15f);
   Pill(MX+10*S,MY-6*S,24*S,12*S,IC,FLinearColor(0,0,0,0),.15f);
  }else if(Icon==2){  // body swap: a "2" tile with arrows out to all four sides
   Panel(MX-18*S,MY-21*S,36*S,42*S,6*S,IC,FLinearColor(0,0,0,0),.1f);
   Text(TEXT("2"),MX,MY,36*S,FLinearColor(.05f,.06f,.07f,1),EAlign::Centre,true,0);
   const float A=8*S, T=3*S;
   Line(MX-A,MY-30*S,MX,MY-38*S,T,IC,false); Line(MX,MY-38*S,MX+A,MY-30*S,T,IC,false);
   Line(MX-A,MY+30*S,MX,MY+38*S,T,IC,false); Line(MX,MY+38*S,MX+A,MY+30*S,T,IC,false);
   Line(MX-28*S,MY-A,MX-36*S,MY,T,IC,false); Line(MX-36*S,MY,MX-28*S,MY+A,T,IC,false);
   Line(MX+28*S,MY-A,MX+36*S,MY,T,IC,false); Line(MX+36*S,MY,MX+28*S,MY+A,T,IC,false);
  }else if(Icon==3){  // smoke: a billowing cloud
   static const float Puffs[6][3]={{-16,4,12},{0,-8,16},{16,2,13},{4,10,12},{-26,10,8},{27,10,8}};
   for(const auto& P:Puffs) Ring(MX+P[0]*S,MY+P[1]*S,0,P[2]*S,0,1,IC,24);
   Panel(MX-8*S,MY+14*S,14*S,20*S,4*S,IC,FLinearColor(0,0,0,0),0);
  }else if(Icon==4){  // flash: a sixteen-point burst
   TArray<FVector2D> Star;
   for(int32 K=0;K<32;++K){
    const float A=K*PI/16, R=(K%2?13.f:(K%4==0?38.f:28.f))*S;
    Star.Add(FVector2D(MX+FMath::Cos(A)*R,MY+FMath::Sin(A)*R));
   }
   Poly(Star,IC);
   Ring(MX,MY,0,9*S,0,1,Ready?FLinearColor(.05f,.06f,.07f,1):Alpha(Ink,.8f),16);
  }else{        // breaker: a shattered cross
   const float R=28*S, T=7*S;
   Line(MX-R,MY-R,MX+R,MY+R,T,IC,false); Line(MX-R,MY+R,MX+R,MY-R,T,IC,false);
   for(int32 K=0;K<4;++K){
    const float A=PI/4+K*HALF_PI, D=20*S;
    const FVector2D P(MX+FMath::Cos(A)*D,MY+FMath::Sin(A)*D), N(-FMath::Sin(A),FMath::Cos(A));
    Quad(P+N*9*S,P+FVector2D(FMath::Cos(A),FMath::Sin(A))*12*S,P-N*9*S,P-N*9*S,IC,IC,IC,IC);
   }
   Ring(MX,MY,0,7*S,0,1,FLinearColor(.05f,.06f,.07f,1),16);
  }
  if(Cooldown>0) Text(FString::Printf(TEXT("%.1f"),Cooldown),MX,MY,26*S,Bone,EAlign::Centre);
  Text(Name,MX,Y+H-28*S,19*S,Ready?(Icon==0?Teal:Bone):Dim,EAlign::Centre);
  KeyCap(Key,MX,Y-24*S,26*S,Ready);
 };
 const UZSSplit* Sp=SplitOf.Get();
 const bool bSplit=Sp&&Sp->Enabled()&&V.Play!=0;
 const int32 N=bSplit?5:4;
 float CX=V.CX-(N*W+(N-1)*Gap)/2;
 Card(CX,TEXT("Q"),TEXT("DASH"),V.DashWait,AZSRunner::DashCooldown,true,Teal,0); CX+=W+Gap;
 if(bSplit){
  // Body 2 (X): what a tap does right now, with its cooldown and body 2's health.
  const FZSSplitRules& R=Sp->Rules;
  const TCHAR* Name=TEXT("THROW"); float Cd=0,Total=1; bool Usable=true;
  switch(R.Echo){
   case EZSEcho::Ready: Cd=R.ThrowWait; Total=FZSSplitRules::RethrowCooldown; break;
   case EZSEcho::Flying: Name=TEXT("IN FLIGHT"); Usable=false; break;
   case EZSEcho::Forming: Name=TEXT("FORMING"); Cd=FZSSplitRules::FormSeconds-R.Form; Total=FZSSplitRules::FormSeconds; break;
   case EZSEcho::Standing: Name=TEXT("SWAP"); Cd=R.SwapWait; Total=FZSSplitRules::SwapCooldown; break;
   case EZSEcho::Lost: Name=TEXT("LOST"); Usable=false; break;
  }
  if(R.IsWarping()) Name=TEXT("WARPING");
  Card(CX,TEXT("X"),Name,Cd,Total,Usable,Bone,2,FMath::Max(0.f,1-Sp->SinceDenied/.35f));
  if(R.Echo==EZSEcho::Standing||R.Echo==EZSEcho::Forming){
   const float F=FMath::Clamp(R.EchoHP/float(FZSSplitRules::BodyHealth),0.f,1.f);
   PillBar(CX+24*S,Y+H-12*S,W-48*S,4*S,F,Alpha(Bone,.12f),F>.35f?Teal:Red);
  }
  CX+=W+Gap;
 }
 Card(CX,TEXT("E"),TEXT("BREAKER"),0,1,NearBreaker>=0,Bone,1); CX+=W+Gap;
 // Utility grenades: charges as pips in the card's top corner (Free Roam / Range: recharge timer).
 for(int32 K=0;K<2;++K){
  const int32 Have=K?V.Flashes:V.Smokes, Max=K?ZSVfxRules::FUtility::Flashes:ZSVfxRules::FUtility::Smokes;
  const bool Usable=V.FreeUtility||Have>0;
  Card(CX,K?TEXT("5"):TEXT("4"),K?TEXT("FLASH"):TEXT("SMOKE"),V.FreeUtility?V.UtilityWait:0,ZSVfxRules::FUtility::FreeRecharge,Usable,Bone,K?4:3);
  if(!V.FreeUtility) for(int32 I=0;I<Max;++I)
   Ring(CX+W-22*S-I*12*S,Y+18*S,0,3.5f*S,0,1,I<Have?Bone:Alpha(Bone,.2f),12);
  CX+=W+Gap;
 }
}

// ---------------------------------------------------------------------------------------------
// Bottom right: weapon name, ammo, magazine bar, the two carried weapons

void AZSHudPro::DrawWeapon(const FView& V){
 const float S=V.S,R=V.W-30*S,W=300*S,L=R-W,B=V.H-46*S;
 const FZSWeapon& Gun=ZSWeapons::List[V.Slot];

 // Header: badge and name over a soft gold wash, a thin gold rule with a flick at the end.
 const float HY=B-330*S;
 HGrad(L,HY-20*S,W,40*S,Alpha(Gold,.16f),Alpha(Gold,0));
 TeamMark(L+16*S,HY,12*S,2.5f*S,Gold);
 Text(Gun.Name,L+38*S,HY,20*S,Gold);
 Line(L,HY+22*S,R-12*S,HY+22*S,1.5f*S,Alpha(Gold,.5f),false);
 Line(R-12*S,HY+22*S,R,HY+10*S,1.5f*S,Alpha(Gold,.5f),false);
 Line(R-14*S,HY-22*S,R,HY-22*S,1.5f*S,Alpha(Gold,.5f),false);
 Line(R,HY-22*S,R+2*S,HY-14*S,1.5f*S,Alpha(Gold,.5f),false);

 // Ammo: big rounds in the magazine, then capacity, then one tick per round.
 const bool Low=V.Mag<=FMath::Max(1,V.Capacity/4);
 const FLinearColor MC=V.Mag==0?Red:Low?FMath::Lerp(Red,Bone,.3f):Bone;
 const float AY=B-266*S;
 const FVector2D N=Text(FString::FromInt(V.Mag),L+2*S,AY,62*S,MC);
 Text(FString::Printf(TEXT("/ %d"),V.Capacity),L+8*S+N.X,AY+10*S,24*S,Alpha(Bone,.85f));
 const int32 Ticks=FMath::Min(V.Capacity,30);
 const float TW=FMath::Min(10*S,(112*S)/Ticks), TX=R-10*S-Ticks*TW;
 for(int32 I=0;I<Ticks;++I){
  const bool Full=Ticks-1-I<V.Mag;  // empties from the left, like the bar
  DrawRect(Full?Alpha(Bone,.9f):Alpha(Bone,.14f),TX+I*TW,AY+2*S,FMath::Max(1.f,TW*.38f),14*S);
 }
 if(V.Loading>0){
  const float P=1-FMath::Clamp(V.Loading/ZSWeapons::ReloadSeconds,0.f,1.f);
  Text(TEXT("RELOADING"),R-10*S,AY-24*S,13*S,Alpha(Gold,.7f+.3f*FMath::Sin(V.T*12)),EAlign::Right);
  PillBar(L,B-226*S,W-10*S,9*S,P,FLinearColor(.06f,.07f,.08f,.85f),Alpha(Gold,.6f));
 }else{
  if(V.Mag==0) Text(TEXT("PRESS R TO RELOAD"),R-10*S,AY-24*S,13*S,Red,EAlign::Right);
  Pill(L,B-226*S,W-10*S,9*S,FLinearColor(.06f,.07f,.08f,.85f),Alpha(Bone,.25f),0);
  PillBar(L+1*S,B-225*S,W-12*S,7*S,float(V.Mag)/V.Capacity,FLinearColor(0,0,0,0),V.Mag==0?Red:Low?FMath::Lerp(Red,Gold,.4f):Gold);
 }

 // Carried weapons: 1 sidearm above, 2 primary below. The one in hand is gold.
 const float CH=91*S;
 for(int32 I=0;I<2;++I){
  const int32 Id=V.Gear[I];
  const bool On=I==V.Hand&&Id>=0;
  const float CY=I==0?B-193*S:B-CH;
  Panel(L,CY,W,CH,10*S,On?FLinearColor(.2f,.15f,.03f,.86f):FLinearColor(.055f,.062f,.07f,.76f),On?Alpha(Gold,.75f):Alpha(Bone,.14f),.07f);
  Text(FString::FromInt(I+1),L+18*S,CY+22*S,17*S,On?Bone:Alpha(Bone,.75f));
  if(Id>=0) GunGlyph(Id,L+W/2-62*S,CY+12*S,124*S,40*S,On?Gold:Alpha(Bone,.55f));
  Text(Id>=0?FString(ZSWeapons::List[Id].Name):FString(TEXT("NO PRIMARY")),L+W/2,CY+CH-21*S,17*S,On?Bone:Id>=0?Alpha(Bone,.75f):Alpha(Dim,.5f),EAlign::Centre);
 }
}

// ---------------------------------------------------------------------------------------------
// Crosshair, hit marker, kill confirm, objective progress ring

void AZSHudPro::DrawCrosshair(const FView& V){
 if(V.HP<=0) return;
 const float S=V.S,X=V.CX,Y=V.CY;
 static const FLinearColor Palette[]={FLinearColor(1,1,1,1),FLinearColor(.2f,1,.95f,1),FLinearColor(1,.95f,.2f,1),FLinearColor(1,.25f,.3f,1)};
 const FLinearColor C=Palette[FMath::Clamp(ReadAimCrosshair(),0,3)];
 const FZSWeapon& Gun=ZSWeapons::List[V.Slot];
 // Opens with movement inaccuracy (tight again the moment you stop) and right after a shot,
 // closes as the weapon recovers.
 const float Bloom=FMath::Min(V.Spread*3.f,22.f)*S+FMath::Clamp(V.Cool/FMath::Max(Gun.Interval,.01f),0.f,1.f)*5*S;
 const float Gap=FMath::RoundToFloat(ReadAimGap()*S+(ReadAimDynamic()?Bloom:0.f)), Len=FMath::Max(1.f,FMath::RoundToFloat(ReadAimLength()*S)), T=FMath::Max(2.f,FMath::RoundToFloat(2*S)), O=1;
 const FLinearColor Out(0,0,0,.7f);
 auto Bar=[&](float BX,float BY,float BW,float BH){if(ReadAimOutline()) DrawRect(Out,BX-O,BY-O,BW+2*O,BH+2*O); DrawRect(C,BX,BY,BW,BH);};
 // Aiming down sights (any gun): the crosshair lines give way to a single glowing centre dot,
 // the red dot (purple on the Gold Striker, like its optic) that marks where the shot goes.
 const APlayerController* PC=GetOwningPlayerController();
 const bool bAds=PC&&PC->IsInputKeyDown(EKeys::RightMouseButton)&&V.Loading<=0;
 if(bAds){
  const FLinearColor DotC=V.Slot==4?FLinearColor(.85f,.35f,1.f,1):FLinearColor(1,.18f,.15f,1);
  const float R=FMath::Max(2.f,2.4f*S);
  Ring(X,Y,0,R+1.2f*S,0,1,FLinearColor(0,0,0,.55f),16);   // dark outline keeps it visible on bright walls
  Ring(X,Y,0,R,0,1,DotC,16);
 }else{
  Bar(X-Gap-Len,Y-T/2,Len,T); Bar(X+Gap,Y-T/2,Len,T);
  Bar(X-T/2,Y-Gap-Len,T,Len); Bar(X-T/2,Y+Gap,T,Len);
  if(ReadAimDot()) Bar(X-T/2,Y-T/2,T,T);  // centre dot
 }

 if(V.HitFlash>0){
  const float A=FMath::Clamp(V.HitFlash/.14f,0.f,1.f); const bool Kill=V.bHitKill;
  const FLinearColor HC=V.bHitHead?FLinearColor(1,.66f,.09f):Kill?Red:Bone;
  if(V.bHitHead) Ring(X,Y,21*S,23*S,0,1,Alpha(HC,A),36);
  const float R0=(10+(1-A)*3)*S, R1=R0+(Kill?11:8)*S;
  for(int32 I:{-1,1}) for(int32 J:{-1,1}) Line(X+I*R0*.7f,Y+J*R0*.7f,X+I*R1*.7f,Y+J*R1*.7f,(Kill?3:2)*S,Alpha(HC,A));
 }
 if(KillPulse>0){
  const float R=(22+(1-KillPulse)*18)*S;
  Ring(X,Y,R,R+2*S,0,1,Alpha(Red,KillPulse*.8f),40);
 }
 if(V.YouDefuse){
  Ring(X,Y,30*S,34*S,0,1,Alpha(Ink,.6f));
  Ring(X,Y,30*S,34*S,0,V.Defuse/FZSBomb::DefuseSeconds,Teal);
 }
 if(V.Hold>0){
  Ring(X,Y,30*S,34*S,0,1,Alpha(Ink,.6f));
  Ring(X,Y,30*S,34*S,0,V.Hold/FZSBomb::PlantSeconds,Gold);
 }
}

// ---------------------------------------------------------------------------------------------
// Context prompts: breaker, objective, blackout tag

void AZSHudPro::DrawPrompts(const FView& V){
 const float S=V.S,X=V.CX,Y=V.CY+150*S;
 auto Prompt=[&](const FString& Key,const FString& Msg,FLinearColor C,float PY){
  const float TW=Measure(Msg,Font(16*S)).X, W=TW+82*S;
  Pill(X-W/2-14*S,PY-20*S,W,40*S,FLinearColor(.05f,.06f,.07f,.82f),Alpha(C,.45f));
  KeyCap(Key,X-TW/2-20*S,PY,26*S);
  Text(Msg,X-TW/2+6*S,PY,16*S,C);
 };
 if(NearBreaker>=0&&!V.Result){
  const FString Name(UTF8_TO_TCHAR(ZSStillpointLayout::Breakers[NearBreaker].Name));
  Prompt(TEXT("E"),FString::Printf(TEXT("CUT POWER   -   %s"),*Name),Amber,Y);
 }
 if(V.Live&&V.Zone>0&&!V.Planted){
  if(V.Hold>0) Text(FString::Printf(TEXT("PLANTING ON %s   %.1f / %.0f"),SiteName(V.Zone),V.Hold,FZSBomb::PlantSeconds),X,V.CY+52*S,14*S,Gold,EAlign::Centre);
  else Prompt(TEXT("E"),FString::Printf(TEXT("HOLD TO PLANT THE BOMB   -   SITE %s"),SiteName(V.Zone)),Gold,Y+(NearBreaker>=0?42*S:0));
 }
 if(V.Live&&V.CanDefuse&&!V.YouDefuse) Prompt(TEXT("E"),TEXT("HOLD TO DEFUSE THE BOMB"),Teal,Y);
 if(V.Live&&V.Planted&&V.Attack&&V.HP<=0) Text(TEXT("YOU ARE DOWN   -   THE BOMB IS STILL TICKING"),X,Y,15*S,Alpha(Bone,.8f),EAlign::Centre);
 if(bDark){
  const float P=.7f+.3f*FMath::Sin(V.T*7);
  const float TY=V.CY-150*S, W=340*S;
  Pill(X-W/2,TY,W,32*S,FLinearColor(.22f,.11f,.01f,.8f),Alpha(Amber,.6f*P));
  Text(TEXT("POWER OUT   -   EMERGENCY LIGHTING"),X,TY+16*S,14*S,Alpha(Amber,P),EAlign::Centre);
 }
}

// ---------------------------------------------------------------------------------------------
// Practice card and buy-phase card

void AZSHudPro::DrawCards(const FView& V){
 const float S=V.S,X=V.CX;
 const float CardA=V.Warmup?1.f:FMath::Clamp((6.f-V.ModeAge)/.6f,0.f,1.f)*FMath::Clamp(V.ModeAge/.25f,0.f,1.f);
 if((V.Warmup||CardA>0)&&!V.Result&&V.Play!=0){
  const float W=660*S,H=178*S,CX=X-W/2,CY=V.CY+24*S+(1-CardA)*20*S;
  Panel(CX,CY,W,H,16*S,FLinearColor(.05f,.06f,.07f,.86f*CardA),Alpha(Teal,.5f*CardA),.07f);
  HGrad(CX+16*S,CY+1*S,W*.5f,2*S,Alpha(Teal,CardA),Alpha(Teal,0));
  FString Title=V.Play==1?TEXT("COMPETITIVE"):V.Play==2?TEXT("FREE ROAM"):V.Play==3?TEXT("THE RANGE"):V.Play==4?TEXT("ONLINE"):TEXT("PRACTICE");
  if(V.MatchDone&&V.Warmup) Title=FString::Printf(TEXT("MATCH %s   %d - %d"),V.Wins>V.Losses?TEXT("WON"):TEXT("LOST"),V.Wins,V.Losses);
  Text(Title,CX+26*S,CY+28*S,26*S,V.MatchDone?(V.Wins>V.Losses?Teal:Red):Bone);
  const FString Sub=V.Play==4?FString(TEXT("STILLPOINT UNDERGROUND   -   TAB SCORES   -   ESC TO INVITE FRIENDS OR SWITCH TEAM")):V.Play==2?FString(TEXT("STILLPOINT UNDERGROUND   -   VEIL RESPAWNS   -   NO CLOCK"))
   :V.Play==3?FString(TEXT("5 LANES   -   TARGETS AT 10, 15, 20, 30, 40 M   -   THEY NEVER SHOOT BACK"))
   :FString::Printf(TEXT("STILLPOINT UNDERGROUND   -   %d SENTINELS   -   %s"),V.Total,V.HasDrill?TEXT("FIRST TO 7   -   BUY PHASE EVERY ROUND"):TEXT("2 MIN ROUNDS"));
  Text(Sub,CX+26*S,CY+54*S,12*S,Dim,EAlign::Left,false);

  struct FBind {const TCHAR* Key; const TCHAR* What;};
  static const FBind Binds[]={{TEXT("W A S D"),TEXT("MOVE")},{TEXT("SHIFT"),TEXT("WALK")},{TEXT("B"),TEXT("BUY MENU")},{TEXT("Q"),TEXT("DASH")},
                              {TEXT("1 2"),TEXT("WEAPONS")},{TEXT("R"),TEXT("RELOAD")},{TEXT("E"),TEXT("BREAKER / LINK")},{TEXT("CTRL"),TEXT("CROUCH")}};
  for(int32 I=0;I<(int32)UE_ARRAY_COUNT(Binds);++I){
   const float BX=CX+70*S+(I%4)*152*S, BY=CY+86*S+(I/4)*34*S;
   const float KW=KeyCap(Binds[I].Key,BX,BY,22*S);
   Text(Binds[I].What,BX+KW/2+8*S,BY,11*S,Alpha(Bone,.75f),EAlign::Left,false);
  }
  const float P=.55f+.45f*FMath::Sin(V.T*3.5f);
  const float PY=CY+H+26*S;
  Pill(X-210*S,PY-21*S,420*S,42*S,FLinearColor(.03f,.15f,.13f,.6f+.25f*P),Alpha(Teal,.35f+.4f*P));
  if(V.Warmup){
   Text(TEXT("PRESS"),X-62*S,PY,16*S,Bone,EAlign::Right);
   KeyCap(TEXT("ENTER"),X-20*S,PY,26*S);
   Text(TEXT("TO START THE MATCH"),X+22*S,PY,16*S,Bone);
  }else{
   KeyCap(TEXT("ESC"),X-50*S,PY,26*S);
   Text(TEXT("MENU   /   CHANGE MODE"),X-26*S,PY,16*S,Bone);
  }
  if(V.HasSettings)
   Text(FString::Printf(TEXT("+/-  SENS %.3f      [ ]  FOV %.0f      V  CAMERA MOTION %s"),V.Sens,V.Fov,V.Motion?TEXT("ON"):TEXT("OFF")),X,PY+32*S,11*S,Dim,EAlign::Centre,false);
 }
 if(V.Buy>0&&!V.Warmup&&!V.BuyOpen){
  // Buy phase: timer, credits, and the two keys that matter.
  const float W=620*S,H=104*S,CX=X-W/2,CY=232*S;
  Panel(CX,CY,W,H,16*S,FLinearColor(.06f,.06f,.06f,.88f),Alpha(Gold,.55f),.07f);
  Text(V.Pistol?TEXT("PISTOL ROUND"):TEXT("BUY PHASE"),CX+22*S,CY+28*S,22*S,Bone);
  Text(FString::Printf(TEXT("%ds"),FMath::CeilToInt(V.Buy)),CX+W/2,CY+28*S,22*S,V.Buy<=5?Red:Gold,EAlign::Centre);
  Text(FString::Printf(TEXT("$ %d"),V.Credits),CX+W-22*S,CY+28*S,22*S,Gold,EAlign::Right);
  // Time bar.
  PillBar(CX+22*S,CY+49*S,W-44*S,5*S,V.Buy/FZSEconomy::BuySeconds,Alpha(Bone,.1f),Gold);
  const float KY=CY+78*S;
  const float KW=KeyCap(TEXT("B"),CX+44*S,KY,26*S);
  Text(TEXT("OPEN BUY MENU"),CX+44*S+KW/2+10*S,KY,14*S,Bone);
  KeyCap(TEXT("F"),CX+W-176*S,KY,26*S);
  Text(TEXT("READY UP"),CX+W-176*S+23*S,KY,14*S,Teal);
 }
}

// ---------------------------------------------------------------------------------------------
// Banners: multi-kill, round start, VICTORY / DEFEAT

void AZSHudPro::DrawBanners(const FView& V){
 const float S=V.S,X=V.CX;

 // Multi-kill.
 if(KillPulse>0&&Streak>0){
  const float A=FMath::Min(1.f,KillPulse*2.5f), Pop=1+.3f*FMath::Max(0.f,KillPulse-.85f)/.15f;
  const bool Ace=V.Play==1&&V.Total>=5&&RoundKills>=V.Total&&Streak>=2;
  static const TCHAR* Names[]={TEXT("ELIMINATED"),TEXT("DOUBLE KILL"),TEXT("TRIPLE KILL"),TEXT("QUADRA KILL"),TEXT("PENTA KILL")};
  const FString Label=Ace?TEXT("ACE"):Names[FMath::Clamp(Streak,1,5)-1];
  const float Y=V.CY+96*S;
  const int32 Pips=FMath::Min(Streak,5);
  for(int32 I=0;I<Pips;++I) Diamond(X+(I-(Pips-1)/2.f)*24*S,Y-26*S,(I==Pips-1?9*Pop:8)*S,Alpha(Red,A));
  Text(Label,X,Y,(Ace?34:24)*S*Pop,Alpha(Ace?Gold:Bone,A),EAlign::Centre);
 }

 // Round start (2.2 s): a band that wipes open with the round number.
 if(RoundAge<2.2f&&V.Live){
  const float In=Ease(RoundAge/.3f), Out=1-FMath::Clamp((RoundAge-1.8f)/.4f,0.f,1.f), A=In*Out;
  const float Y=V.CY-210*S, BW=V.W*.55f*In;
  HGrad(X-BW/2,Y-40*S,BW/2,80*S,Alpha(Ink,0),Alpha(Ink,.85f*A));
  HGrad(X,Y-40*S,BW/2,80*S,Alpha(Ink,.85f*A),Alpha(Ink,0));
  HGrad(X-BW/2,Y-40*S,BW/2,2*S,Alpha(Teal,0),Alpha(Teal,A)); HGrad(X,Y-40*S,BW/2,2*S,Alpha(Teal,A),Alpha(Teal,0));
  HGrad(X-BW/2,Y+38*S,BW/2,2*S,Alpha(Teal,0),Alpha(Teal,A)); HGrad(X,Y+38*S,BW/2,2*S,Alpha(Teal,A),Alpha(Teal,0));
  const int32 N=V.HasDrill?V.Wins+V.Losses+1:RoundNumber;
  Text(FString::Printf(TEXT("ROUND %d"),N),X,Y-10*S,(38+(1-In)*12)*S,Alpha(Bone,A),EAlign::Centre);
  const TCHAR* Sub=!V.HasDrill?TEXT("ELIMINATE THE SENTINELS")
   :V.Halftime?TEXT("HALFTIME   -   SIDES SWITCHED   -   DEFEND A AND B")
   :V.Attack?TEXT("ATTACK   -   PLANT THE BOMB ON A OR B"):TEXT("DEFEND   -   STOP THE PLANT, DEFUSE THE BOMB");
  Text(Sub,X,Y+22*S,13*S,Alpha(V.Halftime?Gold:Teal,A),EAlign::Centre);
 }

 // Result.
 if(V.Result){
  const float In=Ease(ResultAge/.35f), A=FMath::Min(1.f,ResultAge/.15f);
  const FLinearColor C=LastWon?Teal:Red;
  const float Y=V.CY-170*S, BW=V.W*In;
  DrawRect(FLinearColor(0,0,0,.25f*A),0,0,V.W,V.H);
  HGrad(X-BW/2,Y-62*S,BW/2,124*S,Alpha(C,0),Alpha(FLinearColor(C.R*.25f,C.G*.25f,C.B*.25f,1),.85f*A));
  HGrad(X,Y-62*S,BW/2,124*S,Alpha(FLinearColor(C.R*.25f,C.G*.25f,C.B*.25f,1),.85f*A),Alpha(C,0));
  HGrad(X-BW/2,Y-62*S,BW/2,3*S,Alpha(C,0),Alpha(C,A)); HGrad(X,Y-62*S,BW/2,3*S,Alpha(C,A),Alpha(C,0));
  HGrad(X-BW/2,Y+59*S,BW/2,3*S,Alpha(C,0),Alpha(C,A)); HGrad(X,Y+59*S,BW/2,3*S,Alpha(C,A),Alpha(C,0));
  const float Pop=1+.25f*(1-In);
  Text(LastWon?TEXT("VICTORY"):TEXT("DEFEAT"),X,Y-8*S,84*S*Pop,Alpha(Bone,A),EAlign::Centre);
  const int32 Acc=100*V.Contacts/FMath::Max(V.Attempts,1);
  const FString Stats=V.Warmup?FString(TEXT("PRACTICE")):FString::Printf(TEXT("ELIMS %d      HITS %d / %d      ACCURACY %d%%      RP %s%d"),
   ResultKills,V.Contacts,V.Attempts,Acc,LastWon?TEXT("+"):TEXT("-"),LastWon?AZSMode::WinRP:AZSMode::LossRP);
  Text(Stats,X,Y+40*S,14*S,Alpha(C,A),EAlign::Centre);
  static const TCHAR* Why[]={TEXT(""),TEXT("ALL SENTINELS ELIMINATED"),TEXT("BOMB DETONATED"),TEXT("BOMB DEFUSED"),TEXT("YOU WERE ELIMINATED"),TEXT("TIME RAN OUT")};
  if(V.End>0&&V.End<UE_ARRAY_COUNT(Why)) Text(Why[V.End],X,Y-62*S-16*S,14*S,Alpha(Bone,.85f*A),EAlign::Centre);
  if(V.HasDrill){
   Text(FString::Printf(TEXT("%d  -  %d"),V.Wins,V.Losses),X,Y+92*S,22*S,Alpha(Bone,A),EAlign::Centre);
   Text(FString::Printf(TEXT("+ $ %d   %s"),V.Income,LastWon?TEXT("ROUND WIN"):TEXT("LOSS BONUS")),X,Y+124*S,15*S,Alpha(Gold,A),EAlign::Centre);
  }
 }
}

// ---------------------------------------------------------------------------------------------
// Main menu: a Slate widget (ZSMenu.h) shown while AZSMode::bMenuOpen is true

void AZSHudPro::SyncViewportInput(){
 UGameViewportClient* VP=GetWorld()->GetGameViewport();
 APlayerController* PC=GetOwningPlayerController();
 if(!VP||!VP->Viewport||!PC||!PC->IsLocalController()||!FSlateApplication::IsInitialized()) return;
 auto& Slate=FSlateApplication::Get();
 const bool Standalone=GetWorld()->WorldType==EWorldType::Game;
 if(!Slate.IsActive() || (Standalone&&!VP->Viewport->IsForegroundWindow()) ||
    (VP->ViewportConsole&&VP->ViewportConsole->ConsoleActive())){
  ActiveInput=-1;
  return;
 }
 const int32 Desired=Menu.IsValid()?1:Buy.IsValid()?2:Lobby.IsValid()?3:0;
 const FIntPoint Size=VP->Viewport->GetSizeXY();
 const double Now=FPlatformTime::Seconds();
 const bool Changed=ActiveInput!=Desired||InputSize!=Size||InputWindowMode!=int32(VP->Viewport->GetWindowMode());
 if(!Changed&&(!Standalone||Desired!=0||Now<NextCaptureRetry||VP->Viewport->HasMouseCapture())) return;
 ActiveInput=Desired;
 InputSize=Size;
 InputWindowMode=int32(VP->Viewport->GetWindowMode());
 NextCaptureRetry=Now+.35;
 if(Changed) UE_LOG(LogTemp,Display,TEXT("Zero viewport %dx%d mode=%d input=%d"),Size.X,Size.Y,InputWindowMode,Desired);
 PC->bShowMouseCursor=Desired!=0;
 if(Desired){
  FInputModeUIOnly UI;
  if(Desired==1) UI.SetWidgetToFocus(Menu);
  else if(Desired==2) UI.SetWidgetToFocus(Buy);
  else UI.SetWidgetToFocus(Lobby);
  UI.SetLockMouseToViewportBehavior(Standalone?EMouseLockMode::LockAlways:EMouseLockMode::DoNotLock);
  PC->SetInputMode(UI);
 }else{
  FInputModeGameOnly GameInput;
  GameInput.SetConsumeCaptureMouseDown(false);
  PC->SetInputMode(GameInput);
  if(Standalone){
   VP->SetMouseCaptureMode(EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown);
   VP->SetMouseLockMode(EMouseLockMode::LockAlways);
  }
  Slate.SetAllUserFocusToGameViewport();
 }
}

void AZSHudPro::SyncMenu(AZSMode* M){
 APlayerController* PC=GetOwningPlayerController();
 UGameViewportClient* VP=GetWorld()?GetWorld()->GetGameViewport():nullptr;
 if(!PC||!VP) return;
 const bool Want=M&&M->bMenuOpen;
 if(Want&&!Menu.IsValid()){
  TWeakObjectPtr<AZSMode> WeakMode(M);
  TWeakObjectPtr<APlayerController> WeakPC(PC);
  Menu=SNew(SZSMenu,[WeakMode,WeakPC](int32 Action){
    AZSMode* Mode=WeakMode.Get();
    if(!Mode) return;
    switch(Action){
     case 1: Mode->ChooseMode(EZSPlay::Competitive); break;
     case 2: Mode->ChooseMode(EZSPlay::FreeRoam); break;
     case 3: Mode->ChooseMode(EZSPlay::Range); break;
     case 4: Mode->CloseMenu(); break;
     case 5: if(WeakPC.IsValid()) WeakPC->ConsoleCommand(TEXT("quit")); break;
     case 6: if(UZSNet* Net=UZSNet::Get(Mode)) Net->Host(true); break;
     case 7: if(UZSNet* Net=UZSNet::Get(Mode)) Net->Join(); break;
     case 8: if(UZSNet* Net=UZSNet::Get(Mode)) Net->Leave(); break;
     case 9: if(UZSNet* Net=UZSNet::Get(Mode)) Net->Host(false); break;
     case 10: if(UZSNet* Net=UZSNet::Get(Mode)) Net->Invite(); break;
     case 11: if(Mode->Player) Mode->Player->ServerSwitchTeam(); Mode->CloseMenu(); break;
     case 12: if(UZSNet* Net=UZSNet::Get(Mode)) Net->Host(true,true); break;
    }
   })
   .CanResume(M->Play!=EZSPlay::None).RP(M->RP).Current(int32(M->Play))
   .Online(UZSNet::IsOnline(M)).Teams(M->IsTeamOnline())
   .NetStatus_Lambda([WeakNet=TWeakObjectPtr<UZSNet>(UZSNet::Get(M))]{return WeakNet.IsValid()?WeakNet->StatusText():FText::GetEmpty();});
  MenuHost=SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(1920.f).HeightOverride(1080.f)[Menu.ToSharedRef()]];
  VP->AddViewportWidgetContent(MenuHost.ToSharedRef(),100);
 }else if(!Want&&Menu.IsValid()){
  CloseMenuWidget();
 }
}

// Buy menu: same idea, shown while AZSMode::bBuyOpen is true (B during the buy phase).
void AZSHudPro::SyncBuy(AZSMode* M){
 APlayerController* PC=GetOwningPlayerController();
 UGameViewportClient* VP=GetWorld()?GetWorld()->GetGameViewport():nullptr;
 if(!PC||!VP) return;
 const bool Want=M&&M->bBuyOpen&&!M->bMenuOpen;
 if(Want&&!Buy.IsValid()){
  Buy=SNew(SZSBuyMenu,TWeakObjectPtr<AZSMode>(M));
  BuyHost=SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(1920.f).HeightOverride(1080.f)[Buy.ToSharedRef()]];
  VP->AddViewportWidgetContent(BuyHost.ToSharedRef(),90);
 }else if(!Want&&Buy.IsValid()){
  VP->RemoveViewportWidgetContent(BuyHost.ToSharedRef());
  Buy.Reset(); BuyHost.Reset();
 }
}

void AZSHudPro::SyncLobby(AZSMode* M){
 APlayerController* PC=GetOwningPlayerController();
 UGameViewportClient* VP=GetWorld()?GetWorld()->GetGameViewport():nullptr;
 if(!PC||!VP) return;
 const AZSNetMatch* Match=M&&M->IsOnline()?AZSNetMatch::Get(M):nullptr;
 const bool Want=Match&&Match->bLobby&&M->Player&&!M->bMenuOpen&&!M->bBuyOpen;
 if(Want&&!Lobby.IsValid()){
  TWeakObjectPtr<AZSMode> WeakMode(M);
  Lobby=SNew(SZSLobby,WeakMode,[WeakMode](int32 Action){
    AZSMode* Mode=WeakMode.Get();
    AZSRunner* Me=Mode?Mode->Player.Get():nullptr;
    if(!Mode||!Me) return;
    switch(Action){
     case 20: Me->ServerPickTeam(1); break;
     case 21: Me->ServerPickTeam(0); break;
     case 22: Me->ServerSetReady(!Me->bReady); break;
     case 23: if(UZSNet* Net=UZSNet::Get(Mode)) Net->Invite(); break;
     case 24: if(UZSNet* Net=UZSNet::Get(Mode)) Net->Leave(); break;
     case 31: Mode->OpenMenu(); break;
     default: if(Action>=25&&Action<=30) Me->ServerLobby(uint8(Action)); break;
    }
   });
  LobbyHost=SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(1920.f).HeightOverride(1080.f)[Lobby.ToSharedRef()]];
  VP->AddViewportWidgetContent(LobbyHost.ToSharedRef(),80);
 }else if(!Want&&Lobby.IsValid()){
  VP->RemoveViewportWidgetContent(LobbyHost.ToSharedRef());
  Lobby.Reset(); LobbyHost.Reset();
 }
}

void AZSHudPro::CloseMenuWidget(){
 if(UGameViewportClient* VP=GetWorld()?GetWorld()->GetGameViewport():nullptr){
  if(MenuHost.IsValid()) VP->RemoveViewportWidgetContent(MenuHost.ToSharedRef());
 }
 Menu.Reset(); MenuHost.Reset();
}

void AZSHudPro::EndPlay(const EEndPlayReason::Type Reason){
 if(Menu.IsValid()) CloseMenuWidget();
 if(Buy.IsValid()){
  if(UGameViewportClient* VP=GetWorld()?GetWorld()->GetGameViewport():nullptr) VP->RemoveViewportWidgetContent(BuyHost.ToSharedRef());
  Buy.Reset(); BuyHost.Reset();
 }
 Super::EndPlay(Reason);
}

// ---------------------------------------------------------------------------------------------
// Body swap (ZSSplit.h)

bool AZSHudPro::ToScreen(const FVector& World,FVector2D& Out) const {
 if(!Canvas||!PlayerOwner||!PlayerOwner->PlayerCameraManager) return false;
 const FVector Cam=PlayerOwner->PlayerCameraManager->GetCameraLocation();
 const FVector Fwd=PlayerOwner->PlayerCameraManager->GetCameraRotation().Vector();
 if(((World-Cam)|Fwd)<=1) return false;
 const FVector P=Canvas->Project(World,false);
 Out=FVector2D(P.X,P.Y);
 return true;
}

namespace {
// Stable pseudo-random 0..1 per streak.
float Hash01(int32 I){uint32 X=uint32(I)*2654435761u; X^=X>>15; X*=2246822519u; X^=X>>13; return (X&0xffff)/65535.f;}
}

// The warp as you see it. Wind-up: the screen edges sink into a violet void and streaks are
// drawn in toward the centre. The jump: a violet flash. Arrival: streaks burst outward and fade.
// A death warp is tinted crimson and says so.
void AZSHudPro::DrawSplitScreen(const FView& V,const AZSRunner* A){
 const UZSSplit* Sp=A?A->Split.Get():nullptr;
 if(!Sp||!Sp->Enabled()) return;
 const FZSSplitRules& R=Sp->Rules;
 const float W=V.W,H=V.H,S=V.S;
 const float Amt=R.WarpAmount();
 const bool bDeath=R.bForced||Sp->SinceDeathWarp<.5f;
 const FLinearColor Void=bDeath?FLinearColor(.5f,.02f,.12f,1):FLinearColor(.16f,.03f,.34f,1);
 const FLinearColor StreakC=bDeath?FLinearColor(1,.35f,.5f,1):FLinearColor(.78f,.55f,1,1);
 auto Edges=[&](FLinearColor C,float Depth){
  const FLinearColor Z=Alpha(C,0);
  HGrad(0,0,W*Depth,H,C,Z);
  HGrad(W*(1-Depth),0,W*Depth,H,Z,C);
  Quad(FVector2D(0,0),FVector2D(W,0),FVector2D(W,H*Depth),FVector2D(0,H*Depth),C,C,Z,Z);
  Quad(FVector2D(0,H*(1-Depth)),FVector2D(W,H*(1-Depth)),FVector2D(W,H),FVector2D(0,H),Z,Z,C,C);
 };
 if(Amt>.001f){
  Edges(Alpha(Void,.85f*Amt),.12f+.3f*Amt);
  const float Diag=FMath::Sqrt(W*W+H*H)*.5f;
  const int32 Count=44;
  for(int32 I=0;I<Count;++I){
   const float Ang=(I+Hash01(I)*.8f)/Count*2*PI, Speed=.6f+.8f*Hash01(I+99);
   const FVector2D Dir(FMath::Cos(Ang),FMath::Sin(Ang));
   float R0,R1;
   if(R.Phase==1){  // pulled in
    const float U=FMath::Clamp(R.PhaseTime/FZSSplitRules::WarpOutSeconds*Speed,0.f,1.f);
    R1=Diag*(1.05f-.55f*U); R0=R1-Diag*(.08f+.25f*U);
   }else{           // thrown out
    const float U=FMath::Clamp(R.PhaseTime/FZSSplitRules::WarpInSeconds*Speed*1.4f,0.f,1.f);
    R0=Diag*(.15f+.9f*U); R1=R0+Diag*.35f*(1-U);
   }
   if(R1<=R0) continue;
   Line(V.CX+Dir.X*R0,V.CY+Dir.Y*R0,V.CX+Dir.X*R1,V.CY+Dir.Y*R1,(1.5f+2.5f*Hash01(I+7))*S,Alpha(StreakC,.65f*Amt),false);
  }
 }
 // The jump itself: a quick flash.
 if(Sp->SinceWarp<.18f){
  const float F=1-Sp->SinceWarp/.18f;
  DrawRect(Alpha(FLinearColor(StreakC.R,StreakC.G,StreakC.B,1),.35f*F*F),0,0,W,H);
 }
 // Death warp banner.
 if(Sp->SinceDeathWarp<2.6f){
  const float T=Sp->SinceDeathWarp, Fade=FMath::Clamp((2.6f-T)/.5f,0.f,1.f)*Ease(T/.2f);
  const float BY=V.CY-150*S, BW=460*S;
  Panel(V.CX-BW/2,BY-24*S,BW,48*S,14*S,FLinearColor(.28f,.03f,.07f,.82f*Fade),Alpha(Red,.7f*Fade),.08f);
  Text(TEXT("BODY 1 DOWN   -   NOW IN BODY 2"),V.CX,BY-4*S,17*S,Alpha(Bone,Fade),EAlign::Centre);
  Text(TEXT("NO SECOND BODY LEFT THIS ROUND"),V.CX,BY+14*S,10*S,Alpha(Red,Fade),EAlign::Centre);
 }
}

// The throw arc while X is held, and body 2's marker (through walls, clamped to the screen edge).
void AZSHudPro::DrawSplitWorld(const FView& V,const AZSRunner* A){
 const UZSSplit* Sp=A?A->Split.Get():nullptr;
 if(!Sp||!Sp->Enabled()) return;
 const float S=V.S;
 const FLinearColor Violet(.68f,.42f,1,1);
 // Arc: dashes that brighten toward the landing, and a ring where body 2 will stand.
 if(Sp->Arc.Num()>1){
  FVector2D Prev; bool bPrev=false;
  for(int32 I=0;I<Sp->Arc.Num();++I){
   FVector2D P; const bool bOk=ToScreen(Sp->Arc[I],P);
   if(bOk&&bPrev&&(I%2==1)) Line(Prev.X,Prev.Y,P.X,P.Y,2.5f*S,Alpha(Violet,.35f+.6f*I/float(Sp->Arc.Num())),true);
   Prev=P; bPrev=bOk;
  }
  if(Sp->bArcLands){
   const float Pulse=.75f+.25f*FMath::Sin(V.T*9);
   FVector2D PrevR; bool bHave=false;
   for(int32 K=0;K<=24;++K){
    const FVector Pt=Sp->ArcLanding+FRotator(0,K*15.f,0).RotateVector(FVector(45,0,2));
    FVector2D P; if(!ToScreen(Pt,P)){bHave=false; continue;}
    if(bHave) Line(PrevR.X,PrevR.Y,P.X,P.Y,2*S,Alpha(Violet,Pulse),false);
    PrevR=P; bHave=true;
   }
   FVector2D Top;
   if(ToScreen(Sp->ArcLanding+FVector(0,0,Sp->StandHalfHeight()*2),Top)){
    FVector2D Base; ToScreen(Sp->ArcLanding,Base);
    Line(Base.X,Base.Y,Top.X,Top.Y,1.5f*S,Alpha(Violet,.5f*Pulse),false);
    Text(TEXT("BODY 2"),Top.X,Top.Y-10*S,11*S,Alpha(Violet,Pulse),EAlign::Centre);
   }
  }else Text(TEXT("NO ROOM TO LAND"),V.CX,V.CY+40*S,12*S,Alpha(Red,.9f),EAlign::Centre);
  Text(TEXT("RELEASE  X  TO THROW"),V.CX,V.CY+62*S,11*S,Alpha(Bone,.75f),EAlign::Centre);
 }
 // Marker over body 2 while it's out.
 const AZSEcho* E=Sp->Echo.Get();
 if(E&&E->IsUp()&&!Sp->IsWarping()){
  const FVector At=E->Feet()+FVector(0,0,Sp->StandHalfHeight()*2+30);
  FVector2D P; const bool bFront=ToScreen(At,P);
  const float M=40*S;
  bool bEdge=!bFront||P.X<M||P.X>V.W-M||P.Y<M||P.Y>V.H-M;
  if(!bFront){
   // Behind you: put it on the bottom edge, on the side it's on.
   const FVector Rel=At-A->GetActorLocation();
   const FRotator Yaw(0,V.Yaw,0);
   const FVector Local=Yaw.UnrotateVector(Rel);
   P=FVector2D(V.CX+FMath::Sign(Local.Y)*V.W*.4f,V.H-M);
  }
  P.X=FMath::Clamp(P.X,M,V.W-M); P.Y=FMath::Clamp(P.Y,M,V.H-M);
  const bool bForming=Sp->Rules.Echo==EZSEcho::Forming;
  const FLinearColor C=bForming?Alpha(Violet,.6f):Violet;
  Diamond(P.X,P.Y,10*S,Alpha(Ink,.85f));
  Diamond(P.X,P.Y,7*S,C);
  Text(TEXT("2"),P.X,P.Y,9*S,Ink,EAlign::Centre,true,0);
  const float Metres=FVector::Dist(E->Feet(),A->GetActorLocation())/100;
  Text(FString::Printf(TEXT("%.0fm"),Metres),P.X,P.Y+18*S,10*S,Alpha(Bone,.8f),EAlign::Centre);
  if(!bEdge){
   const float F=FMath::Clamp(Sp->Rules.EchoHP/float(FZSSplitRules::BodyHealth),0.f,1.f);
   DrawRect(Alpha(Ink,.8f),P.X-20*S,P.Y-20*S,40*S,4*S);
   DrawRect(F>.35f?Violet:Red,P.X-20*S,P.Y-20*S,40*S*F,4*S);
  }
 }
}

// ---------------------------------------------------------------------------------------------
// Online free-for-all

void AZSHudPro::DrawOnline(const FView& V){
 const float S=V.S,X=V.CX,Y=26*S;
 const AZSRunner* Me=Cast<AZSRunner>(GetOwningPawn());
 const AZSNetMatch* Match=AZSNetMatch::Get(this);
 const bool bTeams=Match&&Match->bTeams;
 TArray<const AZSRunner*> All;
 for(TActorIterator<AZSRunner> It(GetWorld());It;++It) All.Add(*It);
 All.Sort([](const AZSRunner& A,const AZSRunner& B){return A.Kills!=B.Kills?A.Kills>B.Kills:A.Deaths<B.Deaths;});
 const UZSNet* Net=UZSNet::Get(this);
 const int32 MyTeam=Me?Me->Team:255;

 if(bTeams){
  // Strip: Blue score | goal | Red score, your side's colour on the left.
  const int32 L=MyTeam==0?0:1, R=1-L;
  const float W=520*S,H=74*S;
  Panel(X-W/2,Y,W,H,18*S,FLinearColor(.045f,.05f,.06f,.88f),Alpha(AZSNetMatch::TeamColor(L),.5f),.08f);
  Text(FString::FromInt(Match->Score[L]),X-W/2+70*S,Y+H*.42f,44*S,AZSNetMatch::TeamColor(L),EAlign::Centre);
  Text(FString::Printf(TEXT("%s  (YOU)"),AZSNetMatch::TeamName(L)),X-W/2+70*S,Y+H*.82f,11*S,Dim,EAlign::Centre);
  Text(FString::FromInt(Match->Score[R]),X+W/2-70*S,Y+H*.42f,44*S,AZSNetMatch::TeamColor(R),EAlign::Centre);
  Text(AZSNetMatch::TeamName(R),X+W/2-70*S,Y+H*.82f,11*S,Dim,EAlign::Centre);
  if(Match->bComp){
   // Competitive: round wins either side; the middle has the clock (or the bomb's fuse).
   const EZSBomb BState=EZSBomb(Match->BombState);
   const bool bPlanted=BState==EZSBomb::Planted&&Match->Phase==AZSNetMatch::PhaseLive;
   const int32 Secs=FMath::CeilToInt(bPlanted?Match->BombFuse:Match->PhaseLeft());
   const FString Clock=FString::Printf(TEXT("%d:%02d"),Secs/60,Secs%60);
   const FString Top=Match->Phase==AZSNetMatch::PhaseBuy?FString::Printf(TEXT("BUY  %s"),*Clock):bPlanted?FString::Printf(TEXT("BOMB  %s"),*Clock):Match->Phase==AZSNetMatch::PhaseOver?FString(TEXT("ROUND OVER")):Clock;
   Text(Top,X,Y+H*.36f,20*S,bPlanted?Red:Bone,EAlign::Centre);
  }else
  Text(FString::Printf(TEXT("FIRST TO %d"),AZSNetMatch::GoalKills),X,Y+H*.38f,18*S,Bone,EAlign::Centre);
  if(Match->bComp&&MyTeam<=1)
   Text(FString::Printf(TEXT("ROUND %d   -   YOU %s   -   FIRST TO %d"),FMath::Max(1,Match->Round),MyTeam==Match->AttackTeam()?TEXT("ATTACK"):TEXT("DEFEND"),FZSEconomy::WinsNeeded),X,Y+H*.76f,10*S,Dim,EAlign::Centre);
  else
  Text(FString::Printf(TEXT("%s   -   TAB SCORES   -   ESC INVITE"),Net?*Net->ServiceName().ToUpper():TEXT("ONLINE")),X,Y+H*.76f,10*S,Dim,EAlign::Centre);
  // Money and buy time, under the strip.
  if(Me){
   const float Left=Me->BuyTimeLeft();
   const FString Line=Left>0&&Me->HP>0?FString::Printf(TEXT("$ %d     B  BUY  %d s"),Me->Credits,FMath::CeilToInt(Left)):FString::Printf(TEXT("$ %d"),Me->Credits);
   Text(Line,X,Y+H+20*S,16*S,Gold,EAlign::Centre);
  }
  // Competitive: what to do with the bomb, the plant or defuse bar, and the round result.
  if(Match->bComp&&Me&&Me->HP>0&&Match->Phase==AZSNetMatch::PhaseLive){
   const EZSBomb BState=EZSBomb(Match->BombState);
   FString Hint;
   if(Match->IsCarrier(Me)) Hint=TEXT("YOU HAVE THE BOMB   -   HOLD E INSIDE SITE A OR B TO PLANT   -   G TO DROP");
   else if(BState==EZSBomb::Planted&&MyTeam!=Match->AttackTeam()) Hint=TEXT("BOMB PLANTED   -   HOLD E AT THE BOMB TO DEFUSE");
   else if(BState==EZSBomb::Dropped&&MyTeam==Match->AttackTeam()) Hint=TEXT("THE BOMB IS DOWN   -   WALK OVER IT TO PICK IT UP");
   if(!Hint.IsEmpty()) Text(Hint,X,V.H-230*S,14*S,Gold,EAlign::Centre);
   if(Match->UsingRunner.Get()==Me){
    const bool bPlanting=BState==EZSBomb::Carried;
    const float P=bPlanting?Match->BombPlant/FZSBomb::PlantSeconds:Match->BombDefuse/FZSBomb::DefuseSeconds;
    const float BW=360*S,BH=14*S,BX=X-BW/2,BY=V.CY+70*S;
    Panel(BX,BY,BW,BH,7*S,FLinearColor(.045f,.05f,.06f,.85f),Alpha(Bone,.2f),.05f);
    Panel(BX,BY,BW*FMath::Clamp(P,0.f,1.f),BH,7*S,Alpha(bPlanting?Red:Teal,.9f),Alpha(bPlanting?Red:Teal,.9f),.05f);
    Text(bPlanting?TEXT("PLANTING"):TEXT("DEFUSING"),X,BY-16*S,14*S,Bone,EAlign::Centre);
   }
  }
  if(Match->bComp&&Match->Phase==AZSNetMatch::PhaseOver&&Match->OverFor<=0&&Match->RoundWinner>=0){
   const bool bWon=Match->RoundWinner==MyTeam;
   const EZSEnd Why=EZSEnd(Match->RoundWhy);
   const TCHAR* How=Why==EZSEnd::Defused?TEXT("BOMB DEFUSED"):Why==EZSEnd::Detonated?TEXT("BOMB DETONATED"):Why==EZSEnd::TimeUp?TEXT("TIME RAN OUT"):TEXT("TEAM ELIMINATED");
   Text(bWon?TEXT("ROUND WON"):TEXT("ROUND LOST"),X,V.CY-70*S,52*S,bWon?Teal:Red,EAlign::Centre);
   Text(FString::Printf(TEXT("%s   -   NEXT ROUND IN %d"),How,FMath::CeilToInt(Match->PhaseLeft())),X,V.CY-22*S,16*S,Bone,EAlign::Centre);
  }
  if(Match->OverFor>0){
   const bool bWon=Match->Winner==MyTeam;
   Text(bWon?TEXT("VICTORY"):TEXT("DEFEAT"),X,V.CY-70*S,64*S,bWon?Teal:Red,EAlign::Centre);
   Text(FString::Printf(TEXT("%s WINS   %d - %d   -   NEW MATCH IN %d"),AZSNetMatch::TeamName(Match->Winner),Match->Score[Match->Winner==1?1:0],Match->Score[Match->Winner==1?0:1],FMath::CeilToInt(Match->OverFor)),
    X,V.CY-14*S,18*S,Bone,EAlign::Centre);
  }
 }else{
  // Free-for-all strip: your kills and deaths either side of the player count.
  const float W=420*S,H=70*S;
  Panel(X-W/2,Y,W,H,18*S,FLinearColor(.045f,.05f,.06f,.88f),Alpha(Teal,.45f),.08f);
  Text(FString::FromInt(Me?Me->Kills:0),X-W/2+60*S,Y+H*.42f,40*S,Teal,EAlign::Centre);
  Text(TEXT("KILLS"),X-W/2+60*S,Y+H*.8f,12*S,Dim,EAlign::Centre);
  Text(FString::FromInt(Me?Me->Deaths:0),X+W/2-60*S,Y+H*.42f,40*S,Red,EAlign::Centre);
  Text(TEXT("DEATHS"),X+W/2-60*S,Y+H*.8f,12*S,Dim,EAlign::Centre);
  Text(FString::Printf(TEXT("%d PLAYING"),All.Num()),X,Y+H*.4f,22*S,Bone,EAlign::Centre);
  Text(FString::Printf(TEXT("%s   -   TAB SCORES"),Net?*Net->ServiceName().ToUpper():TEXT("ONLINE")),X,Y+H*.76f,11*S,Dim,EAlign::Centre);
 }

 // Kill feed, top right, newest at the bottom.
 if(Net){
  const double Now=GetWorld()->GetTimeSeconds();
  float FY=Y;
  for(const UZSNet::FFeed& F:Net->Feed()){
   const float Age=float(Now-F.At);
   if(Age<0||Age>UZSNet::FeedSeconds) continue;
   const float A=FMath::Clamp((float(UZSNet::FeedSeconds)-Age)/.5f,0.f,1.f);
   const FVector2D Size=Measure(F.Line,Font(14*S));
   Panel(V.W-40*S-Size.X-28*S,FY,Size.X+28*S,30*S,10*S,FLinearColor(.045f,.05f,.06f,.8f*A),Alpha(Bone,.12f*A),.05f);
   Text(F.Line,V.W-40*S-14*S,FY+15*S,14*S,Alpha(Bone,A),EAlign::Right);
   FY+=36*S;
  }
 }

 // Team pings: a marker where they point, with what it means, who sent it and how far.
 if(Net&&Canvas){
  const double Now=GetWorld()->GetTimeSeconds();
  const FVector Eye=Me?Me->EyeLocation():FVector::ZeroVector;
  for(const UZSNet::FPing& Pg:Net->Pings()){
   const float Age=float(Now-Pg.Time);
   if(Age<0||Age>UZSNet::PingSeconds) continue;
   const float A=FMath::Clamp((float(UZSNet::PingSeconds)-Age)/.6f,0.f,1.f);
   const FLinearColor C=Pg.Kind==0?Red:Pg.Kind==1?Gold:Teal;
   const FVector P3=Canvas->Project(Pg.At+FVector(0,0,40));
   if(P3.Z<=0) continue;  // behind you
   const float PX=FMath::Clamp(float(P3.X),40*S,V.W-40*S), PY=FMath::Clamp(float(P3.Y),40*S,V.H-40*S);
   const float Pulse=1+.25f*FMath::Max(0.f,1-Age*2);
   Diamond(PX,PY,11*S*Pulse,Alpha(Ink,.85f*A)); Diamond(PX,PY,8*S*Pulse,Alpha(C,A));
   Text(UZSNet::PingName(Pg.Kind),PX,PY-24*S,13*S,Alpha(C,A),EAlign::Centre);
   Text(FString::Printf(TEXT("%s   %d m"),*Pg.Who,int32(FMath::RoundToInt(FVector::Dist(Eye,Pg.At)/100))),PX,PY+22*S,11*S,Alpha(Bone,.8f*A),EAlign::Centre);
  }
 }
 // The ping wheel while Z is held.
 if(Me&&Me->bPingWheel){
  const int32 Pick=Me->PingChoice();
  const float R=120*S;
  struct FOpt {int32 Kind; float DX,DY;};
  const FOpt Opts[]={{0,0,-1},{1,.87f,.5f},{2,-.87f,.5f}};
  Diamond(V.CX,V.CY,6*S,Alpha(Bone,.6f));
  for(const FOpt& O:Opts){
   const bool bOn=Pick==O.Kind;
   const FLinearColor C=O.Kind==0?Red:O.Kind==1?Gold:Teal;
   const float OX=V.CX+O.DX*R, OY=V.CY+O.DY*R, PW=170*S, PH=44*S;
   Panel(OX-PW/2,OY-PH/2,PW,PH,12*S,FLinearColor(.045f,.05f,.06f,bOn?.95f:.75f),Alpha(C,bOn?.95f:.35f),.06f);
   Text(UZSNet::PingName(uint8(O.Kind)),OX,OY,15*S,bOn?C:Bone,EAlign::Centre);
  }
  Text(TEXT("MOVE THE MOUSE TO A CHOICE   -   LET GO OF Z TO PING"),V.CX,V.CY+R+60*S,12*S,Dim,EAlign::Centre);
 }

 // Down: who you're watching and the respawn notice.
 if(Me&&Me->HP<=0&&!(Match&&Match->OverFor>0)){
  Text(TEXT("ELIMINATED"),X,V.H-190*S,40*S,Red,EAlign::Centre);
  Text(Match&&Match->bComp?TEXT("BACK NEXT ROUND   -   CLICK TO WATCH SOMEONE ELSE"):TEXT("RESPAWNING IN A MOMENT   -   CLICK TO WATCH SOMEONE ELSE"),X,V.H-150*S,14*S,Dim,EAlign::Centre);
 }

 // Scoreboard while Tab is held: one column per team (or one list in free-for-all).
 if(PlayerOwner&&PlayerOwner->IsInputKeyDown(EKeys::Tab)){
  auto Board=[&](float BX,float BW,const FString& Title,FLinearColor Accent,const TArray<const AZSRunner*>& Rows,int32 Bots){
   const float Row=40*S,BH=96*S+Row*(Rows.Num()+(Bots>0?1:0)),BY=V.CY-BH/2;
   Panel(BX,BY,BW,BH,18*S,FLinearColor(.04f,.045f,.055f,.92f),Alpha(Accent,.4f),.08f);
   Text(Title,BX+26*S,BY+32*S,20*S,Accent);
   Text(TEXT("K"),BX+BW-130*S,BY+32*S,15*S,Dim,EAlign::Centre);
   Text(TEXT("D"),BX+BW-60*S,BY+32*S,15*S,Dim,EAlign::Centre);
   for(int32 I=0;I<Rows.Num();++I){
    const AZSRunner* R=Rows[I];
    const float RY=BY+70*S+I*Row;
    const bool bMe=R==Me;
    if(bMe) Panel(BX+12*S,RY,BW-24*S,Row-6*S,10*S,Alpha(Accent,.16f),Alpha(Accent,.5f),.04f);
    Text(FString::Printf(TEXT("%s%s"),*R->NetName(),bMe?TEXT("  (YOU)"):TEXT("")),BX+26*S,RY+Row*.42f,16*S,R->HP>0?Bone:Alpha(Bone,.45f),EAlign::Left,bMe);
    Text(FString::FromInt(R->Kills),BX+BW-130*S,RY+Row*.42f,17*S,Bone,EAlign::Centre);
    Text(FString::FromInt(R->Deaths),BX+BW-60*S,RY+Row*.42f,17*S,Dim,EAlign::Centre);
   }
   if(Bots>0) Text(FString::Printf(TEXT("+ %d BOT%s"),Bots,Bots>1?TEXT("S"):TEXT("")),BX+26*S,BY+70*S+Rows.Num()*Row+Row*.42f,14*S,Dim);
  };
  if(bTeams){
   TArray<const AZSRunner*> Side[2];
   for(const AZSRunner* R:All) if(R->Team<=1) Side[R->Team].Add(R);
   int32 Bots[2]={0,0};
   for(const FZSBotNet& B:Match->Bots) if(B.Life>=0) ++Bots[B.Index>=ZSArena::SentinelCount?1:0];
   const float BW=440*S,Gap=24*S;
   const int32 L=MyTeam==0?0:1;
   Board(X-Gap/2-BW,BW,FString::Printf(TEXT("%s   %d"),AZSNetMatch::TeamName(L),Match->Score[L]),AZSNetMatch::TeamColor(L),Side[L],Bots[L]);
   Board(X+Gap/2,BW,FString::Printf(TEXT("%s   %d"),AZSNetMatch::TeamName(1-L),Match->Score[1-L]),AZSNetMatch::TeamColor(1-L),Side[1-L],Bots[1-L]);
  }else Board(X-310*S,620*S,TEXT("SCOREBOARD"),Teal,All,0);
 }
}
