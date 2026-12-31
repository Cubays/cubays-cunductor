// What the parts of the panel are laid out with. In DIPs; pure arithmetic over a text measure.
#pragma once
#include <cubays/cubays.h>

#include <algorithm>

#include "scroll.h"
#include "text.h"

namespace cunductor::panel {

constexpr float kWindowW = 420, kWindowH = 560;     // client size
constexpr float kMinW = 300, kMinH = 320;
constexpr float kTabMinW = 225;                     // the Right Zone at its narrowest
constexpr float kLineH = 16;                        // wrapped text
constexpr float kMargin = 10, kRowH = 20, kControlH = 25, kGap = 5;
constexpr float kBarSpace = 4;                      // more room at the right of what scrolls, for the scrollbar

using MeasureFont = std::function<float(const std::string&, CuFontRole)>;

struct TextBox {
    CuRect rect{};
    std::string text;
    CuFontRole font = CU_FONT_LABEL;
    bool cut = false;               // drawText will shorten it: the full text goes into a tooltip
};

inline TextBox box(const MeasureFont& measure, CuRect r, std::string text, CuFontRole font = CU_FONT_LABEL)
{
    r.w = std::max(0.f, r.w);
    const bool cut = measure(text, font) > r.w;
    return { r, std::move(text), font, cut };
}

inline Measure inFont(const MeasureFont& measure, CuFontRole font)
{
    return [&measure, font](const std::string& s) { return measure(s, font); };
}

inline float height(const Wrapped& w) { return kLineH * static_cast<float>(w.lines.size()); }

// What a click would do.
struct Hit {
    enum class On { Nothing, ReadOnly, GoAhead, Allow, Stop, Round, Back, Toggle, PutBack, OpenPlugin, AudioCheck, ClearMarks };
    On on = On::Nothing;
    uint64_t id = 0;                // Round: the entry; Toggle, OpenPlugin: the change
    size_t row = 0;                 // OpenPlugin
    bool operator==(const Hit&) const = default;
};

// The full text of a shortened one under the mouse, and where that is.
struct Tip {
    std::string text;
    CuRect rect{};
};
inline bool tipOf(const TextBox& t, CuPoint p, Tip& tip)
{
    if (!t.cut || !inside(t.rect, p)) return false;
    tip = { t.text, t.rect };
    return true;
}
inline bool tipOf(const Wrapped& w, CuRect r, const std::string& all, CuPoint p, Tip& tip)
{
    if (!w.cut || !inside(r, p)) return false;
    tip = { all, r };
    return true;
}

}  // namespace cunductor::panel
