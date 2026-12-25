// A made-up Cubase, clock and panel around the real desk, book and rounds.
//
// The tests of the steps go through it as he and a client would: propose() is a round of its own, held back as long as a dialog
// is open in Cubase; click() closes that dialog, so what happens in between is what he does after the check and before the write.
#pragma once
#include <set>
#include <utility>

#include "check.h"
#include "cunductor/texts.h"
#include "desk.h"
#include "marks.h"

namespace cunductor::requests {

using edit::Result;

// A dial: writes `to` into `*value`.
struct Dial final : edit::Step {
    double* value;
    double from, to;
    Result reads = Result::Applied, readsBack = Result::Applied;
    std::string shows;                  // for the value it has after the write
    bool hangs = false;                 // cannot tell what the put back did
    edit::Refusal backRefused = edit::Refusal::None;
    Dial(double* v, double t) : value(v), from(*v), to(t) {}

    static std::string text(double v) { return std::to_string((int)(v * 100)) + " %"; }
    edit::Description describe() const override
    {
        edit::Description d;
        d.replaces = true;
        d.noun = "parameter";
        d.target = { "Vox", "Comp", "Mix" };
        d.old = { text(from), from };
        d.wanted = { text(to), to };
        return d;
    }
    edit::Check check() override
    {
        if (*value != from) return { edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} };
        return { edit::Check::Verdict::Go, edit::Refusal::None, {} };
    }
    edit::Progress write() override { *value = to; return { edit::Progress::Status::Done, {} }; }
    std::optional<edit::Reading> readBack() override
    {
        return edit::Reading{ reads, edit::Value{ shows.empty() ? text(*value) : shows, *value }, reads == Result::TakenBack ? "automation controls this parameter" : "" };
    }
    edit::Check checkPutBack(bool over) override
    {
        if (backRefused != edit::Refusal::None) return { edit::Check::Verdict::Refuse, backRefused, {} };
        if (*value == from) return { edit::Check::Verdict::Nothing, edit::Refusal::None, {} };
        if (*value == to) return { edit::Check::Verdict::Go, edit::Refusal::None, {} };
        return { over ? edit::Check::Verdict::Go : edit::Check::Verdict::Refuse, over ? edit::Refusal::None : edit::Refusal::ValueChanged, {}, edit::Value{ text(*value), *value }, {} };
    }
    edit::Progress putBack() override { *value = from; return { edit::Progress::Status::Done, {} }; }
    std::optional<edit::Reading> readPutBack() override
    {
        if (hangs) return std::nullopt;
        return edit::Reading{ readsBack, edit::Value{ text(*value), *value }, {} };
    }
};

// What the entry of the last round says.
enum class TaskState { Pending, Running, Done, Stopped, Refused, PuttingBack, PutBack, PutBackPart };

inline const Client kStudio{ 1, "Studio" };

struct World final : edit::Host, PanelWindow {
    static Words held() { return say("a dialog is open in Cubase"); }

    uint64_t project = 1, visits = 1;
    std::string name = "Song";
    bool ahead = true;                  // the mode
    bool shares = true;
    bool watches = true;                // his changes
    bool returns = true;                // the core knows a project again that was away
    std::set<uint32_t> gone;            // clients that are not there any more
    int64_t now = 1000;
    uint64_t random = 0;
    Words going;
    std::string kept, log;
    int due = -1;

    bool isUp = false;                  // the panel
    int stubborn = 0;                   // so often it does not open
    int opened = 0;                     // how often it did
    bool tabSeen = false;               // its tab is on the screen
    bool drawnNow = true;
    PanelView view;                     // what it was told last
    struct Steps { std::vector<Change> steps; } shown, last;    // the changes when the task was taken, and now

    uint64_t round = 0;                 // the last one
    std::vector<double> values = { 0.1, 0.2, 0.3 };
    std::vector<Dial*> dials;
    std::function<void()> turn;         // before each tick
    std::optional<Desk> desk;

    // What is behind it in a test over the made-up Cubase.
    std::function<uint64_t()> projectNow, visitNow;
    std::function<std::string()> nameNow, fileNow;
    std::function<bool(uint64_t)> comesBackNow;
    std::function<std::vector<edit::HistoryRow>()> rowsNow;
    std::function<edit::Progress(uint64_t, bool)> undoNow;
    std::function<Words()> undoNotNow;
    std::function<bool(const host::Marked&)> markNow;
    std::function<bool()> marksWantedNow;
    std::function<void(const host::Marked&)> showNow;
    std::function<std::string()> editsNow;
    int rowsRead = 0;

    World() { start(); }
    void start()                        // also a reload: the old panel goes with the old desk
    {
        isUp = false;
        view = {};
        last = {};
        desk.emplace(Outside{ *this, *this, [this](int ms) { due = ms; }, [this] { return shares; }, [this] { return ahead; }, [this](bool on) { ahead = on; }, [this] { return watches; },
                              [this] { return going; }, [this] { return undoNotNow ? undoNotNow() : Words(); }, [this] { return nameNow ? nameNow() : project ? name : std::string(); }, [this] { return fileNow ? fileNow() : std::string(); }, [this] { return visitNow ? visitNow() : visits; },
                              [this](uint64_t p) { return comesBackNow ? comesBackNow(p) : returns; }, [this](uint32_t p) { return !gone.contains(p); }, [this](int ms) { now += ms; },
                              [this](const std::string& s) { kept = s; }, [this](const std::string& s) { log += s + '\n'; },
                              [this](const host::Marked& m) { return markNow && markNow(m); }, [this] { return !marksWantedNow || marksWantedNow(); }, [this](const host::Marked& m) { if (showNow) showNow(m); },
                              [this] { return editsNow ? editsNow() : std::string(); } });
    }

