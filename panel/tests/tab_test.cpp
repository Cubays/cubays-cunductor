// The tab and the window of the panel against a made-up host: what is shown where, and what his clicks come to.
#include <deque>
#include <map>

#include "cunductor/panel.h"
#include "cunductor/panel_texts.h"
#include "view.h"
#include "activity.h"

using namespace cunductor;

static int g_failed = 0, g_passed = 0;
#define CHECK(expr) ((expr) ? (void)++g_passed : (void)(++g_failed, std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr)))

namespace {

struct Canvas {
    bool visible = true, active = true;
    int dirty = 0;
    CuCanvasVisibilityFn shown = nullptr;
    std::string painted;
};
std::map<CuCanvas, Canvas> g_canvases;
std::deque<std::pair<void (*)(void*), void*>> g_posted;
CuCanvasClass g_class{};
int g_light = CU_LIGHT_NONE, g_updates = 0;

std::string g_id, g_title;
uint32_t g_zones = 0;

CuCanvas canvas(uintptr_t n) { return reinterpret_cast<CuCanvas>(n); }

CuHost host()
{
    CuHost h{};
    h.apiVersion = CUBAYS_API_VERSION;
    h.structSize = sizeof h;
    h.log = [](const CuHost*, CuLogLevel, const char*, ...) {};
    h.postToUi = [](const CuHost*, void (*fn)(void*), void* u) { g_posted.push_back({ fn, u }); };
    h.zoneTabRegisterIn = [](const CuHost*, uint32_t zones, const CuZoneTabDesc* d) {
        g_zones = zones;
        g_id = d->id;
        g_title = d->title == std::wstring(L"Cunductor") ? "Cunductor" : "?";
        g_class = *d->canvas;
        return 0;
    };
    h.canvasVisible = [](CuCanvas c) -> int { return g_canvases[c].visible; };
    h.canvasInActiveProject = [](CuCanvas c) -> int { return g_canvases[c].active; };
    h.canvasSetVisibilityCallback = [](CuCanvas c, CuCanvasVisibilityFn f, void*) { g_canvases[c].shown = f; };
    h.canvasBounds = [](CuCanvas) { return CuRect{ 0, 0, 385, 600 }; };
    h.canvasInvalidate = [](CuCanvas c) { ++g_canvases[c].dirty; };
    h.canvasCaptureMouse = [](CuCanvas, int) {};
    h.measureText = [](CuCanvas, const char* s, CuFontRole) { return 6.f * (float)std::string(s).size(); };
    h.styleColor = [](CuColorRole) -> CuColor { return 0xFF202020; };
    h.iconGlyph = [](const char*) -> uint32_t { return 1; };
    h.drawText = [](CuCanvas c, CuRect, const char* s, CuFontRole, CuColor, CuAlign) { g_canvases[c].painted += s + std::string("|"); };
    h.drawFillRect = [](CuCanvas, CuRect, CuColor, float) {};
    h.drawIcon = [](CuCanvas, CuRect, uint32_t, CuColor, float) {};
    h.drawLine = [](CuCanvas, CuPoint, CuPoint, CuColor, float) {};
    h.pushClip = [](CuCanvas, CuRect) {};
    h.popClip = [](CuCanvas) {};
    return h;
}

void posted()
{
    while (!g_posted.empty()) {
        const auto [fn, u] = g_posted.front();
        g_posted.pop_front();
        fn(u);
    }
}
std::string paint(CuCanvas c)
{
    g_canvases[c].painted.clear();
    g_class.paint(g_class.user, c);
    return g_canvases[c].painted;
}
void comes(CuCanvas c, bool active = true)
{
    g_canvases[c].active = active;
    g_class.created(g_class.user, c);
    g_canvases[c].shown(nullptr, c, 1);
}
void click(CuCanvas c, CuPoint at)
{
    for (const CuMouseKind k : { CU_MOUSE_DOWN, CU_MOUSE_UP }) {
        CuMouseEvent e{};
        e.kind = k;
        e.buttons = CU_BUTTON_LEFT;
        e.pos = at;
        g_class.mouse(g_class.user, c, &e);
    }
}

} // namespace

