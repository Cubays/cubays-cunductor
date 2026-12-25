// Draws the panel on a canvas with Cubase's colour roles.
#pragma once
#include "head.h"
#include "list.h"
#include "opened.h"
#include "painter.h"

namespace cunductor::panel {

struct Pointer {
    Hit hover, pressed;
    bool over(const Hit& h) const { return hover == h; }
    bool down(const Hit& h) const { return hover == h && pressed == h; }
};

struct Scene {
    const Content& content;
    const Pointer& pointer;
    const Scroll& scroll;
    MeasureFont measure;
    uint64_t now;
    bool armed;                         // the buttons that decide something work
};

void paintHead(const Painter& p, const Scene& s, const HeadLayout& l, float w);
void paintList(const Painter& p, const Scene& s, const ListLayout& l);
void paintOpened(const Painter& p, const Scene& s, const OpenedLayout& l, const Body& b);

}  // namespace cunductor::panel
