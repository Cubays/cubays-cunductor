#include <windows.h>

#include <vector>

#include "tab.h"

namespace cunductor {

using panel::Hit;
using On = panel::Hit::On;

struct Panel::Impl : std::enable_shared_from_this<Panel::Impl> {
    struct Event { enum What { Click, Lost, Seen } what = Click; Hit hit; };

    Impl(const CuHost* host, PanelCallbacks callbacks)
        : H(host), cb(std::move(callbacks)), view(host, [this](const Hit& h) { post({ Event::Click, h }); }),
          tab(host, [this](const Hit& h) { post({ Event::Click, h }); }, [this] { post({ Event::Seen, {} }); }, cb.light) {}

    const CuHost* H;
    PanelCallbacks cb;
    panel::View view;                   // in the window
    panel::Tab tab;
    CuFloatWindow win = nullptr;
    bool shut = false;
    std::vector<Event> events;

    bool available() const
    {
        return CU_HOST_HAS_FN(H, floatWindowCreate) && CU_HOST_HAS_FN(H, floatWindowDestroy) && CU_HOST_HAS_FN(H, floatWindowHwnd) &&
               CU_HOST_HAS_FN(H, floatWindowSetAlwaysOnTop);        // newer than the editor windows
    }

    // ---- the callbacks, one after the other from the UI queue
    void post(const Event& e)
    {
        events.push_back(e);
        if (events.size() > 1) return;
        auto* ref = new std::weak_ptr<Impl>(weak_from_this());
        H->postToUi(H, [](void* p) {
            std::unique_ptr<std::weak_ptr<Impl>> r(static_cast<std::weak_ptr<Impl>*>(p));
            if (auto self = r->lock()) self->drain();
        }, ref);
    }

    void drain()
    {
        std::vector<Event> todo;
        todo.swap(events);
        for (const Event& e : todo) {
            if (shut) return;
            switch (e.what) {
            case Event::Click: clicked(e.hit); break;
            case Event::Lost: call(cb.lost); break;
            case Event::Seen: call(cb.seen); break;
            }
        }
    }

    void clicked(const Hit& h)
    {
        switch (h.on) {
        case On::Allow: call(cb.allow); break;
        case On::Stop: call(cb.stop); break;
        case On::ReadOnly: call(cb.setMode, Mode::ReadOnly); break;
        case On::GoAhead: call(cb.setMode, Mode::GoAhead); break;
        case On::Round: call(cb.open, h.id); break;
        case On::Back: call(cb.open, uint64_t{ 0 }); break;
        case On::PutBack: call(cb.putBack, h.id); break;
        case On::OpenPlugin: call(cb.openPlugin, h.id); break;
        case On::AudioCheck: call(cb.audioCheck); break;
        case On::ClearMarks: call(cb.clearMarks); break;
        case On::Toggle:
        case On::Nothing: break;
        }
    }

    template <class F, class... A> static void call(const F& f, A... a) { if (f) f(a...); }

    // ---- the window
    CuCanvasClass canvasClass()         // it keeps `this`
    {
        CuCanvasClass k{};
        k.user = this;
        k.paint = [](void* u, CuCanvas) { static_cast<Impl*>(u)->view.onPaint(); };
        k.mouse = [](void* u, CuCanvas, const CuMouseEvent* e) { static_cast<Impl*>(u)->view.onMouse(*e); };
        k.timer = [](void* u, CuCanvas) { static_cast<Impl*>(u)->view.onTimer(); };
        k.created = [](void* u, CuCanvas c) {
            auto* s = static_cast<Impl*>(u);
            s->view.attach(c);
            // Minimised or hidden: no timer runs then, only this tells.
            if (CU_HOST_HAS_FN(s->H, canvasSetVisibilityCallback))
                s->H->canvasSetVisibilityCallback(c, [](void* w, CuCanvas, int on) { static_cast<Impl*>(w)->view.setVisible(on != 0); }, s);
        };
        k.destroyed = [](void* u, CuCanvas) { static_cast<Impl*>(u)->view.detached(); };
        // No `key`: every key, Enter and Space among them, goes on to Cubase as a key command.
        return k;
    }

    bool createWindow()
    {
        const CuCanvasClass drawing = canvasClass();
        CuFloatWindowDesc d{};
        d.structSize = sizeof d;
        d.title = "Cunductor";
        d.w = panel::kWindowW;
        d.h = panel::kWindowH;
        d.minW = panel::kMinW;
        d.minH = panel::kMinH;
        d.onClose = [](void* u, CuFloatWindow) {
            static_cast<Impl*>(u)->win = nullptr;       // his click on the cross
            return 0;
        };
        d.onDestroyed = [](void* u, CuFloatWindow) {
            auto* s = static_cast<Impl*>(u);
            if (std::exchange(s->win, nullptr)) s->post({ Event::Lost, {} });
        };
        d.user = this;
        d.flags = CU_FLOATWIN_EDITOR;   // passes unused keys to Cubase; the owned kind keeps them and always activates itself
        d.canvas = &drawing;
        d.rectKey = "panel";
        win = H->floatWindowCreate(H, nullptr, &d);
        if (!win) return false;
        // Above Cubase's project window, without a taskbar button.
        H->floatWindowSetAlwaysOnTop(win, 1);
        return true;
    }

    // floatWindowShow activates the window while Cubase is in front: typing in a Cubase text field would go to the window and
    // from there to Cubase as key commands. So the window is shown without activation, in front of Cubase's own windows but
    // behind another program's that lie above them.
    bool show()
    {
        if (!available() || (!win && !createWindow())) return false;
        const HWND h = static_cast<HWND>(H->floatWindowHwnd(win));
        if (!h) return false;
        SetWindowPos(h, topOfThisProcess(h), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        ShowWindow(h, SW_SHOWNOACTIVATE);
        return true;
    }

    // The window to go behind so that `self` is the first of this process's ordinary windows.
    static HWND topOfThisProcess(HWND self)
    {
        for (HWND w = GetTopWindow(nullptr), above = nullptr; w; w = GetWindow(w, GW_HWNDNEXT)) {
            if (w == self) continue;
            DWORD pid = 0;
            GetWindowThreadProcessId(w, &pid);
            const bool topmost = (GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
            if (!topmost && pid == GetCurrentProcessId() && IsWindowVisible(w)) return above ? above : HWND_TOP;
            above = topmost ? nullptr : w;      // behind a topmost window would make this one topmost
        }
        return HWND_TOP;
    }

    bool drawn() const
    {
        const HWND h = win ? static_cast<HWND>(H->floatWindowHwnd(win)) : nullptr;
        return tab.drawn() && (view.drawn() || !h || !IsWindowVisible(h) || IsIconic(h));
    }
};

Panel::Panel(const CuHost* host, PanelCallbacks callbacks) : impl_(std::make_shared<Impl>(host, std::move(callbacks))) {}

Panel::~Panel()
{
    impl_->shut = true;                 // what is queued by the window's end is dropped
    if (const CuFloatWindow w = std::exchange(impl_->win, nullptr)) impl_->H->floatWindowDestroy(w);
}

void Panel::set(const PanelView& v)
{
    impl_->view.set(v);
    impl_->tab.set(v);
}

bool Panel::show() { return impl_->show(); }
bool Panel::inSight() const { return impl_->tab.inSight(); }
bool Panel::isOpen() const { return impl_->win || impl_->tab.isOpen(); }
bool Panel::drawn() const { return impl_->drawn(); }

}  // namespace cunductor
