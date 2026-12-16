#include "ZSCapture.h"
#include "GameFramework/HUD.h"
#include "ZSMode.h"
#include "ZSRunner.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

namespace ZSCapture {
namespace {
 struct FShot {FVector At; FRotator Look;};
 TArray<FShot> Shots;
 bool bActive=false, bQuit=false, bPlaced=false;
 int32 Next=0;
 float Delay=4, Wait=0;
}

void Begin(AZSMode* Mode){
 const TCHAR* Cmd=FCommandLine::Get();
 int32 PlayIndex=0;
 if(FParse::Value(Cmd,TEXT("ZSPlay="),PlayIndex)&&PlayIndex>=1&&PlayIndex<=3)
  Mode->ChooseMode(EZSPlay(PlayIndex));
 FString List;
 const bool bWant=FParse::Value(Cmd,TEXT("ZSShots="),List,false)||FParse::Param(Cmd,TEXT("ZSShots"));
 if(!bWant) return;
 FParse::Value(Cmd,TEXT("ZSShotDelay="),Delay);
 bQuit=FParse::Param(Cmd,TEXT("ZSQuit"));
 List.ReplaceInline(TEXT("\""),TEXT(""));
 TArray<FString> Parts; List.ParseIntoArray(Parts,TEXT(";"));
 for(const FString& P:Parts){
  TArray<FString> N; P.ParseIntoArray(N,TEXT(","));
  if(N.Num()<4) continue;
  FShot S;
  S.At=FVector(FCString::Atof(*N[0]),FCString::Atof(*N[1]),FCString::Atof(*N[2]));
  S.Look=FRotator(N.Num()>4?FCString::Atof(*N[4]):0,FCString::Atof(*N[3]),0);
  Shots.Add(S);
 }
 if(!Shots.Num()) Shots.Add({FVector::ZeroVector,FRotator::ZeroRotator});  // zero = stay at spawn
 bActive=true; Next=0; Wait=0; bPlaced=false;
}

void Tick(AZSMode* Mode,float Dt){
 if(!bActive||!Mode->Player) return;
 AZSRunner* P=Mode->Player;
 if(Next>=Shots.Num()){
  // Give the last file a moment to be written before closing.
  if(bQuit&&(Wait+=Dt)>2){bActive=false; UKismetSystemLibrary::QuitGame(P,nullptr,EQuitPreference::Quit,false);}
  return;
 }
 const FShot& S=Shots[Next];
 if(!bPlaced){
  if(!S.At.IsZero()){
   P->Spawn=S.At;  // so a round reset doesn't pull it back
   P->SetActorLocation(S.At,false,nullptr,ETeleportType::TeleportPhysics);
   if(auto* PC=Cast<APlayerController>(P->GetController())) PC->SetControlRotation(S.Look);
  }
  if(FParse::Param(FCommandLine::Get(),TEXT("ZSRosterPreview"))){
   P->SetActorHiddenInGame(true);
   if(auto* PC=Cast<APlayerController>(P->GetController())) if(auto* HUD=PC->GetHUD()) HUD->bShowHUD=false;
  }
  bPlaced=true; Wait=0;
  return;
 }
 if((Wait+=Dt)<Delay) return;
 const FString File=FString::Printf(TEXT("ZS_%02d.png"),Next+1);
 FScreenshotRequest::RequestScreenshot(File,true,false);
 UE_LOG(LogTemp,Display,TEXT("ZSCapture: shot %d at %s -> %s"),Next+1,*P->GetActorLocation().ToCompactString(),*File);
 ++Next; bPlaced=false; Wait=0;
}
}
