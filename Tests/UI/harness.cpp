#include <cstdio>
#define private public
#define protected public
#include "ZSHudPro.cpp"
FILE* Out=stdout;
static void C(const FLinearColor& c){fprintf(Out," %g %g %g %g",c.R,c.G,c.B,c.A);}
void UCanvas::DrawItem(FCanvasItem& i){
 if(auto* t=dynamic_cast<FCanvasTextItem*>(&i)){
  std::string s(t->T.s.begin(),t->T.s.end());
  fprintf(Out,"T %g %g %g %d",t->P.X,t->P.Y,t->Size*1.333,t->Sh?1:0); C(t->C); fprintf(Out," %s\n",s.c_str());
 }else if(auto* q=dynamic_cast<FCanvasTriangleItem*>(&i)){
  for(auto& u:q->TriangleList){fprintf(Out,"G %g %g %g %g %g %g",u.V0_Pos.X,u.V0_Pos.Y,u.V1_Pos.X,u.V1_Pos.Y,u.V2_Pos.X,u.V2_Pos.Y);C(u.V0_Color);C(u.V1_Color);C(u.V2_Color);fprintf(Out,"\n");}
 }
}
void AHUD::DrawRect(FLinearColor c,float x,float y,float w,float h){fprintf(Out,"R %g %g %g %g",x,y,w,h);C(c);fprintf(Out,"\n");}
void AHUD::DrawLine(float a,float b,float c,float d,FLinearColor col,float t){fprintf(Out,"L %g %g %g %g %g",a,b,c,d,t?t:1);C(col);fprintf(Out,"\n");}
FTexture* GWhiteTexture=nullptr; UEngine* GEngine=nullptr;
UWorld* UObject::GetWorld()const{return nullptr;} bool AZSLightRig::IsDarkAt(const UWorld*,const FVector&){return false;}
void AZSMode::InitGame(const FString&,const FString&,FString&){} void AZSMode::Tick(float){}
FVector AZSRunner::EyeLocation()const{return {};}
void AZSMode::OpenMenu(){} void AZSMode::CloseMenu(){} void AZSMode::ChooseMode(EZSPlay){}
APlayerController PCStub; APlayerController* GPCStub=&PCStub;
#ifdef CODEX
AZSMode::AZSMode(){}
#else
AZSMode::AZSMode(){}
#endif
int main(int argc,char** argv){
 int scene=atoi(argv[1]);
 AZSHudPro H; UCanvas Cv; Cv.ClipX=1920; Cv.ClipY=1080; H.Canvas=&Cv;
 AZSMode M;
 AZSHudPro::FView V; V.W=1920;V.H=1080;V.CX=960;V.CY=540;V.S=1;V.T=1.3f;
 V.Total=5; V.RP=125; V.HP=100; V.Slot=1; V.Capacity=30; V.Mag=30; V.Loc=FVector(-1710,-3890,100); V.Yaw=30;
 H.WasDown.SetNum(5); H.Spotted.SetNumZeroed(5);
 if(scene==0){ // live fight
  V.Live=true; V.Clock=74; V.Left=3; H.WasDown[1]=1; H.WasDown[3]=1; V.HP=62; H.ShownHP=62; H.TrailHP=80; V.Mag=7; V.Speed=300; V.Cool=.05f; V.HitFlash=.12f;
  H.KillPulse=.8f; H.Streak=2; H.RoundKills=2; H.RoundNumber=2; H.RoundAge=5;
  AZSHudPro::FFeed a; a.Victim=L"SENTINEL 04"; a.Weapon=L"VORTEX AR"; a.Age=.4f; AZSHudPro::FFeed b; b.Victim=L"SENTINEL 02"; b.Weapon=L"VORTEX AR"; b.Age=2.f; H.Feed.Add(a); H.Feed.Add(b);
  V.Loc=FVector(-500,1200,100); V.Shield=50; V.HasDrill=true; V.Wins=1; V.Losses=1;
 }else if(scene==1){ V.Warmup=true; V.HasSettings=true; V.Sens=.115f; V.Fov=100; V.Motion=true; H.NearBreaker=-1; V.Left=5; V.DashWait=1.4f; }
 else if(scene==2){ V.Buy=18.4f; V.HasDrill=true; V.Credits=1300; V.Wins=1; V.Losses=0; V.Left=5; }
 else if(scene==3){ V.Result=true; V.Left=0; H.LastWon=true; H.ResultAge=.6f; H.ResultKills=5; V.Contacts=14; V.Attempts=31; V.HasDrill=true; V.Wins=2; V.Losses=1; for(int i=0;i<5;i++)H.WasDown[i]=1; V.Clock=31; }
 else if(scene==4){ V.Live=true; V.Clock=8.2f; V.Left=2; V.HP=24; H.ShownHP=24; H.TrailHP=24; V.HurtFlash=.15f; H.bDark=true; H.NearBreaker=1; V.Loading=.6f; V.Mag=0; H.RoundAge=.9f; H.RoundNumber=3; V.Slot=2; V.Capacity=5; V.Loc=FVector(900,360,100); for(int i=0;i<3;i++)H.WasDown[i]=1; V.HasDrill=true; V.Zone=1; V.Hold=1.7f; V.Live=true; V.Wins=2;V.Losses=2;}
 if(scene==5||scene==6){ V.MenuOpen=true; V.MenuAge=2; V.RP=310; V.Dt=1; V.Play=scene==6?1:0; PCStub.MouseX=scene==6?300:900; PCStub.MouseY=scene==6?560:600; H.LastMouse=FVector2D(-5,-5); H.DrawMenu(V,&M); return 0; }
 if(scene==7){ V.Play=3; V.ModeAge=1; V.RangeKills=7; V.Contacts=23; V.Attempts=31; V.Left=5; }
 if(scene==8){ V.Play=2; V.ModeAge=9; V.Left=0; for(int i=0;i<5;i++)H.WasDown[i]=1; }
 H.DrawVignettes(V); H.DrawMinimap(V,&M); H.DrawTopStrip(V); H.DrawKillFeed(V); H.DrawVitals(V); H.DrawAbilities(V); H.DrawWeapon(V); H.DrawPrompts(V); H.DrawCards(V); H.DrawCrosshair(V); H.DrawBanners(V);
}
