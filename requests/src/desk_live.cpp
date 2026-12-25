#include "desk_live.h"

#include <windows.h>

#include <bcrypt.h>

#include <memory>

#include "cunductor/edit_history.h"
#include "cunductor/host.h"
#include "cunductor/marks.h"
#include "cunductor/requests.h"
#include "cunductor/transport.h"
#include "cunductor/view.h"
#include "edit_rows.h"
#include "hearing.h"
#include "listening.h"
#include "playback.h"
#include "kept_sounds.h"
#include "sounds.h"

namespace cunductor::requests {
namespace {

struct Live final : edit::Host, PanelWindow {
    Live() : panel(host::table(), callbacks()), desk(outside()), changes(aroundChanges()) {}

    uint64_t activeProject() override { return host::project(); }
    std::vector<edit::HistoryRow> historyRows() override { return rowsToUndo(); }
    edit::Progress undoTo(uint64_t row, bool his) override { return requests::undoTo(row, his); }
    int64_t steadyMs() override { return (int64_t)GetTickCount64(); }
    int64_t wallMs() override
    {
        FILETIME t;
        GetSystemTimePreciseAsFileTime(&t);
        return ((int64_t)t.dwHighDateTime << 32 | t.dwLowDateTime) / 10000 - 11644473600000;
    }
    bool randomBytes(uint8_t* out, size_t size) override
    {
        return BCRYPT_SUCCESS(BCryptGenRandom(nullptr, out, (ULONG)size, BCRYPT_USE_SYSTEM_PREFERRED_RNG));
    }

    void set(const PanelView& v) override { panel.set(v); }
    bool show() override { return panel.show(); }
    bool isOpen() const override { return panel.isOpen(); }
    bool inSight() const override { return panel.inSight(); }
    bool drawn() const override { return panel.drawn(); }

    PanelCallbacks callbacks()
    {
        PanelCallbacks c;
        c.allow = [this] { desk.allow(); };
        c.stop = [this] { desk.stopped(); };
        c.setMode = [this](Mode m) { desk.setMode(m); };
        c.open = [this](uint64_t round) {
            desk.open(round);
            desk.showTracks(round);
        };
        c.clearMarks = [this] { desk.clearMarks(); };
        c.putBack = [this](uint64_t round) { desk.putBack(round); };
        c.openPlugin = [this](uint64_t change) { desk.openPlugin(change); };
        c.lost = [this] { desk.panelLost(); };
        c.seen = [this] {
            host::learnLanguage();      // when the mod starts, Cubase may not have its texts yet
            desk.panelSeen();
        };
        return c;
    }
    Outside outside();
    static ChangeWatch::Outside aroundChanges();

    Panel panel;
    Desk desk;
    ChangeWatch changes;
};

std::unique_ptr<Live> g_live;
constexpr wchar_t kWrote[] = L"CUNDUCTOR_WROTE";        // for the next load of the mod in this Cubase; it ends with it

// Another program can have the number by now: then the silence closes the round.
bool alive(uint32_t process)
{
    const HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, process);
    if (!h) return GetLastError() == ERROR_ACCESS_DENIED;
    const bool runs = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
    CloseHandle(h);
    return runs;
}

Outside Live::outside()
{
    return { *this,
             *this,
             [](int ms) { host::callLater(ms, [] { if (g_live) g_live->desk.tick(); }); },
             host::sharing,
             host::goesAhead,
             host::setGoesAhead,
             host::watchesHim,
             notNow,
             host::undoNotNow,
             host::projectName,
             host::projectFile,
             host::visit,
             host::comesBack,
             alive,
             [](int ms) { Sleep((DWORD)ms); },
             host::keep,
             host::log,
             host::mark,
             host::marksWanted,
             host::selectTracksOf,
             host::editsAt };
}

ChangeWatch::Outside Live::aroundChanges()
{
    return { [] { return (int64_t)GetTickCount64(); }, host::project,
             [](int ms) { host::callIdle(ms, [] { if (g_live) g_live->changes.tick(); }); },
             [] {
                 const auto transport = host::readTransport();
                 return host::notNow().empty() && !(transport && transport->recording);
             },
             GetEnvironmentVariableW(kWrote, nullptr, 0) > 0 };
}

} // namespace

Desk* liveDesk() { return g_live ? &g_live->desk : nullptr; }
ChangeWatch* liveChanges() { return g_live ? &g_live->changes : nullptr; }

void start()
{
    host::learnLanguage();
    g_live = std::make_unique<Live>();
    host::onProjectChanged([] {
        host::learnLanguage();
        if (!g_live) return;
        g_live->desk.projectChanged();
        g_live->changes.projectChanged();
    });
    const auto watch = [] { if (g_live) g_live->changes.setOn(host::watchesHim()); };
    watch();
    host::onWatchChanged(watch);
    g_live->changes.projectChanged();
    host::onShowPanel([] { if (g_live) g_live->desk.showPanel(); });
    host::onModeChanged([] { if (g_live) g_live->desk.modeChanged(); });
    host::onMarksWanted([] { if (g_live) g_live->desk.marksChanged(); });
    if (const std::string kept = host::takeKept(); !kept.empty()) g_live->desk.resume(kept);
}

void stop()
{
    stopSounds();
    dropKeptSounds();
    dropPlayback();
    dropListenings();
    dropHearing();
    if (!g_live) return;
    g_live->desk.shutdown();
    if (!g_live->desk.rounds().all().empty()) SetEnvironmentVariableW(kWrote, L"1");
    g_live.reset();
}

} // namespace cunductor::requests