int main()
{
    const CuHost h = host();
    int seen = 0, lost = 0;
    uint64_t opened = 0;
    PanelCallbacks cb;
    cb.light = [](const char* id, int light) {
        CHECK(std::string(id) == "CunductorID");
        g_light = light;
        ++g_updates;
    };
    cb.seen = [&] { ++seen; };
    cb.lost = [&] { ++lost; };
    cb.open = [&](uint64_t r) { opened = r; };
    auto panel = std::make_unique<Panel>(&h, cb);
    CHECK(g_zones == CU_ZONE_RIGHT && g_id == "CunductorID" && g_title == "Cunductor");
    CHECK(!panel->isOpen() && !panel->inSight() && panel->drawn());

    PanelView v;
    CHECK(g_light == CU_LIGHT_IDLE && g_updates == 1);
    v.permission.working = true;
    panel->set(v);
    panel->set(v);
    CHECK(!panel->isOpen() && g_light == CU_LIGHT_WORKING && g_updates == 2);
    v.permission.working = false;
    v.failed = true;
    panel->set(v);
    CHECK(g_light == CU_LIGHT_FAILED);
    v.failed = false;
    v.permission.state = Permission::State::Asked;
    panel->set(v);
    CHECK(g_light == CU_LIGHT_APPROVAL);
    v.permission.state = Permission::State::ReadOnly;
    v.rounds = { { 7, "Bass for the chorus", "14:32, 5 changes, Studio", "Done" } };
    panel->set(v);
    const CuCanvas one = canvas(1), other = canvas(2);
    comes(one);                                     // what was told before the tab was there
    CHECK(seen == 0);                               // never from inside the core's own call
    posted();
    CHECK(seen == 1 && panel->isOpen() && panel->inSight() && !panel->drawn());
    CHECK(paint(one).find("Bass for the chorus") != std::string::npos && panel->drawn());
    click(one, { 100, 130 });
    posted();
    CHECK(opened == 7);

    // Exercise the real content copy, not only the layout computed from a raw view.
    v.waitsFor = "Serum 2";
    panel->set(v);
    CHECK(g_light == CU_LIGHT_WAITING && paint(one).find("Serum 2") != std::string::npos);
    v.waitsFor.clear();
    panel->set(v);
    CHECK(g_light == CU_LIGHT_IDLE && paint(one).find("Serum 2") == std::string::npos);
    v.permission.working = true;
    panel->set(v);
    CHECK(paint(one).find("Working…") != std::string::npos);
    const int dirty = g_canvases[one].dirty;
    g_class.timer(nullptr, one);
    CHECK(g_canvases[one].dirty > dirty);
    v.workHint = "Editing notes";
    panel->set(v);
    CHECK(paint(one).find("Editing notes") != std::string::npos);
    v.permission.working = false;
    panel->set(v);
    CHECK(paint(one).find("Editing notes") == std::string::npos);

    // The window of another open project has no rounds of its own to show, and says so.
    comes(other, false);
    posted();
    CHECK(seen == 2);
    CHECK(paint(other).find("Not the active project") != std::string::npos && paint(other).find("Bass") == std::string::npos);
    v.permission.state = Permission::State::GoAhead;
    panel->set(v);
    CHECK(!panel->drawn() && paint(one).find("Bass") != std::string::npos && paint(other).find("Bass") == std::string::npos && panel->drawn());
    g_canvases[one].active = false;                 // he goes over to it
    g_canvases[other].active = true;
    for (const CuCanvas c : { one, other }) g_class.timer(g_class.user, c);
    CHECK(paint(one).find("Bass") == std::string::npos && paint(other).find("Bass") != std::string::npos);

    // Another language is a new picture of the same.
    panel->set(v);
    CHECK(panel->drawn());
    speak(Language::Japanese);
    panel->set(v);
    CHECK(!panel->drawn() && paint(other).find(texts::kAllow.in[3]) == std::string::npos && paint(other).find(texts::kReadOnly.in[3]) != std::string::npos);
    speak(Language::English);

    // Behind another tab.
    g_canvases[other].visible = false;
    CHECK(panel->isOpen() && !panel->inSight());
    g_canvases[one].visible = false;
    panel->set({});
    CHECK(!panel->isOpen() && panel->drawn());
    g_class.destroyed(g_class.user, one);
    CHECK(!g_canvases[one].shown);

    // The mod is unloaded: the core ends the canvases only after that.
    panel.reset();
    CHECK(!g_canvases[other].shown);
    CHECK(paint(other).empty());
    g_class.timer(g_class.user, other);
    g_class.destroyed(g_class.user, other);
    g_class.created(g_class.user, one);
    posted();
    CHECK(seen == 2 && lost == 0);
    CuHost legacy = host();
    legacy.service = nullptr;
    Panel withoutStrip(&legacy, {});
    withoutStrip.set(v);
    CHECK(!withoutStrip.isOpen());
    std::printf("cunductor-panel-tab-test: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
