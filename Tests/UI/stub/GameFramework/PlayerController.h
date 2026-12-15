#pragma once
#include "GameFramework/HUD.h"
class APlayerController: public AActor{ public: FRotator GetControlRotation()const{return {};} bool IsLocalController()const{return true;} AHUD* GetHUD()const{return nullptr;} void ClientSetHUD(TSubclassOf<AHUD>){} };
struct FConstPlayerControllerIterator{ explicit operator bool()const{return false;} void operator++(){} TWeakObjectPtr<APlayerController>* operator->(){return nullptr;} };
