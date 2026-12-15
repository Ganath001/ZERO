#pragma once
#include "TimerManager.h"
#include "GameFramework/PlayerController.h"
enum ECollisionChannel{ECC_Visibility};
struct FCollisionQueryParams{ FCollisionQueryParams(int,bool,const AActor*){} void AddIgnoredActor(const AActor*){} };
namespace EWorldType{enum Type{Game,PIE,Editor};}
class UWorld: public UObject{ public: template<class T> T* GetAuthGameMode()const{return nullptr;} float GetDeltaSeconds()const{return 0;} float GetTimeSeconds()const{return 0;}
 bool LineTraceTestByChannel(const FVector&,const FVector&,ECollisionChannel,const FCollisionQueryParams&)const{return false;} FTimerManager& GetTimerManager(){static FTimerManager t; return t;} FConstPlayerControllerIterator GetPlayerControllerIterator(){return {};} };
