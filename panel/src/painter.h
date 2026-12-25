// What the panel is drawn with: Cubase's colours, and the controls made of them.
#pragma once
#include <algorithm>
#include <cmath>

#include "geometry.h"

namespace cunductor::panel {

inline constexpr CuColor kMissing = 0xFFFF00FFu;       // what an older core returns for a role it does not know
inline constexpr float kStart = -135.f, kSweep = 270.f;

// The large knob of Cubase's Modulators: plate r 42, track r 32 to 38, face, pointer 6 wide.
inline constexpr float kPlateR = 42, kArcR = 35, kArcW = 6, kFaceR = 28;

class Painter {
public:
    Painter(const CuHost* host, CuCanvas canvas) : H(host), c(canvas)
    {
        // Light Appearance: text is darker than the zone, overlays are black.
        const bool light = ((role(CU_COL_TEXT) >> 8) & 255u) < ((role(CU_COL_BACKGROUND) >> 8) & 255u);
        ink = light ? CU_BLACK : CU_WHITE;
        zone = role(CU_COL_BACKGROUND);
        panel = role(CU_COL_PANEL);
        text = role(CU_COL_TEXT);
        dim = role(CU_COL_TEXT_DIM);
    }

    CuColor role(CuColorRole r) const { return H->styleColor(r); }
    CuColor role(CuColorRole r, CuColor surface, float a) const
    {
        const CuColor v = H->styleColor(r);
        return v == kMissing ? cuOverlay(surface, ink, a) : v;
    }

    void label(const TextBox& t, CuColor col, CuAlign align = CU_ALIGN_LEFT) const { H->drawText(c, t.rect, t.text.c_str(), t.font, col, align); }

    void lines(CuRect r, const Wrapped& w, CuColor col, CuFontRole font = CU_FONT_LABEL) const
    {
        for (size_t i = 0; i < w.lines.size(); ++i)
            H->drawText(c, { r.x, r.y + kLineH * static_cast<float>(i), r.w + 1, kLineH }, w.lines[i].c_str(), font, col, CU_ALIGN_LEFT);
    }

    void icon(CuRect r, const char* name, CuColor col, float size) const
    {
        if (*name) H->drawIcon(c, r, H->iconGlyph(name), col, size);
    }

    // Raised control: fill, 1 px outline; hover + 5 %, pressed + 25 %.
    void raised(CuRect r, CuColor fill, CuColor edge, CuColor surface, bool hover, bool pressed) const
    {
        H->drawFillRect(c, r, edge, 3);
        H->drawFillRect(c, { r.x + 1, r.y + 1, r.w - 2, r.h - 2 },
                        pressed ? cuOverlay(surface, ink, .25f) : hover ? cuOverlay(fill, ink, .05f) : fill, 2);
    }

    void dial(CuPoint at, double oldV, double newV, bool faded) const
    {
        const CuColor plate = role(CU_COL_KNOB_PLATE, panel, .05f), track = role(CU_COL_KNOB_TRACK);
        const CuColor face = cuOverlay(zone, ink, .15f);
        const CuColor quiet = cuOverlay(plate, ink, .40f);
        const CuColor change = faded ? quiet : role(CU_COL_KNOB_VALUE);
        const float lo = angle(std::min(oldV, newV)), hi = angle(std::max(oldV, newV));

        H->drawCircle(c, at, kPlateR, plate, 1, 0);
        H->drawArc(c, at, kArcR, kStart, kSweep, track, kArcW);
        // Up to the smaller value quiet, from there to the larger one the change itself.
        arc(at, kStart, faded ? kStart : lo, quiet);
        arc(at, lo, hi, change);
        cap(at, hi, +1, track);
        if (lo > kStart) cap(at, lo, -1, faded ? track : quiet);
        cap(at, kStart, -1, plate);
        cap(at, kStart + kSweep, +1, plate);

        // The old place: a notch across the track and a faint pointer. The new one: Cubase's pointer.
        spoke(at, angle(oldV), kArcR - 4, kArcR + 4, plate, 6);
        spoke(at, angle(oldV), kArcR - 3, kArcR + 3, faded ? dim : text, 2);
        H->drawCircle(c, at, kFaceR, face, 1, 0);
        spoke(at, angle(oldV), 6, kFaceR - 4, cuOverlay(face, ink, .30f), 3);
        spoke(at, angle(newV), 6, kFaceR - 4, faded ? cuOverlay(face, ink, .45f) : text, faded ? 3.f : 6.f);
    }

    const CuHost* H;
    CuCanvas c;
    CuColor ink, zone, panel, text, dim;

private:
    static float angle(double v) { return kStart + kSweep * static_cast<float>(v); }
    static CuPoint polar(CuPoint at, float deg, float r)
    {
        const float a = (deg - 90.f) * 3.14159265f / 180.f;
        return { at.x + r * std::cos(a), at.y + r * std::sin(a) };
    }
    void spoke(CuPoint at, float deg, float r0, float r1, CuColor col, float width) const
    {
        H->drawLine(c, polar(at, deg, r0), polar(at, deg, r1), col, width);
    }
    void arc(CuPoint at, float from, float to, CuColor col) const
    {
        if (to - from > .01f) H->drawArc(c, at, kArcR, from, to - from, col, kArcW);
    }
    // drawArc ends round, Cubase's arcs end straight: the half circle beyond the end is covered with what lies behind it.
    void cap(CuPoint at, float deg, int dir, CuColor behind) const
    {
        const float half = kArcW / 2 + .5f;
        const float off = dir * (half / 2) / kArcR * 180.f / 3.14159265f;
        spoke(at, deg + off, kArcR - half, kArcR + half, behind, half);
    }
};

// Cubase's overlay scrollbar; at rest it fades to 0.3.
inline void scrollbar(const Painter& p, const Scroll& s, uint64_t now)
{
    const CuRect thumb = s.thumb();
    if (thumb.h <= 0) return;
    const bool on = s.barActive(now);
    p.H->drawFillRect(p.c, s.track(), on ? p.role(CU_COL_SCROLLBAR_TRACK, p.zone, .25f) : cuOverlay(p.zone, p.ink, .075f), 2);
    p.H->drawFillRect(p.c, thumb, on ? p.role(CU_COL_SCROLLBAR) : cuOverlay(p.zone, p.ink, .29f), 2);
}

// `calls`: it is what he is asked for now, so it has Cubase's accent.
inline void button(const Painter& p, CuRect r, const char* text, bool on, bool hover, bool pressed, bool calls = false)
{
    const CuColor fill = calls && on ? p.role(CU_COL_ACCENT) : p.role(CU_COL_BUTTON_ZONE, p.zone, .15f);
    p.raised(r, fill, calls && on ? fill : p.role(CU_COL_DIVIDER, p.zone, .25f), p.zone, on && hover, on && hover && pressed);
    p.H->drawText(p.c, r, text, CU_FONT_LABEL, !on ? p.dim : calls && !(hover && pressed) ? cuOverlay(fill, CU_BLACK, .80f) : cuOverlay(fill, p.ink, .80f), CU_ALIGN_CENTER);
}

}  // namespace cunductor::panel
