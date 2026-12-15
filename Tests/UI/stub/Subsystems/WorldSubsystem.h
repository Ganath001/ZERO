#pragma once
#include "Engine/World.h"
class UWorldSubsystem: public UObject{ public: using Super=UWorldSubsystem; virtual void OnWorldBeginPlay(UWorld&){} virtual void Deinitialize(){} protected: virtual bool DoesSupportWorldType(const EWorldType::Type)const{return true;} };
