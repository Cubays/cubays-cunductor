// A stand-in for Cubase: clocks the test moves and, for the parameter step, one track with one plug-in parameter.
#pragma once

#include "cunductor/edit_host.h"
#include "cunductor/param_step.h"

#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace cunductor::edit::test {

struct FakeHost final : Host, ParamHost {
    uint64_t project = 1;
    uint64_t selectedTrack = 10;
    uint64_t plugin = 100;
    int32_t  generation = 1;
    bool     readable = true;
    double   value = 0.25;
    bool     writeAutomation = false;
    bool     modulated = false;
    bool     readAutomation = false;
    bool     heldReadable = true;
    std::optional<double> curve;  // what Cubase holds when it is not what the plug-in has
    int      lateLooks = 0;       // so often the plug-in still says the old value after a write, -1 = for ever
    double   old = 0;
    int      isLate = 0;

    int64_t steady = 1000;
    int64_t wall = 1700000000000;
    bool    randomWorks = true;
    bool    randomRepeats = false;
    uint32_t randomCounter = 0;

    std::string calls;     // "reset begin perform end " for one write
    int         writes = 0;
    int         observed = 0;
    std::function<double(double)> stored = [](double v) { return v; };  // what the plug-in makes of a write
    std::function<void()>         duringPerform;

    const char* unit = "dB";  // another one = a mode of the plug-in was switched: the same value means something else

    double renamed = -1;      // only this value has another text

    std::string text(double v) const
    {
        if (v == renamed) return "1/4";
        char buf[32];
        std::snprintf(buf, sizeof buf, "%.1f %s", v * 10.0, unit);
        return buf;
    }

    Observation observe(const Target&) override
    {
        ++observed;
        Observation o;
        o.project = project;
        o.selectedTrack = selectedTrack;
        o.plugin = plugin;
        o.generation = generation;
        o.readable = readable;
        const bool stillOld = isLate != 0;
        if (isLate > 0) --isLate;
        o.value = stillOld ? old : value;
        o.text = text(o.value);
        o.writeAutomation = writeAutomation;
        o.modulated = modulated;
        o.readAutomation = readAutomation;
        if (heldReadable) o.held = curve ? *curve : value;
        return o;
    }
    std::string valueText(const Target&, double v) override { return text(v); }
    void resetMergeWindow() override { calls += "reset "; }
    void beginEdit(const Target&) override { calls += "begin "; }
    void performEdit(const Target&, double v) override
    {
        calls += "perform ";
        ++writes;
        old = value, isLate = lateLooks;
        value = stored(v);
        if (duringPerform) duringPerform();
    }
    void endEdit(const Target&) override { calls += "end "; }
    // The Edit History.
    struct Kept {
        uint64_t id = 0;  // 0 = his
        std::string title;
    };
    std::vector<Kept> history;
    int      notNow = 0;  // so often undoTo() says this first
    int      stopsAfter = -1;  // rows, once
    std::function<void()> duringUndo;
    uint64_t nextRow = 0, undoneTo = 0;
    std::string* log = nullptr;

    void note(const char* what) { if (log) *log += what; }
    uint64_t row(const std::string& title) { return history.push_back({ ++nextRow, title }), nextRow; }
    void his(const std::string& title) { history.push_back({ 0, title }); }
    std::vector<HistoryRow> historyRows() override
    {
        std::vector<HistoryRow> all;
        for (size_t i = history.size(); i-- > 0;) all.push_back({ history[i].id, history[i].title });
        return all;
    }
    Progress undoTo(uint64_t id, bool his) override
    {
        if (notNow > 0) return --notNow, note("later "), Progress{ Progress::Status::NotNow, "he types" };
        if (!his)
            for (size_t i = history.size(); i-- > 0 && history[i].id != id;)
                if (!history[i].id) return { Progress::Status::Nothing, {} };
        if (stopsAfter >= 0) {
            note("stops ");
            for (int n = std::exchange(stopsAfter, -1); n-- > 0;) history.pop_back();
            return { Progress::Status::Working, "a dialog is open" };
        }
        note("undo ");
        if (duringUndo) duringUndo();
        undoneTo = id;
        for (bool last = false; !last;) last = history.back().id == id, history.pop_back();
        return { Progress::Status::Done, {} };
    }

    uint64_t activeProject() override { return project; }
    int64_t steadyMs() override { return steady; }
    int64_t wallMs() override { return wall; }
    bool randomBytes(uint8_t* out, size_t size) override
    {
        if (!randomWorks) return false;
        std::memset(out, 0xA5, size);
        if (!randomRepeats) {
            ++randomCounter;
            std::memcpy(out, &randomCounter, sizeof randomCounter);
        }
        return true;
    }
};

}  // namespace cunductor::edit::test
