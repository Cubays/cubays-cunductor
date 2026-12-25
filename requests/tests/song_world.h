// The desk of desk_world.h over the made-up Cubase of the host piece: a task goes from the client's JSON into the project.
#pragma once
#include <algorithm>

#include "cunductor/fake_cubase.h"
#include "cunductor/host.h"
#include "cunductor/marks.h"
#include "cunductor/song_part.h"
#include "cunductor/song_track.h"
#include "cunductor/view.h"
#include "cunductor/what_changed.h"
#include "desk_world.h"
#include "edit_rows.h"
#include "steps/list.h"

namespace cunductor::requests {

// Of every kind of step the tests take: how often it named what it writes, and how often nothing.
struct Named { int things = 0, nothing = 0; };
inline std::map<std::string, Named> g_named;

struct SongWorld;
inline SongWorld* g_song = nullptr;     // whose desk hears of a project switch

struct SongWorld {
    host::FakeCubase cubase;
    World w;
    int asked = 0;
    std::string key;
    Json refusal;                       // of the step that could not be made: {"step","reason","why"}

    SongWorld()
    {
        w.turn = [this] { cubase.turn(); };
        w.projectNow = host::project;
        w.visitNow = host::visit;
        w.nameNow = host::projectName;
        w.fileNow = host::projectFile;
        w.comesBackNow = host::comesBack;
        w.rowsNow = rowsToUndo;
        w.undoNow = undoTo;
        w.undoNotNow = host::undoNotNow;
        w.markNow = host::mark;
        w.marksWantedNow = host::marksWanted;
        w.showNow = host::selectTracksOf;
        w.editsNow = host::editsAt;
        cubase.closeWindows = [this] { w.panelGoes(); };
        host::onProjectChanged([] { if (g_song) g_song->w.desk->projectChanged(); });
        g_song = this;
    }
    ~SongWorld() { g_song = nullptr; }

    std::string track(const std::string& name) { return host::trackId(cubase.track(name)->handle); }

    // As the "task" request does it. steps: a JSON list, ' for ".
    Json propose(std::string steps)
    {
        std::replace(steps.begin(), steps.end(), '\'', '"');
        const std::optional<Json> list = Json::parse(steps);
        if (!list) return Json::object().set("state", "bad json in the test");
        refusal = {};
        Ask a;
        a.key = key = "k" + std::to_string(++asked);
        a.client = kStudio;
        a.task.title = "Add a bass";
        a.task.project = host::project();
        TaskDraft draft;
        for (size_t i = 0; i < list->items().size(); ++i)
            if (auto no = addStep(a, draft, list->items()[i], i)) return refusal = std::move(*no);
        for (size_t i = 0; i < a.asked.size(); ++i) {
            Named& n = g_named[a.asked[i]["kind"].str()];
            ++(a.touched[i].empty() ? n.nothing : n.things);
        }
        if (auto done = nothingToDo(a)) return std::move(*done);
        return w.hold(std::move(a));
    }
    // "reason: why" of the one step that is refused.
    std::string refused(const std::string& steps)
    {
        const Json j = propose(steps);
        const std::vector<Json>& all = j["steps"].items();
        if (j["state"].str() == "done" && !all.empty() && all[0]["state"].str() == "already_so") return "no_change: " + all[0]["why"].str();
        if (j["reason"].isNull()) { w.press("Stop"); return "taken"; }
        return j["reason"].str() + ": " + j["why"].str();
    }
    void run(const std::string& steps)
    {
        const Json j = propose(steps);
        CHECK(j["state"].str() == "running");
        if (j["state"].str() != "running") return (void)printf("  %s\n  %s\n", steps.c_str(), j.dump().c_str());
        w.click();
    }
    // Something of his on top of the Edit History: else Cubase's Undo takes all of ours back, whatever he did to it without a row.
    void his() { cubase.edit("His", [](host::FakeCubase&) {}); }
    void putBack()
    {
        const bool offered = w.press("Put back");
        CHECK(offered);
        if (!offered) printf("  %s, %s\n", w.lines().c_str(), result().dump().c_str());
        w.run();
    }
    // A second later: the desk looks at the project again.
    void later()
    {
        cubase.turn();
        w.now += 1000;
        w.due = -1;
        w.desk->tick();
    }
    Json result() { return w.status(key); }
    Json step(size_t i) { return result()["steps"].items()[i]; }
    std::string stepState(size_t i) { return step(i)["state"].str(); }
};

} // namespace cunductor::requests
