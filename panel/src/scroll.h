// A list that moves under a fixed part of the window, with Cubase's overlay scrollbar. Pure arithmetic.
#pragma once
#include <cubays/cubays.h>

#include <algorithm>
#include <cstdint>
#include <optional>

namespace cunductor::panel {

inline bool inside(CuRect r, CuPoint p) { return p.x >= r.x && p.y >= r.y && p.x < r.x + r.w && p.y < r.y + r.h; }

struct Scroll {
    static constexpr float kNotch = 60;                 // three rows
    static constexpr uint64_t kBarRestMs = 250;         // the bar fades after this

    CuRect view{};                      // of the window
    float content = 0;                  // the list's height
    float offset = 0;
    std::optional<float> grab;          // the thumb is held: the mouse's place on it
    uint64_t used = 0;

    float most() const { return std::max(0.f, content - view.h); }
    CuRect track() const { return { view.x + view.w - 8, view.y + 3, 4, view.h - 6 }; }
    CuRect thumb() const                // empty when everything fits
    {
        if (most() <= 0) return {};
        const CuRect t = track();
        const float h = std::min(t.h, std::max(24.f, t.h * view.h / content));
        return { t.x, t.y + (t.h - h) * std::clamp(offset / most(), 0.f, 1.f), t.w, h };
    }
    bool barActive(uint64_t now) const { return grab || now - used < kBarRestMs; }

    void fit(CuRect v, float height)
    {
        view = v;
        content = height;
        offset = std::clamp(offset, 0.f, most());
    }
    void to(float o, uint64_t now)
    {
        offset = std::clamp(o, 0.f, most());
        used = now;
    }
    // True = it was meant for the bar. After it the mouse is held while `grab` is set.
    bool press(CuPoint p, uint64_t now)
    {
        const CuRect r = track(), t = thumb();
        if (t.h <= 0 || !inside({ r.x - 4, r.y, r.w + 8, r.h }, p)) return false;
        if (inside({ t.x - 4, t.y, t.w + 8, t.h }, p)) {
            grab = p.y - t.y;
            used = now;
        } else {
            to(offset + (p.y < t.y ? -1.f : 1.f) * view.h, now);        // a page
        }
        return true;
    }
    void drag(CuPoint p, uint64_t now)
    {
        const float way = track().h - thumb().h;
        if (grab && way > 0) to((p.y - *grab - track().y) / way * most(), now);
    }
    bool wheel(float y, uint64_t now)
    {
        if (grab || most() <= 0) return false;
        to(offset - y * kNotch, now);
        return true;
    }
};

}  // namespace cunductor::panel
