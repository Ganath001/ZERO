#include "ZSLights.h"
#include "ZSMode.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "DrawDebugHelpers.h"
#include "InputCoreTypes.h"

TWeakObjectPtr<AZSLightRig> AZSLightRig::Active;

namespace {
UMaterialInstanceDynamic* MakeTint(UObject* Outer,uint32 Tint){
 auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 if(!Base) return nullptr;
 auto* M=UMaterialInstanceDynamic::Create(Base,Outer);
 M->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(FColor(Tint>>16,Tint>>8,Tint,255)));
 return M;
}
// Cheap stutter: mostly on, with short random-looking dips.
float Stutter(float T,float Seed){
 float A=FMath::Sin(T*37.f+Seed*11.f), B=FMath::Sin(T*23.f+Seed*5.f);
 return A*B>.35f?.15f:1.f;
}
}

AZSLightRig::AZSLightRig(){
 PrimaryActorTick.bCanEverTick=true;
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
 Tags.Add(TEXT("ZS.LightRig"));
}

void AZSLightRig::BeginPlay(){
 Super::BeginPlay();
 Active=this;
}

void AZSLightRig::EndPlay(const EEndPlayReason::Type Reason){
 if(Active.Get()==this) Active=nullptr;
 Super::EndPlay(Reason);
}

void AZSLightRig::AddCeilingLight(UPointLightComponent* Light, UStaticMeshComponent* Tube){
 Ceiling.Add({Light,Tube,Light->Intensity,-1,FMath::FRand()*10,1});
}
void AZSLightRig::AddAlarm(UPointLightComponent* Light, UStaticMeshComponent* Lamp){
 Alarms.Add({Light,Lamp,Light->Intensity,-1,FMath::FRand()*10,1});
}
void AZSLightRig::AddEmergencyLight(UPointLightComponent* Light){
 Emergency.Add({Light,nullptr,EmergencyCandela,-1,0,0});
}
void AZSLightRig::AddBreaker(AActor* Panel, UStaticMeshComponent* Lamp, const FVector& Front, const FString& Name){
 FBreaker B; B.Panel=Panel; B.Lamp=Lamp; B.Front=Front; B.Name=Name;
 Breakers.Add(B);
}

void AZSLightRig::Finish(float CircuitRadiusCm){
 Active=this;
 TubeOn=MakeTint(this,0xf4f4f0);
 TubeOff=MakeTint(this,0x3a3a3a);
 ReadyLamp=MakeTint(this,0x30ff60);
 CoolingLamp=MakeTint(this,0xff3020);
 // Each lamp joins the nearest breaker's circuit, if that breaker is within range.
 auto Assign=[&](TArray<FLamp>& Lamps){
  for(FLamp& L:Lamps){
   if(!L.Light.IsValid()) continue;
   FVector P=L.Light->GetComponentLocation();
   float Best=CircuitRadiusCm;
   for(int32 I=0;I<Breakers.Num();I++){
    float D=FVector::Dist2D(P,Breakers[I].Front);
    if(D<Best){Best=D; L.Circuit=I;}
   }
  }
 };
 Assign(Ceiling); Assign(Alarms); Assign(Emergency);
}

bool AZSLightRig::Trip(int32 Index){
 if(!Breakers.IsValidIndex(Index)) return false;
 FBreaker& B=Breakers[Index];
 if(B.Time>=0||B.Cooldown>0) return false;
 B.Time=0;
 B.Cooldown=CooldownSeconds;
 return true;
}

void AZSLightRig::AlertAll(){
 GlobalAlert=0;
}

bool AZSLightRig::InAlert(int32 Circuit) const {
 if(GlobalAlert>=0&&GlobalAlert<AlertSeconds) return true;
 return Breakers.IsValidIndex(Circuit)&&Breakers[Circuit].Time>=0&&Breakers[Circuit].Time<AlertSeconds;
}

float AZSLightRig::CeilingLevel(const FLamp& L) const {
 float Level=1;
 if(InAlert(L.Circuit)) Level=Stutter(Clock,L.Seed)*.8f+.2f*FMath::Abs(FMath::Sin(Clock*9.f));
 if(Breakers.IsValidIndex(L.Circuit)){
  float T=Breakers[L.Circuit].Time;
  if(T>=AlertSeconds&&T<AlertSeconds+DarkSeconds) Level=0;
  else if(T>=AlertSeconds+DarkSeconds) Level=Stutter(Clock*1.7f,L.Seed+3)>.5f?FMath::Min(1.f,(T-AlertSeconds-DarkSeconds)/RestoreSeconds):0;
 }
 return Level;
}

