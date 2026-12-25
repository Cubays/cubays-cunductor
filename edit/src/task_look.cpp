// What is in the project of tasks that are over, and who took away what is not: he, or a later task of ours.
#include "entry.h"

#include <algorithm>
#include <set>
#include <utility>

namespace cunductor::edit {
namespace {

constexpr size_t kMostLooked = 500;     // steps, in one turn

}  // namespace

// Whether a newer task has made the same change.
bool TaskBook::madeAnew(const Entry& entry, size_t step) const
{
    const Description& what = entry.receipt.shown.steps[step].what;
    bool newer = false;
    for (const auto& e : entries_) {
        if (newer && e->receipt.project == entry.receipt.project)
            for (size_t i = 0; i < e->steps.size(); ++i) {
                const Description& other = e->receipt.shown.steps[i].what;
                if (other.action == what.action && other.noun == what.noun && other.target == what.target &&
                    e->receipt.steps[i].apply.result != Result::None && e->steps[i]->there() == true) return true;
            }
        newer |= e.get() == &entry;
    }
    return false;
}

// Of a step that went back and looks as it did before that: whether he has done it again. Its place can also have gone with an
// older task, and then a deleted part is just as absent.
bool TaskBook::doneAgain(const Entry& entry, size_t step)
{
    for (const Entry::Unit& unit : entry.units) {
        if (!unit.row || std::find(unit.steps.begin(), unit.steps.end(), step) == unit.steps.end()) continue;
        bool done = false;
        for (const HistoryRow& r : host_.historyRows()) {
            if (unit.backRow && r.id == unit.backRow) return false;
            done |= r.id == unit.row;
        }
        if (!done) return false;
    }
    return !madeAnew(entry, step);
}

bool TaskBook::look(const std::string& id)
{
    Entry* entry = find(id);
    if (!entry) return false;
    bool changed = lookAt(*entry);
    std::set<std::string> by;
    for (const StepRecord& s : entry->receipt.steps)
        if (s.there == false && !s.takenBy.empty() && s.takenBy != id) by.insert(s.takenBy);
    for (const std::string& other : by)
        if (Entry* e = find(other)) lookAt(*e);
    for (size_t i = 0; i < entry->steps.size(); ++i) {
        const bool now = isReplaced(*entry, i);
        changed |= std::exchange(entry->receipt.steps[i].replaced, now) != now;
    }
    return changed;
}

// He undoes a put back that was written by itself, and the task is what it was before it; or he does it again.
bool TaskBook::followBacks(Entry& entry)
{
    if (std::none_of(entry.units.begin(), entry.units.end(), [](const Entry::Unit& u) { return u.backRow != 0; })) return false;
    std::set<uint64_t> rows;
    for (const HistoryRow& r : host_.historyRows()) rows.insert(r.id);
    std::vector<StepRecord>& steps = entry.receipt.steps;
    bool changed = false;
    for (Entry::Unit& unit : entry.units) {
        const bool undone = !rows.count(unit.backRow);
        if (!unit.backRow || !rows.count(unit.row) || undone != unit.undoneBack.empty()) continue;      // with its own row gone too it is not there
        changed = true;
        if (undone) {
            for (size_t i : unit.steps) {
                unit.undoneBack.push_back(std::exchange(steps[i].back, {}));
                entry.steps[i]->putBackUndone(true);
            }
        } else {
            for (size_t n = unit.steps.size(); n-- > 0;) {
                steps[unit.steps[n]].back = std::move(unit.undoneBack[n]);
                entry.steps[unit.steps[n]]->putBackUndone(false);
            }
            unit.undoneBack.clear();
        }
    }
    if (changed) entry.receipt.state = std::any_of(steps.begin(), steps.end(), [](const StepRecord& s) { return s.back.result != Result::None; }) ? State::PutBack : entry.beforeBack;
    return changed;
}

// What is there now; who took the rest is for look().
bool TaskBook::lookAt(Entry& entry)
{
    if (shutDown_ || &entry == running_ || entry.receipt.project != host_.activeProject()) return false;
    bool changed = followBacks(entry);
    for (size_t i = 0; i < entry.steps.size(); ++i) {
        StepRecord& record = entry.receipt.steps[i];
        if (record.apply.result == Result::None) continue;
        const bool before = record.inPlace();
        record.there = entry.steps[i]->there();
        const bool wentBack = record.back.result == Result::Applied || record.back.result == Result::NothingThere;
        if (record.there == false) record.placeGone = false;
        if (wentBack && record.there == true && (record.placeGone || !doneAgain(entry, i))) record.there = false;
        record.lost = record.there == false && !wentBack && entry.steps[i]->lost();
        changed |= record.inPlace() != before;
    }
    return changed;
}

bool TaskBook::isReplaced(const Entry& entry, size_t step)
{
    const StepRecord& record = entry.receipt.steps[step];
    if (record.there != false || record.takenBy.empty()) return false;
    Entry* by = find(record.takenBy);
    if (!by) return false;
    for (const Entry::Unit& unit : by->units)
        for (size_t i : unit.steps) {
            const StepRecord& other = by->receipt.steps[i];
            const bool wentBack = other.back.result == Result::Applied || other.back.result == Result::NothingThere;
            if ((by != &entry || i != step) && other.inPlace() && (unit.row || !wentBack)) return true;     // else he has set the same by hand
        }
    return false;
}

// Before the first write of `next`, and after its last one: what was in place and is not any more was taken by it, not by him.
void TaskBook::noteThere(const Entry& next)
{
    wasThere_.clear();
    size_t steps = 0;
    for (auto e = entries_.rbegin(); e != entries_.rend(); ++e) {
        const Receipt& r = (*e)->receipt;
        if (e->get() == &next || r.project != next.receipt.project) continue;
        if ((steps += r.steps.size()) > kMostLooked) return;
        look(r.id);
        for (size_t i = 0; i < r.steps.size(); ++i)
            if (r.steps[i].inPlace() && !r.steps[i].lost) wasThere_.push_back({ r.id, i });
    }
}

void TaskBook::noteTaken(const std::string& by)
{
    const auto was = std::exchange(wasThere_, {});
    Entry* last = find(by);
    if (!last || last->receipt.project != host_.activeProject()) return;
    for (size_t i = 0; i < last->steps.size(); ++i) {       // a later step of its own
        const Result r = last->receipt.steps[i].apply.result;
        if (!last->receipt.steps[i].keeps && (r == Result::Applied || r == Result::DifferentValue || r == Result::Partly) && last->steps[i]->there() == false) last->receipt.steps[i].takenBy = by;
    }
    look(by);
    std::string looked;
    for (const auto& [id, step] : was) {
        Entry* e = find(id);
        if (!e) continue;
        if (id != std::exchange(looked, id)) look(id);
        StepRecord& record = e->receipt.steps[step];
        if (record.inPlace() && !record.lost) continue;
        record.takenBy = by;
        record.replaced = isReplaced(*e, step);
    }
}

// Only of those without a row: the Edit History tells about the others, see doneAgain().
void TaskBook::noteBack(const Entry& next)
{
    wasBack_.clear();
    size_t steps = 0;
    for (auto e = entries_.rbegin(); e != entries_.rend(); ++e) {
        const Receipt& r = (*e)->receipt;
        if (e->get() == &next || r.project != next.receipt.project) continue;
        if ((steps += r.steps.size()) > kMostLooked) return;
        for (const Entry::Unit& unit : (*e)->units)
            for (size_t i : unit.steps)
                if (!unit.row && r.steps[i].back.result == Result::Applied && (*e)->steps[i]->there() == false) wasBack_.push_back({ r.id, i });
    }
}

void TaskBook::notePlaces(const std::string& by)
{
    const auto was = std::exchange(wasBack_, {});
    Entry* last = find(by);
    if (!last || last->receipt.project != host_.activeProject()) return;
    for (const Entry::Unit& unit : last->units)         // its own ones were read back before the older ones went
        for (size_t i : unit.steps)
            if (!unit.row && last->receipt.steps[i].back.result == Result::Applied && last->steps[i]->there() == true) last->receipt.steps[i].placeGone = true;
    for (const auto& [id, step] : was)                  // another thing can be in the place now
        if (Entry* e = find(id); e && e->steps[step]->there() != false) e->receipt.steps[step].placeGone = true;
}

}  // namespace cunductor::edit
