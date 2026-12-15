#pragma once
#include "CoreMinimal.h"
namespace EEndPlayReason{enum Type{X};}
struct FActorTick{bool bCanEverTick;};
class AActor: public UObject{ public: virtual void BeginPlay(){} virtual void Tick(float){} virtual void EndPlay(EEndPlayReason::Type){} FVector GetActorLocation()const{return {};} FVector GetVelocity()const{return {};} FActorTick PrimaryActorTick; };
