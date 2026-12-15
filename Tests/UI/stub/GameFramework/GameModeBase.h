#pragma once
#include "GameFramework/Actor.h"
class AHUD;
class AGameModeBase: public AActor{ public: TSubclassOf<AHUD> HUDClass; virtual void InitGame(const FString&,const FString&,FString&){} };
