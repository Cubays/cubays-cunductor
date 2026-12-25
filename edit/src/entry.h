// The book's own record of one task.
#pragma once

#include "cunductor/task_book.h"
#include "cunductor/texts.h"

#include <algorithm>
#include <optional>
#include <utility>

namespace cunductor::edit {

// Why a check that did not say Go stops things; a step that names no reason is refused all the same.
inline Refusal reasonOf(const Check& check)
{
    if (check.verdict == Check::Verdict::Later) return Refusal::CannotCheck;
    return check.refusal == Refusal::None ? Refusal::StepRefused : check.refusal;
}

inline Words stays(const Description& what) { return say("\"{0}\" stays", what.title.empty() ? what.target.back() : what.title); }

struct TaskBook::Entry {
    enum class Phase { Next, Working, Reading };

    std::vector<std::unique_ptr<Step>> steps;
    std::vector<Limits>                limits;  // taken at proposal time
    Receipt                            receipt;

    // What is written in one go: a step, or all steps of a batch.
    struct Unit {
        std::vector<size_t>    steps;  // in the order of the task
        std::shared_ptr<Batch> batch;
        uint64_t               row = 0;  // of the Edit History, 0 = none
        uint64_t               backRow = 0;  // of a put back by itself; 0 = none, Cubase's Undo took it back
        std::vector<Attempt>   undoneBack;   // he has undone that one: what it had come to, per step of the unit
    };
    std::vector<Unit> units;  // in the order in which they run

    // while it runs
    Phase   phase = Phase::Next;
    size_t  cursor = 0;    // units dealt with in this direction
    int64_t readAt = 0;    // steady clock
    int64_t deadline = 0;  // steady clock
    int64_t noneSince = 0;  // steady clock: since when no project is active, 0 = one is
    Words   notNow;     // why the unit is tried again at readAt, "" = it is not
    int64_t notNowSince = 0;  // steady clock
    State   beforeBack = State::Done;   // what it was when the first put back began
    Batch*  open = nullptr;
    bool    stopAsked = false;  // no further step
    std::vector<bool> over;     // per step: he has agreed that it goes back whatever he did to it since
    std::vector<bool> stood;    // per step without a row: it was there right before Cubase's Undo of the others
    bool    again = false;      // the unit is still to come: the Undo in its turn was about others

    bool        backwards() const { return receipt.state == State::PuttingBack; }
    Unit&       unit() { return units[backwards() ? units.size() - 1 - cursor : cursor]; }

    bool inPlace(const Unit& u) const
    {
        return std::any_of(u.steps.begin(), u.steps.end(), [&](size_t i) { return receipt.steps[i].inPlace(); });
    }

    // A row it has made is in the Edit History and none of its steps in place: one did not show, or a later task has replaced it. Not
    // one that has gone back by itself, with a row of its own above.
    static bool stands(const Unit& u, const std::vector<HistoryRow>& rows)
    {
        return u.row && !u.backRow && std::any_of(rows.begin(), rows.end(), [&](const HistoryRow& r) { return r.id == u.row; });
    }
    bool rowStands(const std::vector<HistoryRow>& rows) const
    {
        return std::any_of(units.begin(), units.end(), [&](const Unit& u) { return !inPlace(u) && stands(u, rows); });
    }

    // What is built on a step goes where that one goes.
    void agree(const std::vector<size_t>& asked)
    {
        over.assign(steps.size(), false);
        for (size_t i : asked)
            if (i < over.size()) over[i] = true;
        for (size_t i = 0; i < over.size(); ++i)
            for (size_t needed : receipt.shown.steps[i].what.needs) over[i] = over[i] || over[needed];
    }

    // A later step that stays where it is and was built on `step`. goes(i): it is on its way back.
    template <class Goes> std::optional<size_t> staysOn(size_t step, Goes goes) const
    {
        for (size_t later = step + 1; later < receipt.steps.size(); ++later) {
            const std::vector<size_t>& needs = receipt.shown.steps[later].what.needs;
            if (receipt.steps[later].inPlace() && !goes(later) && std::find(needs.begin(), needs.end(), step) != needs.end()) return later;
        }
        return std::nullopt;
    }

    Attempt& attempt(size_t step)
    {
        StepRecord& record = receipt.steps[step];
        return backwards() ? record.back : record.apply;
    }

    void advance()
    {
        ++cursor;
        phase = Phase::Next;
        notNow.clear();
        notNowSince = 0;
    }

    // Nothing of the batch that is being written is done. False = Cubase could not take it back.
    bool drop()
    {
        if (!open) return true;
        const bool clean = std::exchange(open, nullptr)->abort();
        endWrites(clean);
        return clean;
    }
    // What was written of a batch that did not get through.
    void endWrites(bool clean)
    {
        for (size_t i : unit().steps)
            if (attempt(i).running) {
                attempt(i) = {};
                if (!clean) attempt(i).result = Result::Unknown;
            }
    }

    void addUnits()
    {
        std::vector<size_t> place;
        size_t fence = 0;       // no unit before it takes a later step: what a `keeps` step sees is what the order says
        for (size_t i = 0; i < steps.size(); ++i) {
            const std::shared_ptr<Batch> batch = steps[i]->batch();
            size_t u = units.size();
            if (batch)
                for (size_t k = units.size(); k-- > fence;)
                    if (units[k].batch == batch) {
                        u = k;
                        break;
                    }
            // Not before something it is built on.
            for (size_t needed : receipt.shown.steps[i].what.needs)
                if (u < units.size() && place[needed] > u) u = units.size();
            if (u == units.size()) units.push_back({ {}, batch, 0 });
            units[u].steps.push_back(i);
            place.push_back(u);
            if (receipt.shown.steps[i].what.keeps) fence = units.size();
        }
    }
    bool inOneUnit(size_t a, size_t b) const
    {
        for (const Unit& u : units) {
            const auto has = [&](size_t i) { return std::find(u.steps.begin(), u.steps.end(), i) != u.steps.end(); };
            if (has(a)) return has(b);
        }
        return false;
    }
};

}  // namespace cunductor::edit
