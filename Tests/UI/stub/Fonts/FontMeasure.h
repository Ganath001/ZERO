#pragma once
#include "Fonts/SlateFontInfo.h"
struct FSlateFontMeasure{ FVector2D Measure(const FString& t,const FSlateFontInfo& f,float=1)const{return FVector2D(t.Len()*f.Size*1.333*0.64,f.Size*1.333*1.2);} };
