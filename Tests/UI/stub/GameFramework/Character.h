#pragma once
#include "GameFramework/Actor.h"
class FObjectInitializer;
class ACharacter: public AActor{
public:
 virtual void OnStartCrouch(float,float){}
 virtual void OnEndCrouch(float,float){}
 virtual bool CanJumpInternal_Implementation() const{return true;}
 bool bIsCrouched=false;
};
