#include "paint.h"
#include "activity.h"

#include "cunductor/panel_texts.h"

namespace cunductor::panel {
namespace {

using On = Hit::On;
using Kind = Item::Kind;

CuColor barColour(const Painter& p, const Pointer& pointer, const Hit& hit)
{
    const CuColor bar = p.role(CU_COL_POPUP_BORDER, p.zone, .10f);
    return pointer.down(hit) ? cuOverlay(p.zone, p.ink, .25f) : pointer.over(hit) ? cuOverlay(bar, p.ink, .05f) : bar;
}

// Cubase's section header bar with the change in it.
void header(const Painter& p, const Scene& s, const Body& b, const Item& i, const Change& c, float dy)
{
    const HeaderParts h = headerParts(c, b, i, dy, s.measure);
    const CuColor bar = p.role(CU_COL_POPUP_BORDER, p.zone, .10f), warning = p.role(CU_COL_WARNING), quiet = cuOverlay(bar, p.ink, .60f);
    p.H->drawFillRect(p.c, h.bar, barColour(p, s.pointer, { On::Toggle, c.id }), 3);
    const bool alarm = marked(c.effect) && !dimmed(c), off = dimmed(c), wrong = warns(c);
    if (alarm) p.H->drawFillRect(p.c, { h.bar.x, h.bar.y, 3, h.bar.h }, warning, 1);
    p.icon(h.icon, h.iconName, wrong || alarm ? warning : c.state == ChangeState::Running ? p.role(CU_COL_ACCENT) : quiet, 16);
    p.label(h.title, off ? quiet : p.text);
    p.label(h.state, wrong || alarm ? warning : quiet, CU_ALIGN_RIGHT);
    p.icon(h.chevron, s.content.unfolded(c) ? "popupArrowIcon" : "rightArrowFlatIcon", quiet, s.content.unfolded(c) ? 16.f : 12.f);
}

void textRow(const Painter& p, const Scene& s, const Body& b, const Item& i, const Change& c, float dy)
{
    const TextParts t = textParts(c.rows[i.row], b, i, dy, s.measure);
    const CuColor quiet = cuOverlay(p.zone, p.ink, .60f);
    p.label(t.label, dimmed(c) ? quiet : p.text);
    p.label(t.oldValue, quiet);
    if (t.arrow.w > 0) {                // ours: Cubase has no icon for it
        const CuPoint tip{ t.arrow.x + 13, t.arrow.y + t.arrow.h / 2 };
        p.H->drawLine(p.c, { tip.x - 9, tip.y }, tip, quiet, 1);
        p.H->drawLine(p.c, { tip.x - 3, tip.y - 3 }, tip, quiet, 1);
        p.H->drawLine(p.c, { tip.x - 3, tip.y + 3 }, tip, quiet, 1);
    }
    p.label(t.newValue, dimmed(c) ? quiet : p.text);
}

void dialRow(const Painter& p, const Scene& s, const Body& b, const Item& i, const Change& c, float dy)
{
    const DialParts d = dialParts(c, b, i, dy, s.measure);
    const DialPair v = dialOf(c, i.row);
    const CuColor quiet = cuOverlay(p.zone, p.ink, .60f), fill = p.role(CU_COL_BUTTON_ZONE, p.zone, .15f);
    p.dial(d.dial, v.first.place, v.second.place, dimmed(c));
    p.label(d.parameter, dimmed(c) ? quiet : p.text);
    for (int k = 0; k < 2; ++k) {
        p.label(d.labels[k], p.dim);
        p.label(d.values[k], (k ? v.second : v.first).strong ? p.text : quiet);
    }
    if (d.openButton.w <= 0) return;
    const Hit open{ On::OpenPlugin, c.id, i.row };
    p.raised(d.openButton, fill, p.role(CU_COL_DIVIDER, p.zone, .25f), p.zone, s.pointer.over(open), s.pointer.down(open));
    p.icon(d.openButton, "arrowTopRightIcon", p.role(CU_COL_GLYPH, fill, .80f), 14);
}

}  // namespace

void paintHead(const Painter& p, const Scene& s, const HeadLayout& l, float w)
{
    const PanelView& v = s.content.data();
    const Permission& of = v.permission;
    const CuTabLight light = activity(v);
    const bool waiting = light == CU_LIGHT_WAITING, asked = light == CU_LIGHT_APPROVAL;
    const CuColor quiet = cuOverlay(p.zone, p.ink, .60f), divider = p.role(CU_COL_DIVIDER, p.zone, .25f);
    const CuColor yellow = p.role(CU_COL_BYPASS);
    const CuColor indicator = cuTabLightColor(light, s.now, p.zone, p.role(CU_COL_ACCENT), yellow, p.role(CU_COL_WARNING));
    if (light != CU_LIGHT_IDLE) p.H->drawFillRect(p.c, { 0, 0, 3, l.height }, indicator, 0);
    p.icon(l.icon, l.iconName, quiet, 16);
    const float x = l.icon.x + 12, y = l.icon.y + l.icon.h * .5f + 2;
    p.H->drawFillRect(p.c, { x - 1, y - 1, 10, 10 }, p.zone, 5);
    p.H->drawFillRect(p.c, { x, y, 8, 8 }, indicator, 4);
    p.label(l.heading, p.text);
    if (waiting) {
        const CuRect r = l.lineRect;
        p.H->drawFillRect(p.c, { r.x - 5, r.y - 1, r.w + 10, r.h + 3 }, yellow, 3);
        const CuColor ink = ((yellow >> 8) & 255u) >= 128 ? CU_BLACK : CU_WHITE;
        p.lines(r, l.line, cuOverlay(yellow, ink, .90f));
    } else {
        p.lines(l.lineRect, l.line, asked || of.working ? p.text : quiet);
    }

    const CuColor fill = p.role(CU_COL_BUTTON_ZONE, p.zone, .15f), selected = p.role(CU_COL_SELECTION, p.zone, .30f), edge = p.role(CU_COL_SELECTION_BORDER, p.zone, .40f);
    for (int pass = 0; pass < 2; ++pass)            // the chosen half last: its outline lies over the line they share
        for (int i = 0; i < 2; ++i) {
            const HeadLayout::Button& b = l.modes[i];
            const bool on = (i == 1) == (v.mode == Mode::GoAhead);
            if (on != (pass == 1)) continue;
            const Hit hit{ b.on };
            p.raised(b.rect, on ? selected : fill, on ? edge : divider, p.zone, !on && s.armed && s.pointer.over(hit), !on && s.armed && s.pointer.down(hit));
            p.H->drawText(p.c, b.rect, b.text.c_str(), CU_FONT_LABEL, on ? cuOverlay(selected, p.ink, .80f) : quiet, CU_ALIGN_CENTER);
        }
    if (l.action) {
        const Hit hit{ l.action->on };
        button(p, l.action->rect, l.action->text.c_str(), s.armed, s.pointer.over(hit), s.pointer.down(hit), asked);
    }
    p.H->drawFillRect(p.c, { 0, l.height - 1, w, 1 }, divider, 0);
}

void paintList(const Painter& p, const Scene& s, const ListLayout& l)
{
    if (l.clear.w > 0 || l.audio.w > 0)
        p.H->drawFillRect(p.c, { 0, l.view.y + l.view.h, l.view.w, 1 }, p.role(CU_COL_DIVIDER, p.zone, .25f), 0);
    if (l.audio.w > 0) {
        const bool queued = s.content.data().audioCheck.value_or(false);
        const Hit hit{ On::AudioCheck, queued };
        button(p, l.audio, own(queued ? texts::kAudioQueued : texts::kAudioCheck).c_str(), true, s.pointer.over(hit), s.pointer.down(hit), queued);
    }
    if (l.clear.w > 0) {
        const Hit hit{ On::ClearMarks };
        button(p, l.clear, own(texts::kClearMarks).c_str(), true, s.pointer.over(hit), s.pointer.down(hit));
    }
    const std::vector<RoundLine>& rounds = s.content.data().rounds;
    const CuColor quiet = cuOverlay(p.zone, p.ink, .60f), warning = p.role(CU_COL_WARNING), accent = p.role(CU_COL_ACCENT);
    if (rounds.empty()) {
        const EmptyList e = makeEmpty(s.content.data(), s.scroll.view, s.measure);
        for (size_t i = 0; i < e.text.lines.size(); ++i)
            p.H->drawText(p.c, { e.rect.x, e.rect.y + kLineH * static_cast<float>(i), e.rect.w, kLineH }, e.text.lines[i].c_str(), CU_FONT_BANNER, quiet, CU_ALIGN_CENTER);
        return;
    }
    p.H->pushClip(p.c, s.scroll.view);
    for (auto [i, last] = visibleRounds(rounds.size(), s.scroll); i < last; ++i) {
        const RoundLine& r = rounds[i];
        const RoundParts t = roundParts(r, i, s.scroll, s.measure);
        const bool back = r.look == RoundLine::Look::PutBack, runs = r.look == RoundLine::Look::Running, wrong = r.look == RoundLine::Look::Warns;
        p.H->drawFillRect(p.c, t.bar, barColour(p, s.pointer, { On::Round, r.id }), 3);
        if (runs) p.H->drawFillRect(p.c, { t.bar.x, t.bar.y, 3, t.bar.h }, accent, 1);
        p.icon(t.icon, t.iconName, runs ? accent : wrong ? warning : quiet, 16);
        p.label(t.title, back ? quiet : p.text);
        p.label(t.about, quiet);
        p.label(t.state, runs ? accent : wrong ? warning : back ? p.text : quiet, t.state.rect.x > t.about.rect.x ? CU_ALIGN_RIGHT : CU_ALIGN_LEFT);
        p.icon(t.chevron, "rightArrowFlatIcon", quiet, 12);
    }
    p.H->popClip(p.c);
    scrollbar(p, s.scroll, s.now);
}

void paintOpened(const Painter& p, const Scene& s, const OpenedLayout& l, const Body& b)
{
    const RoundPage& page = *s.content.data().opened;
    const CuColor quiet = cuOverlay(p.zone, p.ink, .60f), warning = p.role(CU_COL_WARNING);
    const Hit back{ On::Back };
    if (s.pointer.over(back)) p.H->drawFillRect(p.c, l.back, cuOverlay(p.zone, p.ink, s.pointer.down(back) ? .25f : .05f), 3);
    p.icon({ l.back.x + 4, l.back.y, 18, l.back.h }, "leftArrowFlatIcon", quiet, 12);
    p.H->drawText(p.c, { l.back.x + 24, l.back.y, l.back.w - 24, l.back.h }, own(texts::kAllRounds).c_str(), CU_FONT_LABEL, p.text, CU_ALIGN_LEFT);

    const float dy = l.view.y - s.scroll.offset;
    const auto [first, last] = visibleItems(b, s.scroll.offset, l.view.h);
    p.H->pushClip(p.c, l.view);
    for (size_t n = first; n < last; ++n) {
        const Item& i = b.items[n];
        const CuRect r = wrappedRect(b, i, dy);
        if (i.kind == Kind::Title) p.lines(r, i.text, p.text, CU_FONT_BANNER);
        if (i.kind == Kind::About || i.kind == Kind::Totals) p.lines(r, i.text, quiet);
        if (i.kind == Kind::Summary) p.lines(r, i.text, p.text);
        if (i.kind < Kind::Header) continue;
        const Change& c = page.changes[i.change];
        switch (i.kind) {
        case Kind::Header: header(p, s, b, i, c, dy); break;
        case Kind::Text: textRow(p, s, b, i, c, dy); break;
        case Kind::Dial: dialRow(p, s, b, i, c, dy); break;
        case Kind::Name: p.lines(r, i.text, p.text); break;
        case Kind::Message: p.lines(r, i.text, warns(c) ? warning : p.text); break;
        case Kind::Warning: p.lines(r, i.text, warning); break;
        default: p.lines(r, i.text, quiet); break;
        }
    }
    p.H->popClip(p.c);
    scrollbar(p, s.scroll, s.now);

    const float below = l.view.y + l.view.h;
    if (below < p.H->canvasBounds(p.c).h) p.H->drawFillRect(p.c, { 0, below, l.view.w, 1 }, p.role(CU_COL_DIVIDER, p.zone, .25f), 0);
    p.lines(l.messageRect, l.message, p.text);
    p.lines(l.newerRect, l.newer, quiet);
    if (l.putBack.w > 0) {
        const Hit hit{ On::PutBack, page.line.id };
        button(p, l.putBack, own(texts::kPutBackRound).c_str(), page.backWorks && s.armed, s.pointer.over(hit), s.pointer.down(hit));
    }
}

}  // namespace cunductor::panel
