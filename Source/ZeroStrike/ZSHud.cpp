#include "ZSHud.h"
#include "ZSMode.h"
#include "ZSRunner.h"
#include "ZSWeapons.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

void AZSHud::DrawHUD(){
 Super::DrawHUD();
 auto* A=Cast<AZSRunner>(GetOwningPawn());
 auto* M=GetWorld()->GetAuthGameMode<AZSMode>();
 if(!Canvas||!A||!M) return;
 float W=Canvas->ClipX,H=Canvas->ClipY,X=W/2,Y=H/2,S=FMath::Clamp(W/1280.f,.65f,2.f);
 FLinearColor White=FLinearColor::White,Gold(1,.48,.09),Dark(.01,.025,.05,.87);
 const FZSWeapon& Gun=ZSWeapons::List[A->Slot];
 auto Label=[&](FString T,float U,float V,FLinearColor C){
  DrawText(T,C,U,V,GEngine->GetMediumFont(),1.25f*S);
 };

 // Top and bottom bars.
 DrawRect(Dark,0,0,W,46*S);
 DrawRect(Dark,0,H-56*S,W,56*S);
 Label(TEXT("ZERO STRIKE   /   STILLPOINT"),20*S,12*S,Gold);
 Label(FString::Printf(TEXT("%02d:%02d    /    %d LEFT"),int(M->Clock)/60,int(M->Clock)%60,M->Left),X-70*S,12*S,White);
 Label(FString::Printf(TEXT("%d RP"),M->RP),W-120*S,12*S,Gold);
 Label(FString::Printf(TEXT("HP   %d"),A->HP),20*S,H-46*S,White);
 DrawRect(Gold,20*S,H-18*S,2*S*A->HP,5*S);
 Label(FString::Printf(TEXT("%s    %d / %d"),Gun.Name,A->Rounds[A->Slot],Gun.Capacity),W-310*S,H-40*S,White);

 // Crosshair, hit marker and damage flash.
 for(int I:{-1,1}){
  DrawLine(X+4*I,Y,X+11*I,Y,White,2);
  DrawLine(X,Y+4*I,X,Y+11*I,White,2);
  if(A->HitFlash>0) for(int J:{-1,1}) DrawLine(X+6*I,Y+6*J,X+13*I,Y+13*J,Gold,3);
  if(A->HurtFlash>0) DrawRect(FLinearColor(1,0,0,.45),I<0?0:W-12,0,12,H);
 }
 if(A->Loading>0) Label(TEXT("RELOADING"),X-52*S,Y+40*S,Gold);

 if(M->Warmup||M->Drill.Buy>0){
  Label(FString::Printf(TEXT("+/- Sens %.3f    [ ] FOV %.0f    V Motion %s"),A->Sensitivity,A->HipFOV,A->Motion?TEXT("ON"):TEXT("OFF")),X-185*S,H-94*S,White);
 }
 if(M->Warmup){
  DrawRect(Dark,X-235*S,56*S,470*S,60*S);
  Label(TEXT("PRACTICE   /   ENTER TO START   /   5 SENTINELS"),X-210*S,63*S,Gold);
  Label(TEXT("WASD move    Shift sprint    Q dash    Space jump"),X-210*S,87*S,White);
 }
 Label(A->DashWait>0?FString::Printf(TEXT("DASH   %.1fs"),A->DashWait):FString(TEXT("Q   DASH READY")),X-70*S,H-40*S,Gold);

 const auto& D=M->Drill;
 Label(FString::Printf(TEXT("%d - %d    SHIELD %d"),D.Wins,D.Losses,D.Shield),20*S,50*S,White);
 if(M->Warmup&&D.Complete()) Label(D.Wins==3?TEXT("MATCH WON"):TEXT("MATCH LOST"),X-65*S,130*S,Gold);
 if(!M->Warmup&&M->Finish<=0){
  FString Hint=TEXT("Clear all bots or hold E at A / B");
  if(D.Buy>0) Hint=FString::Printf(TEXT("BUY %.0fs   $%d   B shield $400   F ready"),D.Buy,D.Credits);
  else if(D.Link>0) Hint=FString::Printf(TEXT("LINK ACTIVE   Survive %.1fs"),D.Link);
  else if(M->Zone) Hint=FString::Printf(TEXT("HOLD E   %.1f / 3s"),D.Hold);
  DrawRect(Dark,X-212*S,82*S,424*S,34*S);
  Label(Hint,X-195*S,88*S,Gold);
 }
 // End-of-round summary.
 if(M->Finish>0){
  DrawRect(Dark,X-170*S,Y-90*S,340*S,85*S);
  Label(FString::Printf(TEXT("%d / %d hits    %d%% accuracy"),M->Contacts,M->Attempts,100*M->Contacts/FMath::Max(M->Attempts,1)),X-118*S,Y-42*S,White);
  Label(M->Drill.Won?TEXT("ROUND WON   +25 RP"):TEXT("ROUND LOST"),X-80*S,Y-70*S,Gold);
 }
}

