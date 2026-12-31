#include "tab.h"
#include "activity.h"

#include <algorithm>

namespace cunductor::panel {
namespace {

// The core ends the canvases after CubaysModExit, when there is no Tab any more.
Tab* g_tab = nullptr;

// Unique among all mods, and never changed: his place for the tab is kept under it.
constexpr char kTabId[] = "CunductorID";
constexpr int32_t kPriority = 1090;             // after Terminal

}  // namespace

Tab::Tab(const CuHost* host, View::OnClick onClick, std::function<void()> seen, std::function<void(const char*, int)> light)
    : H(host), onClick_(std::move(onClick)), seen_(std::move(seen)), light_(std::move(light))
{
    if (!CU_HOST_HAS_FN(H, zoneTabRegisterIn) || !CU_HOST_HAS_FN(H, canvasSetVisibilityCallback) || !CU_HOST_HAS_FN(H, canvasVisible)) return;
    g_tab = this;
    const CuCanvasClass drawing = canvasClass();
    CuZoneTabDesc d{};
    d.id = kTabId;
    d.title = L"Cunductor";
    d.icon = H->iconGlyph("undoIcon") ? "undoIcon" : "pluginIcon";     // all there is of it where the tab bar is narrow
    d.priority = kPriority;
    d.canvas = &drawing;
    if (const int rc = H->zoneTabRegisterIn(H, CU_ZONE_RIGHT, &d)) H->log(H, CU_LOG_WARN, "there is no tab, the core did not take it (%d)", rc);
    else updateLight(data_);
}

Tab::~Tab()
{
    if (g_tab == this) g_tab = nullptr;
    for (const auto& [c, view] : views_) H->canvasSetVisibilityCallback(c, nullptr, nullptr);
}

CuCanvasClass Tab::canvasClass()
{
    CuCanvasClass k{};
    k.paint = [](void*, CuCanvas c) { if (View* v = g_tab ? g_tab->of(c) : nullptr) v->onPaint(); };
    k.mouse = [](void*, CuCanvas c, const CuMouseEvent* e) { if (View* v = g_tab ? g_tab->of(c) : nullptr) v->onMouse(*e); };
    k.timer = [](void*, CuCanvas c) {
        View* v = g_tab ? g_tab->of(c) : nullptr;
        if (!v || !g_tab->H->canvasVisible(c)) return;
        v->set(g_tab->dataFor(c));              // another project may have become the active one
        v->onTimer();
    };
    k.created = [](void*, CuCanvas c) { if (g_tab) g_tab->created(c); };
    k.destroyed = [](void*, CuCanvas c) { if (g_tab) g_tab->destroyed(c); };
    // No `key`: every key goes on to Cubase as a key command.
    return k;
}

void Tab::created(CuCanvas c)
{
    std::unique_ptr<View>& v = views_[c] = std::make_unique<View>(H, onClick_);
    v->attach(c);
    v->set(dataFor(c));
    H->canvasSetVisibilityCallback(c, [](void*, CuCanvas of, int on) {
        View* view = g_tab ? g_tab->of(of) : nullptr;
        if (!view) return;
        view->setVisible(on != 0);
        if (on) g_tab->seen_();
    }, nullptr);
}

void Tab::destroyed(CuCanvas c)
{
    H->canvasSetVisibilityCallback(c, nullptr, nullptr);
    views_.erase(c);
}

View* Tab::of(CuCanvas c) const
{
    const auto v = views_.find(c);
    return v == views_.end() ? nullptr : v->second.get();
}

// While Cubase cannot tell, it is taken for the one of the active project.
bool Tab::ofActiveProject(CuCanvas c) const { return !CU_HOST_HAS_FN(H, canvasInActiveProject) || H->canvasInActiveProject(c) != 0; }

// The rounds are those of the active project: the window of another one says so instead of showing them as its own.
PanelView Tab::dataFor(CuCanvas c) const
{
    if (ofActiveProject(c)) return data_;
    PanelView v;
    v.mode = data_.mode;
    v.permission = data_.permission;
    v.elsewhere = true;
    return v;
}

void Tab::updateLight(const PanelView& v)
{
    const int next = activity(v);
    if (lastLight_ == next || g_tab != this) return;
    if (light_) light_(kTabId, next);
    lastLight_ = next;
}

void Tab::set(const PanelView& v)
{
    updateLight(v);
    data_ = v;
    for (const auto& [c, view] : views_) view->set(dataFor(c));
}

bool Tab::isOpen() const
{
    return std::any_of(views_.begin(), views_.end(), [this](const auto& v) { return H->canvasVisible(v.first) != 0; });
}

bool Tab::inSight() const
{
    return std::any_of(views_.begin(), views_.end(), [this](const auto& v) { return H->canvasVisible(v.first) && ofActiveProject(v.first); });
}

bool Tab::drawn() const
{
    return std::none_of(views_.begin(), views_.end(), [this](const auto& v) { return H->canvasVisible(v.first) && !v.second->drawn(); });
}

}  // namespace cunductor::panel
