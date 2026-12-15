#pragma once
#include "CoreMinimal.h"
template<class T> struct TAutoConsoleVariable{ TAutoConsoleVariable(const TCHAR*,T,const TCHAR*){} T GetValueOnGameThread()const{return T();} };
