#include "view.h"
#include "activity.h"
#include "cunductor/panel_texts.h"

#include <windows.h>

namespace cunductor::panel {

using On = Hit::On;

namespace {

bool decides(On on) { return on == On::ReadOnly || on == On::GoAhead || on == On::Allow || on == On::Stop || on == On::PutBack; }

// Which button the head has: one that has just taken another's place waits.
int buttonOf(const Permission& p)
{
    using P = Permission::State;
    return p.working ? 1 : p.state == P::ReadOnly || p.state == P::Asked ? 2 : p.state == P::Allowed ? 3 : 0;
}

}  // namespace

uint64_t nowMs() { return GetTickCount64(); }       // goes on while the computer sleeps

bool View::set(const PanelView& v)
{
    const int button = buttonOf(data().permission);
    const uint64_t page = data().opened ? data().opened->line.id : 0;
    if (!content_.set(v) && language_ == spoken()) return false;
    if (buttonOf(data().permission) != button) {
        changedAt_ = nowMs();
        if (decides(pointer_.pressed.on)) release();
    }
    if (const uint64_t now = data().opened ? data().opened->line.id : 0; now != page) {
        release();
        pageScroll_ = {};
        follow_ = true;
        followed_.reset();
        painted_ = false;
    } else if (pointer_.pressed.on == On::Round) {
        release();                                          // the lines may have moved
    }
    stale_ = true;
    repaint();
    return true;
}

void View::detached()
{
    canvas_ = nullptr;
    pointer_ = {};
    listScroll_.grab.reset();
    pageScroll_.grab.reset();
    tip_.clear();
    visible_ = painted_ = false;
    stale_ = true;
}

void View::setVisible(bool on)
{
    if (on && !visible_) visibleSince_ = nowMs();
    visible_ = on;
}

void View::arrange()
{
    const CuRect all = H->canvasBounds(canvas_);
    head_ = makeHead(data(), all.w, measure());
    const CuRect page{ 0, head_.height, all.w, std::max(0.f, all.h - head_.height) };
    if (!data().opened) {
        list_ = makeList(data(), page, measure());
        listScroll_.fit(list_.view, listHeight(data().rounds.size(), page.w));
    } else {
        opened_ = makeOpened(*data().opened, page, measure());
        if (stale_ || body_.w != all.w) body_ = makeBody(content_, all.w, measure());
        const std::optional<size_t> at = content_.atWork();
        if (at != followed_) {
            followed_ = at;
            if (at && follow_ && !pageScroll_.grab) pageScroll_.offset = offsetFor(body_, *at, pageScroll_.offset, opened_.view.h);
        }
        pageScroll_.fit(opened_.view, body_.height);
    }
    language_ = spoken();
    stale_ = false;
    painted_ = true;
}

void View::onPaint()
{
    const uint64_t now = nowMs();
    arrange();
    shownArmed_ = armed(now);
    shownBar_ = scroll().barActive(now);
    const Painter p(H, canvas_);
    const Scene s{ content_, pointer_, scroll(), measure(), now, shownArmed_ };
    paintHead(p, s, head_, H->canvasBounds(canvas_).w);
    if (data().opened) paintOpened(p, s, opened_, body_);
    else paintList(p, s, list_);
}

Hit View::hitAt(CuPoint p, uint64_t now) const
{
    if (!painted_ || stale_) return {};
    Hit h = panel::hitAt(head_, p);
    if (h.on == On::Nothing && !data().opened && inside(list_.audio, p)) h = { On::AudioCheck, data().audioCheck.value_or(false) };
    if (h.on == On::Nothing && !data().opened && inside(list_.clear, p)) h = { On::ClearMarks };
    if (h.on == On::Nothing) h = data().opened ? openedHitAt(content_, opened_, body_, pageScroll_.offset, p, measure()) : listHitAt(data().rounds, listScroll_, p);
    if (decides(h.on) && !armed(now)) return {};
    if (h.on == On::PutBack && !data().opened->backWorks) return {};
    return h;
}

void View::setHover(CuPoint at, bool in, uint64_t now)
{
    const Hit hit = in ? hitAt(at, now) : Hit{};
    if (hit != pointer_.hover) {
        pointer_.hover = hit;
        repaint();
    }
    if (!CU_HOST_HAS_FN(H, canvasSetTooltip)) return;
    Tip t;
    if (in && painted_ && !stale_) {
        t = tipAt(head_, at);
        if (hit.on == On::AudioCheck) t = { own(texts::kAudioCheckTip), list_.audio };
        if (t.text.empty()) t = data().opened ? openedTipAt(content_, opened_, body_, pageScroll_.offset, at, measure()) : listTipAt(data().rounds, listScroll_, at, measure());
    }
    if (t.text == tip_) return;
    tip_ = t.text;
    H->canvasSetTooltip(canvas_, tip_.empty() ? nullptr : tip_.c_str(), tip_.empty() ? nullptr : &t.rect);
}

void View::release()
{
    if (pointer_.pressed.on == On::Nothing && !scroll().grab) return;
    pointer_.pressed = {};
    listScroll_.grab.reset();
    pageScroll_.grab.reset();
    if (canvas_) H->canvasCaptureMouse(canvas_, 0);
}

void View::press(const CuMouseEvent& e, uint64_t now)
{
    setHover(e.pos, true, now);
    if (scroll().press(e.pos, now)) follow_ = false;
    else pointer_.pressed = pointer_.hover;
    if (scroll().grab || pointer_.pressed.on != On::Nothing) H->canvasCaptureMouse(canvas_, 1);
    repaint();
}

void View::onMouse(const CuMouseEvent& e)
{
    if (!canvas_) return;
    const uint64_t now = nowMs();
    switch (e.kind) {
    case CU_MOUSE_MOVE:
        if (scroll().grab) {
            scroll().drag(e.pos, now);
            repaint();
        } else {
            setHover(e.pos, true, now);
        }
        break;
    case CU_MOUSE_LEAVE: setHover({}, false, now); break;
    case CU_MOUSE_CAPTURE_LOST:
        pointer_.pressed = {};
        scroll().grab.reset();
        repaint();
        break;
    case CU_MOUSE_WHEEL:
        if (scroll().wheel(e.wheelY, now)) {
            follow_ = false;
            repaint();
            setHover(e.pos, true, now);
        }
        break;
    case CU_MOUSE_DOWN:
        if (e.buttons == CU_BUTTON_LEFT) press(e, now);
        break;
    case CU_MOUSE_DOUBLE:                   // the second press of a double click: one more fold or page of the scrollbar, no decision
        if (e.buttons == CU_BUTTON_LEFT && !decides(hitAt(e.pos, now).on)) press(e, now);
        break;
    case CU_MOUSE_UP: {
        if (e.buttons != CU_BUTTON_LEFT) break;
        const Hit pressed = pointer_.pressed;
        release();
        repaint();
        if (pressed.on == On::Nothing || hitAt(e.pos, now) != pressed) break;
        if (pressed.on == On::Toggle) {
            content_.toggle(pressed.id);
            stale_ = true;
            repaint();
        } else {
            onClick_(pressed);
        }
        break;
    }
    default: break;
    }
}

void View::onTimer()
{
    const uint64_t now = nowMs();
    if (activity(data()) == CU_LIGHT_WORKING || armed(now) != shownArmed_ || scroll().barActive(now) != shownBar_) repaint();
}

}  // namespace cunductor::panel