float AZSLightRig::AlarmLevel(const FLamp& L) const {
 if(InAlert(L.Circuit)) return .2f+2.6f*FMath::Square(FMath::Max(0.f,FMath::Sin(Clock*TWO_PI*2.f)));  // 2 Hz red pulse
 if(Breakers.IsValidIndex(L.Circuit)&&Breakers[L.Circuit].Time>=AlertSeconds) return .5f;  // steady glow while dark
 return 1;
}

float AZSLightRig::EmergencyLevel(const FLamp& L) const {
 if(!Breakers.IsValidIndex(L.Circuit)) return 0;
 float T=Breakers[L.Circuit].Time;
 return T>=AlertSeconds&&T<AlertSeconds+DarkSeconds+RestoreSeconds?1:0;
}

bool AZSLightRig::IsDarkAt(const UWorld* World, const FVector& Location){
 AZSLightRig* Rig=Active.Get();
 if(!Rig||Rig->GetWorld()!=World) return false;
 for(const FLamp& L:Rig->Ceiling){
  if(!Rig->Breakers.IsValidIndex(L.Circuit)||!L.Light.IsValid()) continue;
  float T=Rig->Breakers[L.Circuit].Time;
  if(T>=AlertSeconds&&T<AlertSeconds+DarkSeconds&&FVector::Dist2D(Location,L.Light->GetComponentLocation())<1200) return true;
 }
 return false;
}

void AZSLightRig::HandleInput(){
 APlayerController* PC=GetWorld()->GetFirstPlayerController();
 APawn* Me=PC?PC->GetPawn():nullptr;
 if(!Me) return;
 for(int32 I=0;I<Breakers.Num();I++){
  FBreaker& B=Breakers[I];
  if(FVector::Dist2D(Me->GetActorLocation(),B.Front)>UseDistance) continue;
  FVector Label=B.Panel.IsValid()?B.Panel->GetActorLocation()+FVector(0,0,110):B.Front;
  FString Text=B.Cooldown>0?FString::Printf(TEXT("%s  RESETTING %.0fs"),*B.Name,B.Cooldown):FString::Printf(TEXT("E  CUT POWER  %s"),*B.Name);
  DrawDebugString(GetWorld(),Label,Text,nullptr,B.Cooldown>0?FColor::Red:FColor::Green,0,true,1.2f);
  if(PC->WasInputKeyJustPressed(EKeys::E)) Trip(I);
 }
}

void AZSLightRig::Tick(float Dt){
 Super::Tick(Dt);
 Clock+=Dt;

 // Map-wide alert pulse when the round goes live (the spawn barriers drop).
 if(auto* Mode=GetWorld()->GetAuthGameMode<AZSMode>()){
  bool Live=Mode->IsRoundLive();
  if(Live&&!bWasLive) AlertAll();
  bWasLive=Live;
 }
 if(GlobalAlert>=0&&(GlobalAlert+=Dt)>=AlertSeconds) GlobalAlert=-1;
 for(FBreaker& B:Breakers){
  B.Cooldown=FMath::Max(0.f,B.Cooldown-Dt);
  if(B.Time>=0&&(B.Time+=Dt)>=AlertSeconds+DarkSeconds+RestoreSeconds) B.Time=-1;  // auto reset
  bool Cooling=B.Cooldown>0;
  if(B.Lamp.IsValid()&&Cooling!=B.bShownCooling){B.bShownCooling=Cooling; B.Lamp->SetMaterial(0,Cooling?CoolingLamp:ReadyLamp);}
 }
 HandleInput();

 // Only touch a light or material when its level actually changes.
 for(FLamp& L:Ceiling){
  if(!L.Light.IsValid()) continue;
  float Level=CeilingLevel(L);
  if(Level==L.Last) continue;
  L.Last=Level;
  L.Light->SetIntensity(L.Base*Level);
  if(L.Mesh.IsValid()) L.Mesh->SetMaterial(0,Level>.3f?TubeOn:TubeOff);
 }
 for(FLamp& L:Alarms){
  float Level=AlarmLevel(L);
  if(Level!=L.Last&&L.Light.IsValid()){L.Last=Level; L.Light->SetIntensity(L.Base*Level);}
 }
 for(FLamp& L:Emergency){
  float Level=EmergencyLevel(L);
  if(Level!=L.Last&&L.Light.IsValid()){L.Last=Level; L.Light->SetIntensity(L.Base*Level);}
 }
}
