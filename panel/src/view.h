// The panel on a canvas: paints the content, scrolls it and turns mouse input into clicks. Knows no window.
#pragma once
#include "paint.h"

namespace cunductor::panel {

// A button that decides something works only after it has been on the screen this long: a click that was under way for something
// else, or the second half of a double click, is over by then, and he has seen what appeared.
constexpr uint64_t kArmMs = 800;

class View {
public:
    using OnClick = std::function<void(const Hit&)>;        // all but Toggle, which stays in here
    View(const CuHost* host, OnClick onClick) : H(host), onClick_(std::move(onClick)) {}

    bool set(const PanelView& v);                          // false = it was the same
    const PanelView& data() const { return content_.data(); }
    bool drawn() const { return !stale_; }                  // what it was told last has been painted

    void attach(CuCanvas c) { canvas_ = c; }
    void detached();                                        // the core destroys it: no call with it any more
    void setVisible(bool on);                               // hidden or minimised: no timer runs then, only this tells
    void onPaint();
    void onMouse(const CuMouseEvent& e);
    void onTimer();

private:
    void arrange();                                         // the layout for the content and the size as they are
    Hit hitAt(CuPoint p, uint64_t now) const;
    void setHover(CuPoint at, bool in, uint64_t now);
    void press(const CuMouseEvent& e, uint64_t now);
    void release();
    bool armed(uint64_t now) const { return visible_ && now >= std::max(visibleSince_, changedAt_) + kArmMs; }
    Scroll& scroll() { return data().opened ? pageScroll_ : listScroll_; }
    const Scroll& scroll() const { return data().opened ? pageScroll_ : listScroll_; }
    MeasureFont measure() const { return [this](const std::string& s, CuFontRole f) { return H->measureText(canvas_, s.c_str(), f); }; }
    void repaint() { if (canvas_) H->canvasInvalidate(canvas_); }

    const CuHost* H;
    CuCanvas canvas_ = nullptr;
    OnClick onClick_;
    Content content_;
    HeadLayout head_;
    OpenedLayout opened_;
    ListLayout list_;
    Body body_;
    bool stale_ = true;                                     // the body is not that of the content
    Language language_ = Language::English;                 // of what is painted
    bool painted_ = false;                                  // the layout is that of the screen
    Scroll listScroll_, pageScroll_;
    bool follow_ = true;                                    // the changes go along with the one that runs until he scrolls himself
    std::optional<size_t> followed_;
    Pointer pointer_;
    std::string tip_;
    bool visible_ = false, shownArmed_ = false, shownBar_ = false;
    uint64_t visibleSince_ = 0, changedAt_ = 0;             // changedAt_: the head has another button since
};

uint64_t nowMs();

}  // namespace cunductor::panel
