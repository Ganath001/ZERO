#pragma once
#include "GameFramework/Actor.h"
#include "Engine/Canvas.h"
class APawn; class APlayerController;
class AHUD: public AActor{ public: using Super=AHUD; virtual void DrawHUD(){} TObjectPtr<UCanvas> Canvas; APawn* GetOwningPawn()const{return nullptr;} APlayerController* GetOwningPlayerController()const{return nullptr;}
 void DrawRect(FLinearColor,float,float,float,float); void DrawLine(float,float,float,float,FLinearColor,float=0); };
