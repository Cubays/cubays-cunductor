#include "head.h"

#include <cmath>

#include "cunductor/panel_texts.h"

namespace cunductor::panel {
namespace {

using P = Permission::State;
constexpr float kIcon = 24, kPad = 24;      // beside a button's text
constexpr float kOneLine = 400;             // from this width on the sentence fits on one line

const char* iconOf(const Permission& p)
{
    if (p.working || p.state == P::Allowed) return "unlockIcon";
    if (p.state == P::Asked) return "warningIcon";
    return p.state == P::GoAhead ? "unlockIcon" : "lockIcon";
}

}  // namespace

HeadLayout makeHead(const PanelView& v, float w, const MeasureFont& measure)
{
    HeadLayout l;
    const Permission& p = v.permission;
    const float x = kMargin + kIcon, inner = std::max(1.f, w - kMargin - x);
    float y = kMargin;
    const size_t lines = w >= kOneLine ? 1 : 2;
    const float under = kLineH * static_cast<float>(lines);
    l.line = wrapText(lineOf(p), inner, lines, inFont(measure, CU_FONT_LABEL));
    if (l.line.lines.empty()) y += std::floor(under / 2);       // a heading by itself stands in the middle of the room for both
    l.icon = { kMargin, y, 18, kRowH };
    l.iconName = iconOf(p);
    l.heading = box(measure, { x, y, inner, kRowH }, headingOf(p), CU_FONT_BANNER);
    l.lineRect = { x, y + kRowH, inner, height(l.line) };
    y = kMargin + kRowH + under + 8;

    float mx = kMargin;
    const auto wide = [&](const std::string& text, float pad) { return measure(text, CU_FONT_LABEL) + pad; };
    for (int i = 0; i < 2; ++i) {
        std::string text = own(i ? texts::kGoAhead : texts::kReadOnly);
        const float mw = wide(text, 20);
        l.modes[i] = { i ? Hit::On::GoAhead : Hit::On::ReadOnly, { mx, y, mw, kControlH }, std::move(text) };
        mx += mw - 1;                       // one line between the two
    }
    // Beside the modes, or under them where the longest of its texts has no room there.
    float most = 0;
    for (const Text* t : { &texts::kAllow, &texts::kEndRound, &texts::kStop }) most = std::max(most, wide(own(*t), kPad));
    const bool below = mx + kGap + most > w - kMargin;
    if (below) y += kControlH + kGap;
    const bool allow = !p.working && (p.state == P::ReadOnly || p.state == P::Asked);
    if (p.working || allow || p.state == P::Allowed) {
        std::string text = own(p.working ? texts::kStop : allow ? texts::kAllow : texts::kEndRound);
        const float bw = below ? w - 2 * kMargin : std::max(80.f, wide(text, kPad));
        l.action = { allow ? Hit::On::Allow : Hit::On::Stop, { w - kMargin - bw, y, bw, kControlH }, std::move(text) };
    }
    l.height = y + kControlH + kMargin;
    return l;
}

Hit hitAt(const HeadLayout& l, CuPoint p)
{
    if (l.action && inside(l.action->rect, p)) return { l.action->on };
    for (const HeadLayout::Button& b : l.modes)
        if (inside(b.rect, p)) return { b.on };
    return {};
}

Tip tipAt(const HeadLayout& l, const Permission& of, CuPoint p)
{
    Tip t;
    if (!tipOf(l.heading, p, t)) tipOf(l.line, l.lineRect, lineOf(of), p, t);
    return t;
}

}  // namespace cunductor::panel
