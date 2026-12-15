#pragma once
#include "GameFramework/HUD.h"
#include "InputCoreTypes.h"
class APlayerController: public AActor{ public: FRotator GetControlRotation()const{return {};} bool IsLocalController()const{return true;} AHUD* GetHUD()const{return nullptr;} void ClientSetHUD(TSubclassOf<AHUD>){} bool GetMousePosition(float& x,float& y)const{x=MouseX;y=MouseY;return true;} bool WasInputKeyJustPressed(FKey)const{return false;} void ConsoleCommand(const TCHAR*){} float MouseX=0,MouseY=0; };
struct FConstPlayerControllerIterator{ explicit operator bool()const{return false;} void operator++(){} TWeakObjectPtr<APlayerController>* operator->(){return nullptr;} };
