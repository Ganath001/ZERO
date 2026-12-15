#pragma once
#include "CoreMinimal.h"
struct FTimerHandle{}; struct FTimerDelegate{ template<class U,class F> static FTimerDelegate CreateUObject(U*,F){return {};} };
struct FTimerManager{ void SetTimer(FTimerHandle&,const FTimerDelegate&,float,bool,float=-1){} void ClearTimer(FTimerHandle&){} };
