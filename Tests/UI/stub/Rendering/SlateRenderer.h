#pragma once
#include "Fonts/FontMeasure.h"
struct FSlateRenderer{ TSharedRef<FSlateFontMeasure> GetFontMeasureService(){static FSlateFontMeasure m; return {&m};} };
