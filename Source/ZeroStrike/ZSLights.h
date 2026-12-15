#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ZSLights.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

// Stillpoint's lighting events. ZSArena::Build spawns one rig and hands it every ceiling
// light, alarm lamp, emergency lamp and breaker panel.
//
// - Alert pulse: the red alarms pulse and the ceiling lights stutter. Runs map-wide for
//   AlertSeconds when the round goes live (spawn barriers drop), and locally before a blackout.
// - Blackout: a player standing at a breaker panel presses E. Every ceiling light within the
//   breaker's circuit radius pulses, then goes dark for DarkSeconds while amber emergency
//   lamps come on, then flickers back (auto reset). The breaker then cools down.
// - Bots can't see a player standing in a dark circuit unless they are close (IsDarkAt).
UCLASS()
class AZSLightRig : public AActor {
 GENERATED_BODY()
public:
 AZSLightRig();
 virtual void Tick(float DeltaSeconds) override;
 virtual void BeginPlay() override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;

 // Setup, called by ZSArena::Build.
 void AddCeilingLight(UPointLightComponent* Light, UStaticMeshComponent* Tube);
 void AddAlarm(UPointLightComponent* Light, UStaticMeshComponent* Lamp);
 void AddEmergencyLight(UPointLightComponent* Light);
 void AddBreaker(AActor* Panel, UStaticMeshComponent* Lamp, const FVector& Front, const FString& Name);
 // Assigns lights to breaker circuits. Call once after adding everything.
 void Finish(float CircuitRadiusCm);

 // Cuts the circuit of breaker Index. Returns false if it is cooling down.
 bool Trip(int32 Index);
 // Runs the alert pulse everywhere (no blackout).
 void AlertAll();
 // True if Location is inside a circuit that is currently dark.
 static bool IsDarkAt(const UWorld* World, const FVector& Location);

 static constexpr float AlertSeconds=1.6f;     // pulse before a blackout, and at round start
 static constexpr float DarkSeconds=2.f;       // "BLACKOUT / 2 SEC"
 static constexpr float RestoreSeconds=.9f;    // flicker back on
 static constexpr float CooldownSeconds=25.f;  // before the same breaker works again
 static constexpr float UseDistance=200.f;     // cm from the panel's front to use it
 static constexpr float EmergencyCandela=10.f;

private:
 struct FLamp {
  TWeakObjectPtr<UPointLightComponent> Light;
  TWeakObjectPtr<UStaticMeshComponent> Mesh;
  float Base=0;
  int32 Circuit=-1;  // breaker index, or -1 if no breaker reaches it
  float Seed=0;
  float Last=1;      // level last applied
 };
 struct FBreaker {
  TWeakObjectPtr<AActor> Panel;
  TWeakObjectPtr<UStaticMeshComponent> Lamp;
  FVector Front=FVector::ZeroVector;
  FString Name;
  float Time=-1;   // seconds since tripped, -1 when idle
  float Cooldown=0;
  bool bShownCooling=true;  // forces the first lamp update
 };
 TArray<FLamp> Ceiling, Alarms, Emergency;
 TArray<FBreaker> Breakers;
 float GlobalAlert=-1;  // seconds since a map-wide alert began, -1 when idle
 bool bWasLive=false;
 float Clock=0;

 UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TubeOn;
 UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TubeOff;
 UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> ReadyLamp;
 UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CoolingLamp;

 static TWeakObjectPtr<AZSLightRig> Active;

 // 0..1 brightness of a ceiling light in circuit C at this moment.
 float CeilingLevel(const FLamp& L) const;
 float AlarmLevel(const FLamp& L) const;
 float EmergencyLevel(const FLamp& L) const;
 bool InAlert(int32 Circuit) const;
 void HandleInput();
};
