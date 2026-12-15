#pragma once
#include "Engine/Canvas.h"
#include "Fonts/SlateFontInfo.h"
class FTexture; enum ESimpleElementBlendMode{SE_BLEND_Translucent};
struct FCanvasTextItem: FCanvasItem{ FVector2D P; FText T; float Size; FLinearColor C; bool Sh=false; FCanvasTextItem(const FVector2D& p,const FText& t,const FSlateFontInfo& f,const FLinearColor& c):P(p),T(t),Size(f.Size),C(c){} void EnableShadow(const FLinearColor&,const FVector2D& o=FVector2D(1,1)){Sh=true;} };
struct FCanvasTriangleItem: FCanvasItem{ FCanvasTriangleItem(const FVector2D&,const FVector2D&,const FVector2D&,const FTexture*){} TArray<FCanvasUVTri> TriangleList; ESimpleElementBlendMode BlendMode; };
