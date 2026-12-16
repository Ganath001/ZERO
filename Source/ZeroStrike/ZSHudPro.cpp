#include "ZSHudPro.h"
#include "ZSVfxRules.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"

#include "ZSMode.h"
#include "ZSRunner.h"
#include "ZSSplit.h"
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
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SWeakWidget.h"

static TAutoConsoleVariable<int32> CVarCrosshair(TEXT("zs.ui.Crosshair"),0,
 TEXT("Crosshair colour: 0 white, 1 cyan, 2 yellow, 3 red."));

namespace {
// Palette. Ink panels, bone text, teal for you, red for them, the game's own gold for the
// objective and power, amber for emergency lighting.
const FLinearColor Ink(.018f,.032f,.048f,.82f);
const FLinearColor InkSoft(.018f,.032f,.048f,.0f);
const FLinearColor Bone(.93f,.91f,.87f,1);
const FLinearColor Dim(.93f,.91f,.87f,.45f);
const FLinearColor Red(1,.27f,.33f,1);
const FLinearColor Teal(.2f,.95f,.78f,1);
const FLinearColor Gold(1,.48f,.09f,1);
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

void AZSHudPro::Panel(float X,float Y,float W,float H,float Skew,FLinearColor Top,FLinearColor Bottom){
 // Skew kept for old call sites. Zero (every current call) draws a rounded glass card.
 if(FMath::Abs(Skew)>.5f){
  Quad(FVector2D(X+FMath::Max(Skew,0.f),Y),FVector2D(X+W+FMath::Max(Skew,0.f),Y),
       FVector2D(X+W+FMath::Max(-Skew,0.f),Y+H),FVector2D(X+FMath::Max(-Skew,0.f),Y+H),Top,Top,Bottom,Bottom);
  return;
 }
 const float R=FMath::Clamp(FMath::Min(W,H)*.28f,4.f,16.f);
 const FLinearColor Mid=FMath::Lerp(Top,Bottom,.5f);
 DrawRect(Mid,X+R,Y,W-2*R,H);
 DrawRect(Mid,X,Y+R,R,H-2*R);
 DrawRect(Mid,X+W-R,Y+R,R,H-2*R);
 Ring(X+R,Y+R,0,R,1.5f*PI,.25f,Mid,12);
 Ring(X+W-R,Y+R,0,R,0,.25f,Mid,12);
 Ring(X+W-R,Y+H-R,0,R,.5f*PI,.25f,Mid,12);
 Ring(X+R,Y+H-R,0,R,PI,.25f,Mid,12);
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

// Fully rounded bar. Width can be shorter than height; it collapses to a circle.
void AZSHudPro::Pill(float X,float Y,float W,float H,FLinearColor C){
 if(W<1.f||H<1.f||C.A<=.001f) return;
 const float R=FMath::Min(H,W)*.5f;
 if(W<=H+1.f){Ring(X+W*.5f,Y+H*.5f,0,R,0,1,C,16); return;}
 DrawRect(C,X+R,Y,W-2*R,H);
 Ring(X+R,Y+R,0,R,PI,.5f,C,14);        // left cap: down -> left -> up
 Ring(X+W-R,Y+R,0,R,0,.5f,C,14);       // right cap: up -> right -> down
}

void AZSHudPro::Frame(float X,float Y,float W,float H,float T,FLinearColor C){
 const float R=FMath::Clamp(FMath::Min(W,H)*.28f,4.f,16.f);
 // Straight runs, then quarter arcs on the corners so the outline matches Panel.
 Line(X+R,Y+T*.5f,X+W-R,Y+T*.5f,T,C,false);
 Line(X+R,Y+H-T*.5f,X+W-R,Y+H-T*.5f,T,C,false);
 Line(X+T*.5f,Y+R,X+T*.5f,Y+H-R,T,C,false);
 Line(X+W-T*.5f,Y+R,X+W-T*.5f,Y+H-R,T,C,false);
 Ring(X+R,Y+R,R-T,R,1.5f*PI,.25f,C,10);
 Ring(X+W-R,Y+R,R-T,R,0,.25f,C,10);
 Ring(X+W-R,Y+H-R,R-T,R,.5f*PI,.25f,C,10);
 Ring(X+R,Y+H-R,R-T,R,PI,.25f,C,10);
}

float AZSHudPro::KeyCap(const FString& Key,float X,float Y,float Size,bool Lit){
 // X, Y is the cap's centre. A pill, not a square key.
 const FSlateFontInfo F=Font(Size*.55f);
 const float W=FMath::Max(Size,(float)Measure(Key,F).X+Size*.7f);
 Pill(X-W/2,Y-Size/2,W,Size,Alpha(Ink,Lit?.95f:.55f));
 Frame(X-W/2,Y-Size/2,W,Size,FMath::Max(1.f,Size*.08f),Lit?Alpha(Bone,.7f):Alpha(Bone,.25f));
 Text(Key,X,Y-Size*.04f,Size*.55f,Lit?Bone:Dim,EAlign::Centre,true,0);
 return W;
}

void AZSHudPro::Line(float X0,float Y0,float X1,float Y1,float T,FLinearColor C,bool Outline){
 if(Outline) DrawLine(X0,Y0,X1,Y1,FLinearColor(0,0,0,.55f*C.A),T+2);
 DrawLine(X0,Y0,X1,Y1,C,T);
}

// ---------------------------------------------------------------------------------------------
// Frame

void AZSHudPro::DrawHUD(){
 Super::DrawHUD();
 if(!Canvas||!Roboto) return;
 auto* A=Cast<AZSRunner>(GetOwningPawn());
 auto* M=GetWorld()?GetWorld()->GetAuthGameMode<AZSMode>():nullptr;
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
 V.S=FMath::Clamp(V.H/1080.f,.6f,2.5f);
 V.Dt=FMath::Min(GetWorld()->GetDeltaSeconds(),.1f); V.T=GetWorld()->GetTimeSeconds();
 V.Warmup=M->Warmup; V.Live=M->IsRoundLive(); V.Result=M->IsShowingResult();
 V.Clock=M->Clock; V.Left=M->Left; V.Total=M->Sentinels.Num(); V.RP=M->RP;
 V.Attempts=M->Attempts; V.Contacts=M->Contacts;
 V.HP=A->HP; V.Slot=FMath::Clamp(A->Weapon(),0,ZSWeapons::Count-1);  // weapon id in hand
 V.Mag=A->Rounds[FMath::Clamp(A->Slot,0,1)]; V.Capacity=FMath::Max(1,ZSWeapons::List[V.Slot].Capacity);
 V.Smokes=A->Smokes; V.Flashes=A->Flashes; V.UtilityWait=A->UtilityWait; V.FreeUtility=M->Play!=EZSPlay::Competitive;
 V.Loading=A->Loading; V.DashWait=A->DashWait; V.Cool=A->Cool; V.HitFlash=A->HitFlash; V.HurtFlash=A->HurtFlash;
 V.Speed=A->GetVelocity().Size2D(); V.Spread=A->Spread; V.Loc=A->GetActorLocation();
 if(APlayerController* PC=GetOwningPlayerController()) V.Yaw=PC->GetControlRotation().Yaw;
 ReadEconomy(V,M,A);
 ReadOptional(V,M,A);
 ReadBomb(V,M);
 V.MenuOpen=M->bMenuOpen; V.Play=uint8(M->Play); V.ModeAge=M->ModeAge; V.MenuAge=M->MenuAge; V.RangeKills=M->RangeKills;

 Track(V,M,A);
 SplitOf=A->Split.Get();
 SyncMenu(M);
 SyncBuy(M);
 if(V.MenuOpen) return;  // the Slate menu covers the screen
 DrawVignettes(V);
 DrawSplitScreen(V,A);
 DrawSplitWorld(V,A);
 DrawMinimap(V,M);
 DrawTopStrip(V);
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
 if(FpsTime>=.5f){FpsShown=FpsFrames/FpsTime; MsShown=1000.f*FpsTime/FpsFrames; FpsTime=0; FpsFrames=0;}
 const FLinearColor C=FpsShown>=110?Teal:FpsShown>=55?Bone:Red;
 Text(FString::Printf(TEXT("%d FPS   %.1f MS"),FMath::RoundToInt(FpsShown),MsShown),22*V.S,248*V.S,12*V.S,C,EAlign::Left,true);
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
  if(Down&&!WasDown[I]&&V.Play!=2){  // Free Roam hides the bots, which isn't a kill
   FFeed F; F.Victim=V.Play==3?FString::Printf(TEXT("TARGET %02d"),I+1):FString::Printf(TEXT("SENTINEL %02d"),I+1); F.Weapon=ZSWeapons::List[V.Slot].Name;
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
// Top: round clock, score wings, enemy pips, phase line

void AZSHudPro::DrawTopStrip(const FView& V){
 const float S=V.S,X=V.CX,Y=14*S,BoxW=150*S,BoxH=58*S,WingW=200*S,WingH=46*S,WY=Y+4*S;

 // Wings: you (teal) on the left, the sentinels (red) on the right.
 HGrad(X-BoxW/2-WingW-6*S,WY,WingW,WingH,Alpha(Ink,0),Alpha(Ink,.75f));
 HGrad(X-BoxW/2-WingW-6*S,WY+WingH-3*S,WingW,3*S,Alpha(Teal,0),Teal);
 HGrad(X+BoxW/2+6*S,WY,WingW,WingH,Alpha(Ink,.75f),Alpha(Ink,0));
 HGrad(X+BoxW/2+6*S,WY+WingH-3*S,WingW,3*S,Red,Alpha(Red,0));

 const float MidY=WY+WingH/2-1*S;
 const bool Comp=V.Play==1;
 if(V.Play==3){
  Text(TEXT("ELIMS"),X-BoxW/2-34*S,MidY-11*S,11*S,Dim,EAlign::Centre);
  Text(FString::FromInt(V.RangeKills),X-BoxW/2-34*S,MidY+7*S,24*S,Teal,EAlign::Centre);
  Text(TEXT("ACCURACY"),X+BoxW/2+44*S,MidY-11*S,11*S,Dim,EAlign::Centre);
  Text(FString::Printf(TEXT("%d%%"),100*V.Contacts/FMath::Max(V.Attempts,1)),X+BoxW/2+44*S,MidY+7*S,24*S,Gold,EAlign::Centre);
  Text(TEXT("HITS"),X+BoxW/2+120*S,MidY-11*S,11*S,Dim,EAlign::Centre);
  Text(FString::Printf(TEXT("%d/%d"),V.Contacts,V.Attempts),X+BoxW/2+120*S,MidY+7*S,18*S,Bone,EAlign::Centre);
 }else if(V.Play==2){
  Text(V.Left>0?TEXT("VEIL"):TEXT("RESPAWNING"),X+BoxW/2+90*S,MidY,15*S,Dim,EAlign::Centre);
 }else if(V.HasDrill){
  Text(FString::FromInt(V.Wins),X-BoxW/2-30*S,MidY,38*S,Teal,EAlign::Centre);
  Text(FString::FromInt(V.Losses),X+BoxW/2+30*S,MidY,38*S,Red,EAlign::Centre);
 }else{
  Text(TEXT("RP"),X-BoxW/2-30*S,MidY-10*S,12*S,Dim,EAlign::Centre);
  Text(FString::FromInt(V.RP),X-BoxW/2-30*S,MidY+8*S,22*S,Teal,EAlign::Centre);
  Text(FString::FromInt(V.Left),X+BoxW/2+30*S,MidY,38*S,Red,EAlign::Centre);
 }
 // Your pip, filled by health.
 const float YouX=X-BoxW/2-82*S;
 if(Comp||V.Play==2){
 Diamond(YouX,MidY,13*S,Alpha(Ink,.9f));
 Diamond(YouX,MidY,11*S,Alpha(Teal,V.HP>0?.25f:.08f));
 Diamond(YouX,MidY,11*S*FMath::Sqrt(FMath::Clamp(ShownHP/100.f,0.f,1.f)),V.HP>0?Teal:Alpha(Dim,.3f));
 Text(TEXT("YOU"),YouX-24*S,MidY,13*S,Bone,EAlign::Right);
 }
 // Enemy pips: solid while up, hollow with a slash when down.
 for(int32 I=0;I<(Comp?V.Total:0);++I){
  const float PX=X+BoxW/2+66*S+I*25*S;
  const bool Up=I<WasDown.Num()?!WasDown[I]:true;
  Diamond(PX,MidY,10*S,Alpha(Ink,.9f));
  if(Up) Diamond(PX,MidY,8*S,Red);
  else{Diamond(PX,MidY,8*S,Alpha(Red,.15f)); Line(PX-6*S,MidY+6*S,PX+6*S,MidY-6*S,1.5f*S,Alpha(Bone,.6f),false);}
 }

 // Clock box.
 Panel(X-BoxW/2,Y,BoxW,BoxH,0,FLinearColor(.03f,.05f,.075f,.92f),FLinearColor(.01f,.02f,.03f,.92f));
 FString Big,Small; FLinearColor BigC=Bone,Accent=Bone;
 if(V.Play==2){Big=TEXT("FREE ROAM"); Small=TEXT("ESC  MENU"); Accent=Teal;}
 else if(V.Play==3){Big=TEXT("RANGE"); Small=TEXT("ESC  MENU"); Accent=Gold;}
 else if(V.Warmup){Big=TEXT("PRACTICE"); Small=V.MatchDone?(V.Wins>V.Losses?TEXT("MATCH WON"):TEXT("MATCH LOST")):TEXT("WARM UP");}
 else if(V.Buy>0){Big=FString::Printf(TEXT("0:%02d"),FMath::CeilToInt(V.Buy)); Small=TEXT("BUY PHASE"); BigC=Gold; Accent=Gold;}
 else if(V.Planted&&!V.Result){
  // The fuse replaces the round clock; it pulses faster as it runs down.
  Big=V.Link>=10?FString::Printf(TEXT("%d"),FMath::CeilToInt(V.Link)):FString::Printf(TEXT("%.1f"),V.Link);
  Small=FString::Printf(TEXT("BOMB  SITE %s"),SiteName(V.Site));
  const float P=.5f+.5f*FMath::Cos(V.T*(V.Link<10?14:6)); BigC=FMath::Lerp(Red,Bone,P*.3f); Accent=Red;
 }
 else if(V.Result){Big=TEXT("--:--"); Small=TEXT("ROUND OVER");}
 else{
  const int32 C=FMath::CeilToInt(V.Clock);
  Big=FString::Printf(TEXT("%d:%02d"),C/60,C%60);
  Small=RoundNumber>0?FString::Printf(TEXT("ROUND %d"),V.HasDrill?V.Wins+V.Losses+1:RoundNumber):TEXT("ROUND");
  if(V.Clock<=10){const float P=.5f+.5f*FMath::Cos(V.T*8); BigC=FMath::Lerp(Red,Bone,P*.35f); Accent=Red;}
 }
 Text(Big,X,Y+BoxH*.42f,(V.Warmup||V.Play==2||V.Play==3)?22*S:32*S,BigC,EAlign::Centre);
 Text(Small,X,Y+BoxH*.82f,11*S,Alpha(Accent,.75f),EAlign::Centre);
 DrawRect(Accent,X-BoxW/2,Y+BoxH-2*S,BoxW,2*S);
 // Spike-style link ring around the clock while the uplink counts down (12 s, FZSDrill).
 if(V.Planted&&!V.Result) Ring(X,Y+BoxH*.42f,33*S,36*S,0,V.Link/FZSBomb::FuseSeconds,Alpha(Red,.8f));

 // Objective line under the strip during a live round.
 if(V.Live&&!V.Planted){
  const FString Goal=!V.HasDrill?FString(TEXT("ELIMINATE ALL SENTINELS"))
   :!V.Attack?FString(TEXT("DEFEND A AND B   -   STOP THE PLANT OR ELIMINATE THEM"))
   :V.Carrying?FString(TEXT("YOU HAVE THE BOMB   -   PLANT ON A / B   (G DROP)"))
   :V.Dropped?FString(TEXT("BOMB DROPPED   -   WALK OVER IT TO PICK IT UP"))
   :FString(TEXT("PLANT THE BOMB ON A / B   OR   ELIMINATE ALL SENTINELS"));
  Text(Goal,X,Y+BoxH+16*S,12*S,Alpha(V.Dropped&&V.Attack?Amber:Bone,.75f),EAlign::Centre);
 }else if(V.Live&&V.Planted){
  const float P=.6f+.4f*FMath::Sin(V.T*10);
  const FString Goal=!V.Attack
   ?(V.YouDefuse?FString::Printf(TEXT("DEFUSING   %.1f / %.0f"),V.Defuse,FZSBomb::DefuseSeconds)
     :FString::Printf(TEXT("BOMB PLANTED ON %s   -   DEFUSE IT"),SiteName(V.Site)))
   :V.Defusing?FString::Printf(TEXT("DEFUSING   -   STOP THEM   %.1f / %.0f"),V.Defuse,FZSBomb::DefuseSeconds)
   :FString::Printf(TEXT("BOMB PLANTED ON %s   -   DEFEND IT"),SiteName(V.Site));
  Text(Goal,X,Y+BoxH+16*S,13*S,Alpha(Red,V.Defusing?P:.9f),EAlign::Centre);
  // Defuse bar with the half-way checkpoint tick.
  if(V.Defuse>0){
   const float BW=220*S, BY=Y+BoxH+30*S;
   DrawRect(Alpha(Ink,.8f),X-BW/2,BY,BW,5*S);
   DrawRect(Alpha(V.Defusing?Red:Dim,1),X-BW/2,BY,BW*V.Defuse/FZSBomb::DefuseSeconds,5*S);
   DrawRect(Alpha(Bone,V.HalfDefused?1.f:.5f),X-1*S,BY-3*S,2*S,11*S);
  }
 }
}

// ---------------------------------------------------------------------------------------------
// Minimap: Stillpoint from its layout data, north up, spotted enemies only

void AZSHudPro::DrawMinimap(const FView& V,const AZSMode* M){
 using namespace ZSStillpointLayout;
 if(V.Play==3) return;  // the Range is off the Stillpoint map
 const float S=V.S,BX=22*S,BY=22*S,BW=270*S,BH=212*S,Pad=10*S;
 const float MinX=45,MinY=45,MaxX=1085,MaxY=850;
 const float K=FMath::Min((BW-2*Pad)/(MaxX-MinX),(BH-2*Pad)/(MaxY-MinY));
 const float OX=BX+(BW-(MaxX-MinX)*K)/2-MinX*K, OY=BY+(BH-(MaxY-MinY)*K)/2-MinY*K;
 auto P=[&](FPx Q){return FVector2D(OX+Q.X*K,OY+Q.Y*K);};
 auto PV=[&](const FVector2D& Q){return FVector2D(OX+Q.X*K,OY+Q.Y*K);};

 Panel(BX,BY,BW,BH,0,FLinearColor(.02f,.035f,.05f,.78f),FLinearColor(.01f,.02f,.03f,.7f));
 Frame(BX,BY,BW,BH,1*S,Alpha(Bone,.18f));
 DrawRect(Teal,BX,BY,26*S,2*S); DrawRect(Teal,BX,BY,2*S,26*S);

 // Sites: filled octagons (convex, so a fan works) with letters.
 auto Site=[&](const FPx* Pts,int32 N,FPx Letter,const TCHAR* L){
  const FVector2D C=P(Letter);
  for(int32 I=0;I<N;++I){
   const FVector2D A0=P(Pts[I]),A1=P(Pts[(I+1)%N]);
   Quad(C,A0,A1,A1,Alpha(Gold,.16f),Alpha(Gold,.16f),Alpha(Gold,.16f),Alpha(Gold,.16f));
   DrawLine(A0.X,A0.Y,A1.X,A1.Y,Alpha(Gold,.65f),1.2f*S);
  }
  Text(L,C.X,C.Y,16*S,Alpha(Gold,.9f),EAlign::Centre);
 };
 Site(SiteA,(int32)UE_ARRAY_COUNT(SiteA),LetterA,TEXT("A"));
 Site(SiteB,(int32)UE_ARRAY_COUNT(SiteB),LetterB,TEXT("B"));

 for(const FBlock& B:Blocks){
  const FVector2D A0=P({B.L,B.T}),A1=P({B.R,B.B});
  DrawRect(Alpha(Bone,B.H>1.5f?.32f:.18f),A0.X,A0.Y,A1.X-A0.X,A1.Y-A0.Y);
 }
 for(const FZSPoly& W:Walls){
  for(int32 I=0;I<W.N-(W.Closed?0:1);++I){
   const FVector2D A0=P(W.P[I]),A1=P(W.P[(I+1)%W.N]);
   DrawLine(A0.X,A0.Y,A1.X,A1.Y,Alpha(Bone,.6f),1.5f*S);
  }
 }
 for(const auto& Bar:Barriers){
  const FVector2D A0=P(Bar[0]),A1=P(Bar[1]);
  DrawLine(A0.X,A0.Y,A1.X,A1.Y,FLinearColor(.25f,.6f,1,.8f),1.5f*S);
 }
 Text(TEXT("ATK"),P(SpawnAttack).X,P(SpawnAttack).Y,10*S,Alpha(Teal,.7f),EAlign::Centre,true,0);
 Text(TEXT("DEF"),P(SpawnDefend).X,P(SpawnDefend).Y,10*S,Alpha(Red,.7f),EAlign::Centre,true,0);
 // Breakers: gold ticks, brighter when in reach.
 for(int32 I=0;I<(int32)UE_ARRAY_COUNT(Breakers);++I){
  const FVector2D Q=P(Breakers[I].At);
  Diamond(Q.X,Q.Y,(I==NearBreaker?4.5f:3)*S,Alpha(Amber,I==NearBreaker?1:.55f));
 }

 // Spotted sentinels.
 for(int32 I=0;I<M->Sentinels.Num()&&I<Spotted.Num();++I){
  if(Spotted[I]<=0||!M->Sentinels[I]) continue;
  const FVector2D Q=PV(WorldToPx(M->Sentinels[I]->GetActorLocation()));
  const float A=FMath::Min(1.f,Spotted[I]/.5f);
  Diamond(Q.X,Q.Y,5.5f*S,Alpha(Black,.7f*A));
  Diamond(Q.X,Q.Y,4*S,Alpha(Red,A));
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

 // You: a view cone and an arrow. World yaw 0 faces +X, which is pixel up.
 const FVector2D Me=PV(WorldToPx(V.Loc));
 const float Yaw=FMath::DegreesToRadians(V.Yaw);
 auto Dir=[&](float R){return FVector2D(FMath::Sin(R),-FMath::Cos(R));};
 const FVector2D L=Me+Dir(Yaw-.6f)*34*S, R=Me+Dir(Yaw+.6f)*34*S;
 Quad(Me,L,R,R,Alpha(Teal,.28f),Alpha(Teal,0),Alpha(Teal,0),Alpha(Teal,0));
 const FVector2D Tip=Me+Dir(Yaw)*8*S, BL=Me+Dir(Yaw+2.5f)*6*S, BR=Me+Dir(Yaw-2.5f)*6*S, Notch=Me-Dir(Yaw)*2*S;
 Quad(Tip,BR,Notch,BL,Black,Black,Black,Black);  // shadow pass, slightly fatter below
 const FVector2D Tip2=Me+Dir(Yaw)*6.5f*S, BL2=Me+Dir(Yaw+2.5f)*4.8f*S, BR2=Me+Dir(Yaw-2.5f)*4.8f*S;
 Quad(Tip2,BR2,Notch,BL2,Teal,Teal,Teal,Teal);

 Text(TEXT("STILLPOINT"),BX+8*S,BY+BH+11*S,11*S,Alpha(Bone,.55f));
 if(bDark) Text(TEXT("POWER OUT"),BX+BW-8*S,BY+BH+11*S,11*S,Amber,EAlign::Right);
}

// ---------------------------------------------------------------------------------------------
// Kill feed, top right

void AZSHudPro::DrawKillFeed(const FView& V){
 const float S=V.S,Right=V.W-22*S,RowH=30*S;
 for(int32 I=0;I<Feed.Num();++I){
  const FFeed& F=Feed[I];
  const float In=Ease(F.Age/.18f), Out=1-FMath::Clamp((F.Age-5.4f)/.6f,0.f,1.f), A=In*Out;
  const float Y=22*S+I*(RowH+5*S);
  const FSlateFontInfo FF=Font(14*S);
  const float WV=Measure(F.Victim,FF).X, WW=Measure(F.Weapon,Font(11*S,false)).X, WY=Measure(TEXT("YOU"),FF).X;
  const float Wd=WV+WW+WY+70*S, X=Right-Wd+(1-In)*40*S;
  HGrad(X,Y,Wd,RowH,Alpha(Ink,.15f*A),Alpha(Ink,.85f*A));
  if(I==0&&F.Age<1.2f) Frame(X,Y,Wd,RowH,1*S,Alpha(Red,(1-F.Age/1.2f)*A));
  DrawRect(Alpha(Red,A),X+Wd-3*S,Y,3*S,RowH);
  float CX=X+12*S;
  CX+=Text(TEXT("YOU"),CX,Y+RowH/2,14*S,Alpha(Teal,A)).X+12*S;
  // Small weapon glyph: a bar and grip.
  DrawRect(Alpha(Bone,.8f*A),CX,Y+RowH/2-2*S,16*S,4*S); DrawRect(Alpha(Bone,.8f*A),CX+4*S,Y+RowH/2+2*S,3*S,5*S);
  CX+=22*S;
  CX+=Text(F.Weapon,CX,Y+RowH/2,11*S,Alpha(Dim,A),EAlign::Left,false).X+12*S;
  Text(F.Victim,CX,Y+RowH/2,14*S,Alpha(Red,A));
 }
}

// ---------------------------------------------------------------------------------------------
// Bottom left: health and shield

void AZSHudPro::DrawVitals(const FView& V){
 const float S=V.S,X=22*S,Y=V.H-104*S,W=330*S,H=78*S;
 Panel(X,Y,W,H,0,Alpha(Ink,.82f),Alpha(Ink,.62f));
 DrawRect(Teal,X+10*S,Y+14*S,3*S,H-28*S);

 const bool Low=V.HP<35;
 const FLinearColor HC=V.HP<=0?Dim:Low?Red:Bone;
 Text(FString::FromInt(FMath::Max(0,V.HP)),X+62*S,Y+H*.5f,50*S,HC,EAlign::Centre);

 const float BX=X+122*S,BW=190*S;
 Text(V.Shield>0?FString::Printf(TEXT("SHIELD  %d"),V.Shield):FString(TEXT("NO SHIELD")),BX,Y+18*S,11*S,V.Shield>0?FLinearColor(.45f,.75f,1,1):Dim);
 Pill(BX,Y+29*S,BW,6*S,Alpha(Bone,.12f));
 if(V.Shield>0) Pill(BX,Y+29*S,BW*FMath::Clamp(V.Shield/50.f,0.f,1.f),6*S,FLinearColor(.45f,.75f,1,1));
 const float HY=Y+42*S,HH=12*S;
 Pill(BX,HY,BW,HH,Alpha(Bone,.12f));
 Pill(BX,HY,BW*FMath::Clamp(TrailHP/100.f,0.f,1.f),HH,Alpha(Bone,.4f));
 const float Fill=BW*FMath::Clamp(ShownHP/100.f,0.f,1.f);
 Pill(BX,HY,Fill,HH,Low?Red:Bone);
 Text(TEXT("HEALTH"),BX,Y+H-12*S,11*S,Dim,EAlign::Left,false);
 if(V.HasDrill) Text(FString::Printf(TEXT("$ %d"),V.Credits),BX+BW,Y+H-12*S,12*S,Gold,EAlign::Right);
}

// ---------------------------------------------------------------------------------------------
// Bottom centre: abilities (dash, breaker)

void AZSHudPro::DrawAbilities(const FView& V){
 const float S=V.S,Size=58*S,Y=V.H-92*S,Gap=12*S;
 auto Card=[&](float X,const TCHAR* Key,const TCHAR* Name,float Cooldown,float Total,bool Usable,FLinearColor C,int32 Icon,float Flash=0){
  const bool Ready=Cooldown<=0&&Usable;
  Panel(X,Y,Size,Size,0,Alpha(Ink,.92f),Alpha(Ink,.7f));
  Frame(X,Y,Size,Size,1.5f*S,Ready?Alpha(C,.9f):Alpha(Bone,.2f));
  if(Cooldown>0){
   const float F=FMath::Clamp(Cooldown/Total,0.f,1.f);
   DrawRect(Alpha(Bone,.12f),X,Y+Size*(1-F),Size,Size*F);
  }
  const float MX=X+Size/2,MY=Y+Size/2;
  const FLinearColor IC=Ready?C:Alpha(Bone,.35f);
  if(Icon==0){  // dash: double chevron
   for(int32 K=0;K<2;++K){
    const float O=(K*12-6)*S;
    Line(MX+O-6*S,MY-10*S,MX+O+4*S,MY,3*S,IC,false); Line(MX+O+4*S,MY,MX+O-6*S,MY+10*S,3*S,IC,false);
   }
  }else if(Icon==2){  // body 2: two figures, the second one ghosted
   for(int32 K=0;K<2;++K){
    const float O=(K?7:-7)*S;
    const FLinearColor FC=K?IC:Alpha(IC,.45f);
    Diamond(MX+O,MY-11*S,4.5f*S,FC);
    DrawRect(FC,MX+O-4*S,MY-5*S,8*S,13*S);
    DrawRect(FC,MX+O-4*S,MY+9*S,3*S,8*S); DrawRect(FC,MX+O+1*S,MY+9*S,3*S,8*S);
   }
  }else if(Icon==3){  // smoke: a billow of three puffs
   Ring(MX-7*S,MY+4*S,0,7*S,0,1,IC,20); Ring(MX+7*S,MY+4*S,0,7*S,0,1,IC,20); Ring(MX,MY-5*S,0,9*S,0,1,IC,20);
  }else if(Icon==4){  // flash: a burst
   for(int32 K=0;K<8;++K){
    const float A=K*PI/4, L=(K%2?9.f:15.f)*S;
    Line(MX+FMath::Cos(A)*4*S,MY+FMath::Sin(A)*4*S,MX+FMath::Cos(A)*L,MY+FMath::Sin(A)*L,2.5f*S,IC,false);
   }
   Ring(MX,MY,0,4*S,0,1,IC,16);
  }else{        // breaker: lightning bolt
   Line(MX+4*S,MY-14*S,MX-5*S,MY+1*S,3*S,IC,false); Line(MX-5*S,MY+1*S,MX+5*S,MY-1*S,3*S,IC,false);
   Line(MX+5*S,MY-1*S,MX-4*S,MY+14*S,3*S,IC,false);
  }
  if(Cooldown>0) Text(FString::Printf(TEXT("%.1f"),Cooldown),MX,MY,18*S,Bone,EAlign::Centre);
  if(Ready&&Icon==0) DrawRect(C,X+Size/2-10*S,Y+Size+5*S,20*S,3*S);
  if(Flash>0) Frame(X,Y,Size,Size,3*S,Alpha(Red,Flash));
  KeyCap(Key,MX,Y-15*S,20*S,Ready);
  Text(Name,MX,Y+Size+16*S,10*S,Ready?Alpha(Bone,.8f):Dim,EAlign::Centre);
 };
 const UZSSplit* Sp=SplitOf.Get();
 const bool bSplit=Sp&&Sp->Enabled()&&V.Play!=0;
 const float Left=bSplit?V.CX-Size*1.5f-Gap:V.CX-Size-Gap/2;
 Card(Left,TEXT("Q"),TEXT("DASH"),V.DashWait,AZSRunner::DashCooldown,true,Teal,0);
 if(bSplit){
  // Body 2 (X): what a tap does right now, with its cooldown and body 2's health.
  const FZSSplitRules& R=Sp->Rules;
  const FLinearColor Violet(.68f,.42f,1,1);
  const TCHAR* Name=TEXT("THROW"); float Cd=0,Total=1; bool Usable=true;
  switch(R.Echo){
   case EZSEcho::Ready: Cd=R.ThrowWait; Total=FZSSplitRules::RethrowCooldown; break;
   case EZSEcho::Flying: Name=TEXT("IN FLIGHT"); Usable=false; break;
   case EZSEcho::Forming: Name=TEXT("FORMING"); Cd=FZSSplitRules::FormSeconds-R.Form; Total=FZSSplitRules::FormSeconds; break;
   case EZSEcho::Standing: Name=TEXT("SWAP"); Cd=R.SwapWait; Total=FZSSplitRules::SwapCooldown; break;
   case EZSEcho::Lost: Name=TEXT("LOST"); Usable=false; break;
  }
  if(R.IsWarping()) Name=TEXT("WARPING");
  const float X=V.CX-Size/2;
  Card(X,TEXT("X"),Name,Cd,Total,Usable,Violet,2,FMath::Max(0.f,1-Sp->SinceDenied/.35f));
  if(R.Echo==EZSEcho::Standing||R.Echo==EZSEcho::Forming){
   const float F=FMath::Clamp(R.EchoHP/float(FZSSplitRules::BodyHealth),0.f,1.f);
   DrawRect(Alpha(Bone,.15f),X,Y+Size+26*S,Size,3*S);
   DrawRect(F>.35f?Violet:Red,X,Y+Size+26*S,Size*F,3*S);
  }
 }
 const float BreakerX=bSplit?V.CX+Size/2+Gap:V.CX+Gap/2;
 Card(BreakerX,TEXT("E"),TEXT("BREAKER"),0,1,NearBreaker>=0,Amber,1);
 // Utility grenades: charges as pips under each card (Free Roam / Range: recharge timer).
 const FLinearColor SmokeC(.35f,.95f,.85f,1), FlashC(1,.92f,.7f,1);
 for(int32 K=0;K<2;++K){
  const float X=BreakerX+(Size+Gap)*(K+1)+Gap;
  const int32 Have=K?V.Flashes:V.Smokes, Max=K?ZSVfxRules::FUtility::Flashes:ZSVfxRules::FUtility::Smokes;
  const bool Usable=V.FreeUtility||Have>0;
  Card(X,K?TEXT("5"):TEXT("4"),K?TEXT("FLASH"):TEXT("SMOKE"),V.FreeUtility?V.UtilityWait:0,ZSVfxRules::FUtility::FreeRecharge,Usable,K?FlashC:SmokeC,K?4:3);
  if(!V.FreeUtility) for(int32 I=0;I<Max;++I){
   const float PW=8*S, PX=X+Size/2-(Max*PW+(Max-1)*3*S)/2+I*(PW+3*S);
   DrawRect(I<Have?(K?FlashC:SmokeC):Alpha(Bone,.2f),PX,Y+Size+26*S,PW,3*S);
  }
 }
}

// ---------------------------------------------------------------------------------------------
// Bottom right: ammo, weapon name, magazine ticks, reload, slots

void AZSHudPro::DrawWeapon(const FView& V){
 const float S=V.S,W=310*S,H=78*S,X=V.W-22*S-W,Y=V.H-104*S;
 const FZSWeapon& Gun=ZSWeapons::List[V.Slot];
 Panel(X,Y,W,H,0,Alpha(Ink,.62f),Alpha(Ink,.82f));

 const bool Low=V.Mag<=FMath::Max(1,V.Capacity/4);
 const FLinearColor MC=V.Mag==0?Red:Low?FMath::Lerp(Red,Bone,.3f):Bone;
 Text(FString::FromInt(V.Mag),X+W-74*S,Y+H*.5f,54*S,MC,EAlign::Right);
 Text(FString::Printf(TEXT("/ %d"),V.Capacity),X+W-66*S,Y+H*.5f+9*S,18*S,Dim);
 Text(Gun.Name,X+26*S,Y+18*S,14*S,Bone);

 const int32 N=FMath::Min(V.Capacity,30);
 const float TW=(130*S)/N, TX=X+26*S, TY=Y+H-22*S;
 for(int32 I=0;I<N;++I){
  const bool Full=I<V.Mag;
  Pill(TX+I*TW,TY,FMath::Max(2.f,TW-3*S),8*S,Full?Alpha(MC,.9f):Alpha(Bone,.14f));
 }
 if(V.Loading>0){
  const float P=1-FMath::Clamp(V.Loading/ZSWeapons::ReloadSeconds,0.f,1.f);
  Pill(X+16*S,Y+H+4*S,W-32*S,5*S,Alpha(Bone,.12f));
  Pill(X+16*S,Y+H+4*S,(W-32*S)*P,5*S,Gold);
  Text(TEXT("RELOADING"),X+26*S,Y+39*S,12*S,Alpha(Gold,.7f+.3f*FMath::Sin(V.T*12)));
 }else if(V.Mag==0) Text(TEXT("PRESS R TO RELOAD"),X+26*S,Y+39*S,12*S,Red);

 for(int32 I=0;I<2;++I){
  const int32 Id=V.Gear[I];
  const bool On=I==V.Hand&&Id>=0;
  const float RY=Y-(2-(1-I))*28*S-8*S, RW=On?230*S:200*S, RX=V.W-22*S-RW;
  Panel(RX,RY,RW,24*S,0,Alpha(Ink,On?.8f:.4f),Alpha(Ink,On?.7f:.3f));
  Text(Id>=0?FString(ZSWeapons::List[Id].Name):FString(TEXT("NO PRIMARY")),V.W-40*S,RY+12*S,On?14*S:12*S,On?Bone:Id>=0?Dim:Alpha(Dim,.5f),EAlign::Right,On);
  Text(FString::FromInt(I+1),RX+18*S,RY+12*S,11*S,On?Gold:Dim,EAlign::Centre);
 }
}

// ---------------------------------------------------------------------------------------------
// Crosshair, hit marker, kill confirm, objective progress ring

void AZSHudPro::DrawCrosshair(const FView& V){
 if(V.HP<=0) return;
 const float S=V.S,X=V.CX,Y=V.CY;
 static const FLinearColor Palette[]={FLinearColor(1,1,1,1),FLinearColor(.2f,1,.95f,1),FLinearColor(1,.95f,.2f,1),FLinearColor(1,.25f,.3f,1)};
 const FLinearColor C=Palette[FMath::Clamp(CVarCrosshair.GetValueOnGameThread(),0,3)];
 const FZSWeapon& Gun=ZSWeapons::List[V.Slot];
 // Opens with movement inaccuracy (tight again the moment you stop) and right after a shot,
 // closes as the weapon recovers.
 const float Bloom=FMath::Min(V.Spread*3.f,22.f)*S+FMath::Clamp(V.Cool/FMath::Max(Gun.Interval,.01f),0.f,1.f)*5*S;
 const float Gap=FMath::RoundToFloat(4*S+Bloom), Len=FMath::RoundToFloat(7*S), T=FMath::Max(2.f,FMath::RoundToFloat(2*S)), O=1;
 const FLinearColor Out(0,0,0,.7f);
 auto Bar=[&](float BX,float BY,float BW,float BH){DrawRect(Out,BX-O,BY-O,BW+2*O,BH+2*O); DrawRect(C,BX,BY,BW,BH);};
 Bar(X-Gap-Len,Y-T/2,Len,T); Bar(X+Gap,Y-T/2,Len,T);
 Bar(X-T/2,Y-Gap-Len,T,Len); Bar(X-T/2,Y+Gap,T,Len);
 Bar(X-T/2,Y-T/2,T,T);  // centre dot

 if(V.HitFlash>0){
  const float A=FMath::Clamp(V.HitFlash/.14f,0.f,1.f); const bool Kill=KillPulse>.75f;
  const FLinearColor HC=Kill?Red:Bone;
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
  const float TW=Measure(Msg,Font(15*S)).X, W=TW+70*S;
  HGrad(X-W/2,PY-17*S,W/2,34*S,Alpha(Ink,0),Alpha(Ink,.8f));
  HGrad(X,PY-17*S,W/2,34*S,Alpha(Ink,.8f),Alpha(Ink,0));
  KeyCap(Key,X-TW/2-14*S,PY,24*S);
  Text(Msg,X-TW/2+6*S,PY,15*S,C);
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
  const float TY=104*S, W=300*S;
  Panel(X-W/2,TY,W,28*S,0,Alpha(FLinearColor(.25f,.12f,0,1),.75f),Alpha(FLinearColor(.12f,.05f,0,1),.75f));
  DrawRect(Alpha(Amber,P),X-W/2,TY,W,2*S);
  Text(TEXT("POWER OUT   -   EMERGENCY LIGHTING"),X,TY+14*S,13*S,Alpha(Amber,P),EAlign::Centre);
 }
}

// ---------------------------------------------------------------------------------------------
// Practice card and buy-phase card

void AZSHudPro::DrawCards(const FView& V){
 const float S=V.S,X=V.CX;
 const float CardA=V.Warmup?1.f:FMath::Clamp((6.f-V.ModeAge)/.6f,0.f,1.f)*FMath::Clamp(V.ModeAge/.25f,0.f,1.f);
 if((V.Warmup||CardA>0)&&!V.Result&&V.Play!=0){
  const float W=660*S,H=178*S,CX=X-W/2,CY=V.CY+105*S+(1-CardA)*20*S;
  Panel(CX,CY,W,H,0,Alpha(Ink,.88f),Alpha(Ink,.7f));
  DrawRect(Teal,CX,CY,4*S,H);
  HGrad(CX,CY,W,2*S,Teal,Alpha(Teal,0));
  FString Title=V.Play==1?TEXT("COMPETITIVE"):V.Play==2?TEXT("FREE ROAM"):V.Play==3?TEXT("THE RANGE"):TEXT("PRACTICE");
  if(V.MatchDone&&V.Warmup) Title=FString::Printf(TEXT("MATCH %s   %d - %d"),V.Wins>V.Losses?TEXT("WON"):TEXT("LOST"),V.Wins,V.Losses);
  Text(Title,CX+26*S,CY+28*S,26*S,V.MatchDone?(V.Wins>V.Losses?Teal:Red):Bone);
  const FString Sub=V.Play==2?FString(TEXT("STILLPOINT UNDERGROUND   -   VEIL RESPAWNS   -   NO CLOCK"))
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
  HGrad(X-200*S,PY-18*S,200*S,36*S,Alpha(Teal,0),Alpha(Teal,.22f*P));
  HGrad(X,PY-18*S,200*S,36*S,Alpha(Teal,.22f*P),Alpha(Teal,0));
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
  const float W=620*S,H=104*S,CX=X-W/2,CY=118*S;
  Panel(CX,CY,W,H,0,Alpha(Ink,.9f),Alpha(Ink,.72f));
  DrawRect(Gold,CX,CY,W,3*S);
  Text(V.Pistol?TEXT("PISTOL ROUND"):TEXT("BUY PHASE"),CX+22*S,CY+28*S,22*S,Bone);
  Text(FString::Printf(TEXT("%ds"),FMath::CeilToInt(V.Buy)),CX+W/2,CY+28*S,22*S,V.Buy<=5?Red:Gold,EAlign::Centre);
  Text(FString::Printf(TEXT("$ %d"),V.Credits),CX+W-22*S,CY+28*S,22*S,Gold,EAlign::Right);
  // Time bar.
  DrawRect(Alpha(Bone,.1f),CX+22*S,CY+50*S,W-44*S,3*S);
  DrawRect(Gold,CX+22*S,CY+50*S,(W-44*S)*FMath::Clamp(V.Buy/FZSEconomy::BuySeconds,0.f,1.f),3*S);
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
    }
   })
   .CanResume(M->Play!=EZSPlay::None).RP(M->RP).Current(int32(M->Play));
  MenuHost=SNew(SWeakWidget).PossiblyNullContent(Menu);
  VP->AddViewportWidgetContent(MenuHost.ToSharedRef(),100);
  // UI-only input with the cursor showing: Slate gets every click and hover.
  FInputModeUIOnly In;
  In.SetWidgetToFocus(Menu);
  In.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
  PC->SetInputMode(In);
  PC->bShowMouseCursor=true;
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
  BuyHost=SNew(SWeakWidget).PossiblyNullContent(Buy);
  VP->AddViewportWidgetContent(BuyHost.ToSharedRef(),90);
  FInputModeUIOnly In;
  In.SetWidgetToFocus(Buy);
  In.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
  PC->SetInputMode(In);
  PC->bShowMouseCursor=true;
 }else if(!Want&&Buy.IsValid()){
  VP->RemoveViewportWidgetContent(BuyHost.ToSharedRef());
  Buy.Reset(); BuyHost.Reset();
  if(!Menu.IsValid()){
   PC->bShowMouseCursor=false;
   PC->SetInputMode(FInputModeGameOnly());
   if(FSlateApplication::IsInitialized()) FSlateApplication::Get().SetAllUserFocusToGameViewport();
  }
 }
}

void AZSHudPro::CloseMenuWidget(){
 if(UGameViewportClient* VP=GetWorld()?GetWorld()->GetGameViewport():nullptr){
  if(MenuHost.IsValid()) VP->RemoveViewportWidgetContent(MenuHost.ToSharedRef());
 }
 Menu.Reset(); MenuHost.Reset();
 // Give the game the mouse back: hidden cursor, captured for looking, game keys live.
 if(APlayerController* PC=GetOwningPlayerController()){
  PC->bShowMouseCursor=false;
  PC->SetInputMode(FInputModeGameOnly());
 }
 if(FSlateApplication::IsInitialized()) FSlateApplication::Get().SetAllUserFocusToGameViewport();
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
  Panel(V.CX-BW/2,BY-22*S,BW,44*S,0,Alpha(FLinearColor(.3f,.02f,.08f,1),.8f*Fade),Alpha(FLinearColor(.12f,.01f,.05f,1),.8f*Fade));
  DrawRect(Alpha(Red,Fade),V.CX-BW/2,BY-22*S,BW,2*S);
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