    uint64_t activeProject() override { return projectNow ? projectNow() : project; }
    std::vector<edit::HistoryRow> historyRows() override { ++rowsRead; return rowsNow ? rowsNow() : std::vector<edit::HistoryRow>(); }
    edit::Progress undoTo(uint64_t row, bool his) override { return undoNow ? undoNow(row, his) : edit::Progress{ edit::Progress::Status::Nothing, {} }; }
    int64_t steadyMs() override { return now; }
    int64_t wallMs() override { return now; }
    bool randomBytes(uint8_t* out, size_t n) override
    {
        ++random;
        for (size_t i = 0; i < n; ++i) out[i] = i < sizeof random ? (uint8_t)(random >> 8 * i) : 0;
        return true;
    }

    void set(const PanelView& v) override
    {
        view = v;
        lookForMarks(v);
        if (v.opened) last.steps = v.opened->changes;
    }
    bool show() override
    {
        if (stubborn > 0) return --stubborn, false;
        opened += !isUp;
        return isUp = true;
    }
    bool isOpen() const override { return isUp || tabSeen; }
    bool inSight() const override { return tabSeen; }
    bool drawn() const override { return drawnNow; }
    void panelGoes() { if (std::exchange(isUp, false)) desk->panelLost(); }      // the core closes it

    // Another project becomes active, 0 = none is.
    void switchTo(uint64_t to, const std::string& called = "Other")
    {
        panelGoes();
        project = to;
        name = called;
        ++visits;
        desk->projectChanged();
    }

    Ask dialsAsk(const std::string& key, std::vector<size_t> which = { 0 }, uint64_t content = 7, Client client = kStudio)
    {
        Ask a;
        a.key = key;
        a.content = content;
        a.client = std::move(client);
        a.task.title = "Softer";
        a.task.project = activeProject();
        dials.clear();
        for (size_t i : which) {
            auto d = std::make_unique<Dial>(&values[i], values[i] + 0.5);
            dials.push_back(d.get());
            a.task.steps.push_back(std::move(d));
        }
        return a;
    }
    Json propose(const std::string& key, std::vector<size_t> which = { 0 }, uint64_t content = 7) { return hold(dialsAsk(key, std::move(which), content)); }
    bool goesOn = false;                // the client's round is not over between two tasks
    Json hold(Ask a)
    {
        if (!goesOn && !desk->occupied()) finish();
        const bool mine = going.empty();
        if (mine) going = held();
        Json r = desk->propose(std::move(a));
        if (r["state"].str() == "running" && !r.has("repeated")) {
            desk->showPanel();
            desk->open(round = view.rounds.at(0).id);
            shown = last;
        } else if (mine && !desk->occupied()) {
            going.clear();
        }
        return r;
    }
    void finish(const std::string& summary = {}) { desk->done(kStudio, summary, {}); }

    // One turn of the timer.
    void step()
    {
        now += std::exchange(due, -1);
        if (turn) turn();
        desk->tick();
    }
    // ... until nothing is due within a second.
    void run()
    {
        for (int i = 0; i < 1000 && due >= 0 && due < 1000; ++i) step();
    }

    // His click, or the dialog that he closes. False = there is no such button now.
    bool press(const std::string& button)
    {
        now += 1000;
        if (button == "Apply") {
            if (!desk->occupied()) return false;
            if (going == held()) going.clear();
            desk->tick();
            if (going.empty()) step();
            return true;
        }
        if (button == "Stop") {
            if (!view.permission.working) return false;
            desk->stopped();
            if (going == held()) going.clear();
            return true;
        }
        if (button != "Put back") return false;
        lookAtRound();
        if (!view.opened || !view.opened->offersBack || !view.opened->backWorks) return false;
        desk->putBack(round);
        return true;
    }
    void click() { CHECK(press("Apply")); run(); }
    bool offers(const std::string& button) { return button == "Stop" ? view.permission.working : (lookAtRound(), view.opened && view.opened->offersBack); }
    // His round on the panel, over when nothing runs.
    void lookAtRound()
    {
        if (!goesOn && !desk->occupied()) finish();
        if (!isUp) desk->showPanel();
        desk->open(round);
    }
    TaskState windowState()
    {
        lookAtRound();
        const std::string s = view.opened ? view.opened->line.state : "";
        return s.starts_with("Done") ? TaskState::Done : s.starts_with("Stopped") ? TaskState::Stopped : s == "Nothing changed" ? TaskState::Refused : s == "Put back" ? TaskState::PutBack
             : s == "Put back in part" || s == "Not put back" ? TaskState::PutBackPart : s == "Putting back" ? TaskState::PuttingBack : s == "Working" ? TaskState::Running : TaskState::Pending;
    }
    std::string heading() { return lookAtRound(), view.opened ? view.opened->line.state : ""; }
    std::string message()
    {
        lookAtRound();
        return view.permission.working ? view.permission.what : view.opened ? view.opened->message : "";
    }
    // The round's sentence and those of its changes.
    std::string said()
    {
        std::string s = message();
        for (const Change& c : last.steps) s += " " + c.message;
        return s;
    }
    std::string stepMessage(size_t i) { return lookAtRound(), i < last.steps.size() ? last.steps[i].message : "no such change"; }
    std::string totals() { return lookAtRound(), view.opened ? view.opened->totals : ""; }
    // "Softer: Done | Softer: Put back | "
    std::string lines() const
    {
        std::string s;
        for (const RoundLine& l : view.rounds) s += l.title + ": " + l.state + " | ";
        return s;
    }

    Json status(const std::string& key) { return desk->status({}, key).value_or(Json()); }
    std::string state(const std::string& key) { return status(key)["state"].str() + ' ' + status(key)["reason"].str(); }
};

} // namespace cunductor::requests
