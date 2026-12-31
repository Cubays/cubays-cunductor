// The top of the panel, the same on both pages: whether AI clients may change anything, the two modes, and one button.
#pragma once
#include "content.h"
#include "geometry.h"

namespace cunductor::panel {

struct HeadLayout {
    struct Button { Hit::On on; CuRect rect; std::string text; };
    CuRect icon{};
    const char* iconName = "";
    TextBox heading;
    std::string said;                   // under it, all of it
    Wrapped line;
    CuRect lineRect{};
    Button modes[2];                    // one control of two halves
    std::optional<Button> action;
    float height = 0;                   // the same whatever it says, so that the button stays where it is
};

HeadLayout makeHead(const PanelView& v, float w, const MeasureFont& measure);
Hit hitAt(const HeadLayout& l, CuPoint p);
Tip tipAt(const HeadLayout& l, CuPoint p);

}  // namespace cunductor::panel
