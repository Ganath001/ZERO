#pragma once
#include "Rendering/SlateRenderer.h"
struct FSlateApplication{ static bool IsInitialized(){return true;} static FSlateApplication& Get(){static FSlateApplication a; return a;} FSlateRenderer* GetRenderer(){static FSlateRenderer r; return &r;} };
