#include "list.h"

#include "cunductor/panel_texts.h"

namespace cunductor::panel {
namespace {

CuRect barOf(size_t i, const Scroll& s)
{
    return { kMargin, s.view.y - s.offset + kGap + roundPitch(s.view.w) * static_cast<float>(i), s.view.x + s.view.w - 2 * kMargin - kBarSpace, roundH(s.view.w) };
}

const char* iconOf(RoundLine::Look l)
{
    switch (l) {
    case RoundLine::Look::Running: return "rightArrowFlatIcon";
    case RoundLine::Look::Done: return "checkmarkIcon";
    case RoundLine::Look::Warns: return "warningIcon";
    case RoundLine::Look::PutBack: return "undoIcon";
    }
    return "";
}

}  // namespace

ListLayout makeList(const PanelView& v, CuRect page, const MeasureFont& measure)
{
    ListLayout l{ page };
    if (!v.marks && !v.audioCheck) return l;
    const float room = std::max(0.f, page.w - 2 * kMargin);
    const auto width = [&](const Text& t) { return std::min(room, measure(own(t), CU_FONT_LABEL) + 24); };
    float y = page.y + page.h - kMargin - kControlH;
    if (v.marks) {
        const float bw = width(texts::kClearMarks);
        l.clear = { page.x + page.w - kMargin - bw, y, bw, kControlH };
    }
    if (v.audioCheck) {
        const float bw = std::max(width(texts::kAudioCheck), width(texts::kAudioQueued));
        if (v.marks && bw + kGap + l.clear.w > room) y -= kControlH + kGap;
        if (y >= page.y) l.audio = { page.x + kMargin, y, bw, kControlH };
    }
    l.view.h = std::max(0.f, y - 8 - page.y);
    return l;
}

RoundParts roundParts(const RoundLine& r, size_t i, const Scroll& s, const MeasureFont& measure)
{
    RoundParts p;
    p.bar = barOf(i, s);
    p.icon = { p.bar.x + 8, p.bar.y, 18, p.bar.h };
    p.iconName = iconOf(r.look);
    p.chevron = { p.bar.x + p.bar.w - 22, p.bar.y, 18, p.bar.h };
    const float begin = p.icon.x + p.icon.w + 8, end = p.chevron.x - 4;
    p.title = box(measure, { begin, p.bar.y + 3, end - begin, 18 }, r.title);
    const bool three = s.view.w < kMinW;
    const float sw = std::min(three ? end - begin : (end - begin) / 2, measure(r.state, CU_FONT_LABEL) + 1);
    p.state = box(measure, { three ? begin : end - sw, p.bar.y + (three ? 39 : 21), sw, 18 }, r.state);
    p.about = box(measure, { begin, p.bar.y + 21, three ? end - begin : end - sw - 8 - begin, 18 }, r.about);
    return p;
}

std::pair<size_t, size_t> visibleRounds(size_t rounds, const Scroll& s)
{
    const auto at = [&](float y) { return static_cast<size_t>(std::clamp((y - kGap) / roundPitch(s.view.w), 0.f, static_cast<float>(rounds))); };
    return { at(s.offset), std::min(rounds, at(s.offset + s.view.h) + 1) };
}

Hit listHitAt(const std::vector<RoundLine>& rounds, const Scroll& s, CuPoint p)
{
    if (!inside(s.view, p)) return {};
    for (auto [i, last] = visibleRounds(rounds.size(), s); i < last; ++i)
        if (inside(barOf(i, s), p)) return { Hit::On::Round, rounds[i].id };
    return {};
}

Tip listTipAt(const std::vector<RoundLine>& rounds, const Scroll& s, CuPoint p, const MeasureFont& measure)
{
    Tip t;
    if (!inside(s.view, p)) return t;
    for (auto [i, last] = visibleRounds(rounds.size(), s); i < last; ++i) {
        const RoundParts r = roundParts(rounds[i], i, s, measure);
        if (tipOf(r.title, p, t) || tipOf(r.about, p, t) || tipOf(r.state, p, t)) break;
    }
    return t;
}

EmptyList makeEmpty(const PanelView& v, CuRect view, const MeasureFont& measure)
{
    EmptyList e;
    const float w = std::max(1.f, std::min(300.f, view.w - 2 * kMargin));
    e.text = wrapText(own(v.elsewhere ? texts::kElsewhere : texts::kNoRounds), w, 2, inFont(measure, CU_FONT_BANNER));
    e.rect = { view.x + (view.w - w) / 2, view.y + std::max(kGap, (view.h - height(e.text)) * .4f), w, height(e.text) };
    return e;
}

}  // namespace cunductor::panel
