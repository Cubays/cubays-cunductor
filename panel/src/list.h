// The first page: a line for each round, newest first. What stands where, and what lies under the mouse.
#pragma once
#include "content.h"
#include "geometry.h"

namespace cunductor::panel {

// Two lines of text; three where the state has no room beside the rest.
inline float roundH(float w) { return w < kMinW ? 60.f : 42.f; }
inline float roundPitch(float w) { return roundH(w) + 2; }

inline float listHeight(size_t rounds, float w) { return rounds ? kGap + roundPitch(w) * static_cast<float>(rounds) + kGap - 2 : 0; }

// The lines, and under them the button, while something has a frame.
struct ListLayout {
    CuRect view{}, clear{};             // clear: w 0 = it is not there
};
ListLayout makeList(const PanelView& v, CuRect page, const MeasureFont& measure);

struct RoundParts {
    CuRect bar{}, icon{}, chevron{};
    const char* iconName = "";
    TextBox title, about, state;
};
RoundParts roundParts(const RoundLine& r, size_t i, const Scroll& s, const MeasureFont& measure);

// The rounds on the screen: first and one past the last.
std::pair<size_t, size_t> visibleRounds(size_t rounds, const Scroll& s);
Hit listHitAt(const std::vector<RoundLine>& rounds, const Scroll& s, CuPoint p);
Tip listTipAt(const std::vector<RoundLine>& rounds, const Scroll& s, CuPoint p, const MeasureFont& measure);

struct EmptyList { Wrapped text; CuRect rect{}; };
EmptyList makeEmpty(const PanelView& v, CuRect view, const MeasureFont& measure);

}  // namespace cunductor::panel
