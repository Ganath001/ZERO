#pragma once
#include "CoreMinimal.h"
struct FCanvasUVTri{ FVector2D V0_Pos,V0_UV,V1_Pos,V1_UV,V2_Pos,V2_UV; FLinearColor V0_Color,V1_Color,V2_Color; };
struct FCanvasItem{ virtual ~FCanvasItem(){} };
class UCanvas: public UObject{ public: float ClipX=0,ClipY=0; void DrawItem(FCanvasItem& i); };
