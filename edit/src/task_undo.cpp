// Cubase's own Undo for what a click takes back: whatever it is, in one go, while only rows of ours lie on top of the Edit History, or
// also through his when he has agreed.
#include "entry.h"

#include <algorithm>
#include <map>
#include <set>

namespace cunductor::edit {

// From the unit whose turn it is on, also in the tasks after this one. True = the turn is over: something is gone, or it is tried again.
bool TaskBook::undoRows(Entry& entry)
{
    std::vector<Entry*> tasks = { &entry };
    for (const std::string& id : back_)
        if (Entry* next = find(id)) tasks.push_back(next);

    // Undo of its row brings nothing back, see Step::lost: gone through, but not for its own sake.
    const auto isLost = [](Entry* e, size_t step) { return e->receipt.steps[step].inPlace() && e->steps[step]->lost(); };
    std::set<uint64_t> ours, taken;
    std::map<uint64_t, uint64_t> backs;     // the row of a put back by itself, and the one it took back: Undo goes through both or neither
    bool newer = false;
    for (const auto& e : entries_) {
        newer |= std::find(tasks.begin(), tasks.end(), e.get()) != tasks.end();
        for (const Entry::Unit& u : e->units)
            if (newer && u.backRow) backs[u.backRow] = u.row, taken.insert(u.row);
    }
    std::vector<std::pair<Entry*, size_t>> waits;       // go back by themselves after the Undo
    [&] {
        for (Entry* e : tasks)
            for (size_t n = e->units.size() - (e == &entry ? e->cursor : 0); n-- > 0;) {
                if (!e->inPlace(e->units[n])) {
                    if (e->units[n].row && !e->units[n].backRow) ours.insert(e->units[n].row);     // it did not show
                    continue;
                }
                const std::vector<size_t>& steps = e->units[n].steps;
                if (!e->units[n].row) {
                    if (!his_) return;              // goes back by itself, and nothing older before it
                    for (size_t i : steps) waits.push_back({ e, i });
                    continue;
                }
                // One of those brings back what this one was done to.
                if (!waits.empty() && std::any_of(steps.begin(), steps.end(), [&](size_t i) { return isLost(e, i); })) return;
                const bool some = std::any_of(steps.begin(), steps.end(), [&](size_t i) { return e->receipt.steps[i].inPlace() && !isLost(e, i); });
                (some ? ours : taken).insert(e->units[n].row);
            }
    }();
    if (ours.empty()) return false;
    std::set<uint64_t> gone, passed, halves;
    uint64_t last = 0;
    std::vector<std::string> foreign;
    size_t above = 0;                       // of them, those above `last`
    for (const HistoryRow& r : host_.historyRows()) {
        if (his_ && !r.id) {
            foreign.push_back(r.title);
            continue;
        }
        const auto back = backs.find(r.id);
        if (back != backs.end()) halves.insert(back->second);
        else if (!ours.count(r.id) && !taken.count(r.id)) break;
        passed.insert(r.id);
        halves.erase(r.id);
        if (ours.count(r.id) && halves.empty()) gone = passed, last = r.id, above = foreign.size();
    }
    if (!last) return false;

    std::set<std::pair<Entry*, size_t>> lost;       // while something of ours waits on a track, nobody can tell it from his there
    for (Entry* e : tasks)
        for (const Entry::Unit& unit : e->units)
            if (unit.row && gone.count(unit.row))
                for (size_t i : unit.steps)
                    if (isLost(e, i)) lost.insert({ e, i });
                    else if (e->receipt.steps[i].inPlace()) {
                        auto& also = e->receipt.steps[i].alsoGone;
                        also.clear();
                        if (!waits.empty()) continue;
                        auto extra = e->steps[i]->alsoGoes();
                        if (running_ != &entry) return true;
                        // Native Undo would take later edits with it. Let startPutBack check each step and its dependencies.
                        if (!his_ && !extra.empty()) return false;
                        also = std::move(extra);
                    }
    for (const auto& [e, i] : waits) {
        e->stood.resize(e->steps.size());
        if (!e->stood[i]) e->stood[i] = e->steps[i]->there() != false && !e->steps[i]->lost();
    }
    const auto foreignNow = [&] {
        const std::vector<HistoryRow> rows = host_.historyRows();
        return (size_t)std::count_if(rows.begin(), rows.end(), [](const HistoryRow& r) { return !r.id; });
    };
    const size_t before = above ? foreignNow() : 0;
    const Progress undone = host_.undoTo(last, above > 0);
    if (running_ != &entry) return true;
    if (above) {
        const size_t went = std::min(above, before - std::min(before, foreignNow()));
        entry.receipt.undoneHis.insert(entry.receipt.undoneHis.end(), foreign.begin(), foreign.begin() + (ptrdiff_t)went);
    }
    if (undone.status != Progress::Status::Done && undone.status != Progress::Status::NotNow)
        for (const HistoryRow& r : host_.historyRows()) gone.erase(r.id);
    if (undone.status == Progress::Status::NotNow || (undone.status == Progress::Status::Working && gone.empty())) {
        if (hold(entry, undone.detail)) return true;
        for (size_t i : entry.unit().steps)
            if (entry.receipt.steps[i].inPlace()) {
                entry.attempt(i) = {};
                entry.attempt(i).refusal = Refusal::StepRefused;
                entry.attempt(i).detail = undone.detail;
            }
        entry.advance();
        return true;
    }
    if (gone.empty()) return false;
    entry.again = his_ && !gone.count(entry.unit().row);

    const int64_t now = host_.wallMs();
    int64_t settle = 0;
    undone_.clear();
    settled_.clear();
    for (Entry* e : tasks) {
        bool any = false;
        const size_t first = undone_.size();
        for (Entry::Unit& unit : e->units) {
            if (!gone.count(unit.row)) continue;
            any = true;
            unit.backRow = 0;
            unit.undoneBack.clear();
            for (size_t i : unit.steps) {
                if (lost.count({ e, i })) {
                    const Check why = e->steps[i]->checkPutBack(false);
                    e->receipt.steps[i].back = {};
                    e->receipt.steps[i].back.refusal = reasonOf(why);
                    e->receipt.steps[i].back.detail = why.detail;
                    continue;
                }
                settle = std::max(settle, e->limits[i].settleMs);
                e->receipt.steps[i].back = {};
                e->receipt.steps[i].back.result = Result::Applied;
                e->receipt.steps[i].back.writtenMs = e->receipt.steps[i].back.readMs = now;
                e->receipt.steps[i].there.reset();
                e->steps[i]->undone();
                undone_.insert(undone_.begin() + (ptrdiff_t)first, { e->receipt.id, i });
            }
        }
        if (!any || e == &entry) continue;
        if (e->receipt.state != State::PutBack) e->beforeBack = std::exchange(e->receipt.state, State::PutBack);    // its turn still comes, and finds what is left
        e->receipt.putBackMs = e->receipt.putBackDoneMs = now;
    }
    entry.phase = Entry::Phase::Reading;            // there is nothing to read, but Cubase shows it a moment later
    entry.readAt = host_.steadyMs() + settle;
    return true;
}

// Of a step that had to wait for that Undo: what it was done to can have gone with it, and then there is nothing left of it.
void TaskBook::wentAlong(Entry& entry, size_t step)
{
    if (step >= entry.stood.size() || !entry.stood[step]) return;
    entry.stood[step] = false;
    StepRecord& record = entry.receipt.steps[step];
    if (!record.inPlace() || (entry.steps[step]->there() != false && !entry.steps[step]->lost())) return;
    record.back = {};
    record.back.result = Result::NothingThere;
    record.there.reset();
    record.lost = false;
}

std::vector<TaskBook::Stays> TaskBook::wouldStay(const std::vector<std::string>& ids)
{
    std::set<uint64_t> ours, reached;
    for (const std::string& id : ids)
        if (const Entry* e = find(id))
            for (const Entry::Unit& u : e->units) ours.insert({ u.row, u.backRow });
    for (const HistoryRow& r : host_.historyRows()) {
        if (r.id && !ours.count(r.id)) break;
        reached.insert(r.id);
    }
    std::vector<Stays> all;
    for (const std::string& id : ids) {
        Entry* e = find(id);
        if (!e) continue;
        look(id);
        for (const Entry::Unit& u : e->units) {
            if (!u.batch || (u.row && reached.count(u.row))) continue;
            for (size_t i : u.steps) {
                if (!e->receipt.steps[i].inPlace() || e->steps[i]->checkPutBack(true).verdict == Check::Verdict::Nothing) continue;
                if (const Words why = e->steps[i]->onlyByUndo(); !why.empty()) all.push_back({ id, i, why });
            }
        }
    }
    return all;
}

Above TaskBook::above(const std::string& id)
{
    Above above;
    const std::vector<HistoryRow> rows = host_.historyRows();
    std::set<uint64_t> ours, base;
    bool on = false;
    for (const auto& e : entries_) {
        const bool first = e->receipt.id == id;
        on |= first;
        if (!on || e->receipt.project != host_.activeProject()) continue;
        look(e->receipt.id);
        bool any = false;
        for (const Entry::Unit& unit : e->units) {
            if (unit.backRow) ours.insert({ unit.row, unit.backRow });      // Undo goes through both
            if (!e->inPlace(unit)) {
                if (!Entry::stands(unit, rows)) continue;       // else it is ours and not in the way
                any = true;
                ours.insert(unit.row);
                continue;
            }
            any = true;
            if (unit.row) ours.insert(unit.row);
            if (unit.row && first) base.insert(unit.row);
        }
        any |= std::any_of(e->receipt.steps.begin(), e->receipt.steps.end(), [](const StepRecord& s) { return s.replaced; });
        if (any && !first) above.tasks.insert(above.tasks.begin(), e->receipt.id);
    }
    const size_t of = base.size();
    Words foreign;
    size_t counted = 0;
    bool other = false, blocked = false;        // a row of ours that is not of these: an older task that went back by itself
    for (const HistoryRow& r : rows) {
        base.erase(r.id);
        if (!ours.erase(r.id)) {
            other = true;
            if (!r.id) above.his.push_back(r.title);
            if (!r.id && foreign.empty()) foreign = r.title.empty() ? say("a change without a name") : Words(r.title);
        } else {
            above.inTheWay = foreign;               // one of ours lies below it
            counted = above.his.size();
            blocked = other;
        }
        if (ours.empty()) break;
    }
    above.his.resize(counted);
    if (blocked && above.inTheWay.empty()) above.tasks.clear();     // no Undo through it: the task goes back by itself, and alone
    return base.size() == of ? Above{} : above;    // Undo does not know it: it goes back by itself
}

}  // namespace cunductor::edit
