// A running task, forwards or back: one step at a time, over as many UI turns as it takes.
// Every call into a step can come back after shutdown() has run inside it, so `running_` is looked at again after each.
#include "entry.h"

#include <algorithm>
#include <utility>

namespace cunductor::edit {

std::optional<int64_t> TaskBook::pump()
{
    drive();
    if (!running_) nextBack();
    if (!running_) return std::nullopt;
    if (running_->noneSince || (running_->phase != Entry::Phase::Reading && running_->notNow.empty())) return kPollMs;
    return std::max<int64_t>(running_->readAt - host_.steadyMs(), 0);
}

void TaskBook::startRun(Entry& entry, State state)
{
    entry.receipt.state = state;
    entry.phase = Entry::Phase::Next;
    entry.cursor = 0;
    entry.stopAsked = false;
    entry.noneSince = 0;
    entry.notNow.clear();
    entry.notNowSince = 0;
    running_ = &entry;
    drive();
}

void TaskBook::nextBack()
{
    while (!running_ && !back_.empty()) {
        Entry* entry = find(back_.front());
        back_.pop_front();
        if (!entry) continue;
        entry->receipt.putBackMs = host_.wallMs();
        entry->receipt.putBackDoneMs = 0;
        entry->receipt.undoneHis.clear();
        entry->again = false;
        const auto over = over_.find(entry->receipt.id);
        entry->agree(over == over_.end() ? Steps() : over->second);
        if (entry->receipt.state != State::PutBack) entry->beforeBack = entry->receipt.state;
        noteBack(*entry);
        startRun(*entry, State::PuttingBack);
    }
}

// Between two projects Cubase has none for a moment: whose turn it is shows only after that.
bool TaskBook::between(Entry& entry)
{
    const int64_t now = host_.steadyMs();
    if (host_.activeProject()) entry.noneSince = 0;
    else if (!entry.noneSince) entry.noneSince = std::max<int64_t>(now, 1);
    return entry.noneSince && now - entry.noneSince < kPauseMs;
}

Words TaskBook::waitingFor() const { return running_ ? running_->notNow : Words(); }

// The unit is tried again later. False = that has gone on for long enough: a put back lets go, forwards he has Stop.
bool TaskBook::hold(Entry& entry, const Words& why)
{
    const int64_t now = host_.steadyMs();
    if (!entry.notNowSince) entry.notNowSince = std::max<int64_t>(now, 1);
    if (entry.backwards() && now - entry.notNowSince >= kNotNowMs) return false;
    entry.notNow = why;
    entry.phase = Entry::Phase::Next;
    entry.readAt = now + kRetryMs;
    return true;
}

// Goes as far as one UI turn can, and not on to another step when that has taken long: Cubase has its Idle first.
void TaskBook::drive()
{
    if (stepping_ || !running_) return;
    stepping_ = true;
    Entry& entry = *running_;
    const std::string id = entry.receipt.id;
    const bool forward = !entry.backwards();
    const int64_t from = host_.steadyMs();

    while (running_ == &entry && !between(entry)) {
        if (host_.activeProject() != entry.receipt.project) {
            interrupt(entry, Refusal::OtherProject);
        } else if (entry.phase == Entry::Phase::Next && entry.stopAsked && entry.cursor < entry.units.size()) {
            if (entry.backwards()) finish(entry);
            else withdraw(entry);
        } else if (entry.phase == Entry::Phase::Next && host_.steadyMs() - from >= kTurnMs) {
            break;
        } else if (entry.phase == Entry::Phase::Next) {
            if (!entry.notNow.empty() && host_.steadyMs() < entry.readAt) break;
            entry.notNow.clear();
            if (!pickNext(entry)) {
                finish(entry);
                break;
            }
            if (!entry.backwards()) startApply(entry);
            else if (!undoRows(entry)) startPutBack(entry);
            if (entry.phase == Entry::Phase::Working) break;  // resume() belongs to a later turn
        } else if (entry.phase == Entry::Phase::Working) {
            const Progress progress = entry.steps[entry.unit().steps.front()]->resume();
            if (running_ != &entry) break;
            take(entry, progress);
            if (entry.phase == Entry::Phase::Working) {
                if (host_.steadyMs() >= entry.deadline) timeOut(entry);
                break;
            }
        } else if (host_.steadyMs() < entry.readAt || !read(entry)) {
            break;
        }
    }
    stepping_ = false;
    if (running_ || shutDown_) return;
    if (forward) noteTaken(id);
    else notePlaces(id);
}

bool TaskBook::pickNext(Entry& entry)
{
    const std::vector<HistoryRow> rows = entry.backwards() ? host_.historyRows() : std::vector<HistoryRow>();
    for (; entry.cursor < entry.units.size(); ++entry.cursor) {
        if (!entry.backwards()) return true;
        bool any = Entry::stands(entry.unit(), rows);
        for (size_t i : entry.unit().steps) {
            StepRecord& record = entry.receipt.steps[i];
            // The task that replaced it has gone back by now.
            if (record.replaced && entry.steps[i]->there() == true) record.there = true, record.replaced = record.lost = false;
            else if (record.replaced) record.replaced = isReplaced(entry, i);
            wentAlong(entry, i);
            any |= record.inPlace();
        }
        if (any) return true;
    }
    return false;
}

// Right before a write() or putBack().
void TaskBook::begin(Entry& entry, size_t step)
{
    Attempt& attempt = entry.attempt(step);
    attempt.running = true;
    attempt.writtenMs = host_.wallMs();
    entry.receipt.steps[step].there.reset();
    entry.phase = Entry::Phase::Working;
    entry.deadline = host_.steadyMs();
    for (size_t i : entry.unit().steps) entry.deadline = std::max(entry.deadline, host_.steadyMs() + entry.limits[i].timeLimitMs);
}

void TaskBook::startApply(Entry& entry)
{
    Entry::Unit& unit = entry.unit();
    const auto refuse = [&](size_t i, Refusal why, const Words& detail) {
        const bool clean = entry.drop();
        entry.attempt(i) = {};
        entry.attempt(i).refusal = why;
        entry.attempt(i).detail = detail;
        stop(entry, i, clean ? why : Refusal::LeftBehind, clean || !detail.empty() ? detail : describe(why));
    };
    // One that only looks is left out, the others go on.
    bool wrote = false;
    const auto leftOut = [&](size_t i, Refusal why, const Words& detail) {
        if (!entry.receipt.shown.steps[i].what.looks) return false;
        entry.attempt(i) = {};
        entry.attempt(i).refusal = why;
        entry.attempt(i).detail = detail;
        return true;
    };
    for (const size_t i : unit.steps) {
        Step& step = *entry.steps[i];
        if (step.describe() != entry.receipt.shown.steps[i].what) return refuse(i, Refusal::ChangedAfterShown, {});
        const Check check = step.check();
        if (running_ != &entry) return;
        if (entry.stopAsked) return entry.drop() ? withdraw(entry) : stop(entry, i, Refusal::LeftBehind, say("it was stopped"));
        if (check.verdict != Check::Verdict::Go) {
            if (leftOut(i, reasonOf(check), check.detail)) continue;
            return refuse(i, reasonOf(check), check.detail);
        }
        if (unit.batch && !entry.open) {
            const Check may = unit.batch->open();
            if (may.verdict == Check::Verdict::Later) return (void)hold(entry, may.detail);
            if (may.verdict != Check::Verdict::Go) return refuse(i, reasonOf(may), may.detail);
            entry.open = unit.batch.get();
        }
        begin(entry, i);
        const Progress progress = step.write();
        if (running_ != &entry) return;
        if (!unit.batch) return take(entry, progress);
        const bool again = std::all_of(unit.steps.begin(), std::find(unit.steps.begin(), unit.steps.end(), i), [&](size_t k) { return entry.steps[k]->writesAgain(); });
        if (progress.status == Progress::Status::NotNow && again) {     // all of it in a later turn, from the checks on
            if (!entry.drop()) return stop(entry, i, Refusal::LeftBehind, progress.detail);
            for (const size_t k : unit.steps) entry.attempt(k) = {};
            return (void)hold(entry, progress.detail);
        }
        if (progress.status == Progress::Status::Done) wrote = true;
        else if (progress.status != Progress::Status::Nothing || !leftOut(i, Refusal::StepRefused, progress.detail)) return refuse(i, Refusal::StepRefused, progress.detail);
    }
    if (!wrote) {
        if (!entry.drop()) return stop(entry, unit.steps.front(), Refusal::LeftBehind, describe(Refusal::LeftBehind));
        return entry.advance();
    }
    const Check taken = std::exchange(entry.open, nullptr)->close(entry.receipt.shown.title, unit.row);
    if (running_ != &entry) return;
    if (taken.verdict == Check::Verdict::Go) return take(entry, { Progress::Status::Done, {} });
    if (reasonOf(taken) == Refusal::LeftBehind) {
        entry.endWrites(false);
        return stop(entry, unit.steps.front(), Refusal::LeftBehind, taken.detail);
    }
    entry.endWrites(true);
    refuse(unit.steps.front(), reasonOf(taken), taken.detail);
}

void TaskBook::startPutBack(Entry& entry)
{
    Entry::Unit& unit = entry.unit();
    const std::vector<ShownStep>& shown = entry.receipt.shown.steps;
    std::vector<size_t> go;  // last one first
    std::vector<bool> goes(shown.size());

    for (size_t n = unit.steps.size(); n-- > 0;) {
        const size_t i = unit.steps[n];
        if (!entry.receipt.steps[i].inPlace()) continue;
        Attempt& attempt = entry.attempt(i);
        attempt = {};
        const auto skip = [&](Refusal why, const Words& detail) {
            attempt.refusal = why;
            attempt.detail = detail;
        };
        // Later steps are dealt with by now: whatever of them is still there may rest on this one.
        if (const auto rests = entry.staysOn(i, [&](size_t later) { return goes[later]; })) {
            skip(Refusal::Needed, stays(shown[*rests].what));
            attempt.ifAgreed = entry.attempt(*rests).ifAgreed;
            continue;
        }
        if (!shown[i].what.canPutBack) {
            skip(Refusal::CannotPutBack, {});
            continue;
        }
        const Check check = entry.steps[i]->checkPutBack(entry.over[i]);
        if (running_ != &entry) return;
        attempt.his = check.his;
        if (check.verdict == Check::Verdict::Nothing) {
            attempt.result = Result::NothingThere;
            attempt.detail = check.detail;
            entry.receipt.steps[i].there.reset();
        } else if (check.verdict != Check::Verdict::Go) {
            skip(reasonOf(check), check.detail);
            attempt.ifAgreed = ifAgreed(entry, i);
            if (running_ != &entry) return;
        } else {
            attempt.detail = check.detail;
            attempt.over = entry.over[i] && check.his;
            attempt.ifAgreed = !entry.over[i] && check.his;
            if (attempt.over && check.hisAgain) attempt.hisAgain = check.hisAgain();
            goes[i] = check.detail.empty();
            go.push_back(i);
        }
    }
    if (go.empty()) return entry.advance();
    if (unit.batch) return putBackBatch(entry, go);
    begin(entry, go.front());
    const Progress progress = entry.steps[go.front()]->putBack();
    if (running_ == &entry) take(entry, progress);
}

// Of a step that stays: whether his consent would change that. Asked last, a step prepares its putBack() in it.
bool TaskBook::ifAgreed(Entry& entry, size_t step)
{
    if (entry.over[step]) return false;
    const Check check = entry.steps[step]->checkPutBack(true);
    if (running_ != &entry || check.verdict == Check::Verdict::Refuse) return false;
    return check.verdict == Check::Verdict::Nothing || !entry.unit().batch || entry.steps[step]->onlyByUndo().empty();
}

void TaskBook::putBackBatch(Entry& entry, std::vector<size_t> go)
{
    Entry::Unit& unit = entry.unit();
    Batch& batch = *unit.batch;
    const auto refuse = [&](Refusal why, const Words& detail) {
        if (!entry.drop()) why = Refusal::LeftBehind;
        for (size_t i : go) {
            entry.attempt(i) = {};
            entry.attempt(i).refusal = why;
            entry.attempt(i).detail = detail;
        }
        entry.advance();
    };
    std::vector<size_t> stay;       // as above: what one of them is built on stays too
    std::erase_if(go, [&](size_t i) {
        const auto on = std::find_if(stay.begin(), stay.end(), [&](size_t later) {
            const std::vector<size_t>& needs = entry.receipt.shown.steps[later].what.needs;
            return std::find(needs.begin(), needs.end(), i) != needs.end();
        });
        const Words why = on != stay.end() ? stays(entry.receipt.shown.steps[*on].what) : entry.steps[i]->onlyByUndo();
        if (why.empty()) return false;
        const Attempt before = std::exchange(entry.attempt(i), {});
        entry.attempt(i).refusal = on != stay.end() ? Refusal::Needed : Refusal::StepRefused;
        entry.attempt(i).detail = why;
        if (!before.over) entry.attempt(i).his = before.his;
        entry.attempt(i).ifAgreed = on != stay.end() ? entry.attempt(*on).ifAgreed : ifAgreed(entry, i);
        stay.push_back(i);
        return true;
    });
    if (running_ != &entry) return;
    if (go.empty()) return entry.advance();
    const Check may = batch.open();
    if (may.verdict == Check::Verdict::Later && hold(entry, may.detail)) return;
    if (may.verdict != Check::Verdict::Go) return refuse(reasonOf(may), may.detail);
    entry.open = &batch;
    for (size_t i : go) {
        begin(entry, i);
        const Progress progress = entry.steps[i]->putBack();
        if (running_ != &entry) return;
        if (progress.status == Progress::Status::NotNow) {
            if (!entry.drop()) return refuse(Refusal::LeftBehind, progress.detail);
            if (hold(entry, progress.detail)) return;
        }
        if (progress.status != Progress::Status::Done) return refuse(Refusal::StepRefused, progress.detail);
    }
    uint64_t row = 0;
    const Check taken = std::exchange(entry.open, nullptr)->close(say("Put back: {0}", entry.receipt.shown.title), row);
    if (running_ != &entry) return;
    if (taken.verdict != Check::Verdict::Go) return refuse(reasonOf(taken), taken.detail);
    unit.backRow = row;
    unit.undoneBack.clear();
    take(entry, { Progress::Status::Done, {} });
}

// What write(), putBack() or resume() said; for a batch, that it is written.
void TaskBook::take(Entry& entry, const Progress& progress)
{
    if (progress.status == Progress::Status::NotNow) {
        for (size_t i : entry.unit().steps) entry.attempt(i) = {};
        if (hold(entry, progress.detail)) return;
        entry.attempt(entry.unit().steps.front()).refusal = Refusal::StepRefused;
        entry.attempt(entry.unit().steps.front()).detail = progress.detail;
        entry.advance();
        return;
    }
    entry.attempt(entry.unit().steps.front()).doing = progress.status == Progress::Status::Working ? progress.detail : Words();
    if (progress.status == Progress::Status::Done) {
        if (!entry.backwards() && !entry.unit().batch) entry.unit().row = entry.steps[entry.unit().steps.front()]->row();
        int64_t settle = 0;
        for (size_t i : entry.unit().steps) settle = std::max(settle, entry.limits[i].settleMs);
        entry.phase = Entry::Phase::Reading;
        entry.readAt = host_.steadyMs() + settle;
    } else if (progress.status == Progress::Status::Nothing) {
        const size_t i = entry.unit().steps.front();
        Attempt& attempt = entry.attempt(i);
        attempt.running = false;
        attempt.refusal = Refusal::StepRefused;
        attempt.detail = progress.detail;
        if (entry.backwards()) entry.advance();
        else stop(entry, i, attempt.refusal, progress.detail);
    }
}

// False = a step cannot tell yet, come back later.
bool TaskBook::read(Entry& entry)
{
    bool wrote = false;
    int64_t settle = 0;
    for (const auto& [id, step] : std::exchange(undone_, {})) {
        Entry* of = find(id);
        settled_.push_back({ id, step });
        if (!of || !of->steps[step]->settled()) continue;
        wrote = true;
        settle = std::max(settle, of->limits[step].settleMs);
    }
    if (running_ != &entry) return false;
    if (wrote) {
        entry.readAt = host_.steadyMs() + settle;
        return false;
    }
    for (const auto& [id, step] : std::exchange(settled_, {}))
        if (Entry* of = find(id))
            if (Words left = of->steps[step]->notBack(); !left.empty()) of->receipt.steps[step].back.detail = std::move(left);
    if (running_ != &entry) return false;
    for (size_t i : entry.unit().steps) {
        Attempt& attempt = entry.attempt(i);
        if (!attempt.running) continue;
        const std::optional<Reading> reading = entry.backwards() ? entry.steps[i]->readPutBack() : entry.steps[i]->readBack();
        if (running_ != &entry) return false;
        if (!reading) {
            if (host_.steadyMs() >= entry.deadline) {
                timeOut(entry);
                return true;
            }
            entry.readAt = host_.steadyMs() + kPollMs;
            return false;
        }
        attempt.running = false;
        const bool said = reading->result != Result::None && reading->result != Result::NothingThere;
        attempt.result = said ? reading->result : Result::NotConfirmed;
        attempt.reached = reading->reached;
        if (!reading->detail.empty()) attempt.detail = reading->detail;
        attempt.readMs = host_.wallMs();
        if (!entry.backwards() && reading->keeps) entry.receipt.steps[i].keeps = true;
    }
    if (!entry.backwards() && !entry.unit().batch) entry.unit().row = entry.steps[entry.unit().steps.front()]->row();      // it can know better now
    judge(entry);
    return true;
}

// The first step that does not come out stops the task, but for one that only looks; nothing is tried again. A put back goes on with
// the others, and what a failed one rests on is held back.
void TaskBook::judge(Entry& entry)
{
    if (!entry.backwards())
        for (size_t i : entry.unit().steps) {
            const Attempt& attempt = entry.attempt(i);
            const bool done = attempt.result == Result::Applied || attempt.result == Result::DifferentValue;
            if (!done && !attempt.running && attempt.refusal == Refusal::None && !entry.receipt.shown.steps[i].what.looks)
                return stop(entry, i, Refusal::NotDone, attempt.detail);
        }
    if (std::exchange(entry.again, false)) entry.phase = Entry::Phase::Next;
    else entry.advance();
}

// Something may still be going on in Cubase, so nothing more is written, in either direction.
void TaskBook::timeOut(Entry& entry)
{
    std::optional<size_t> first;
    for (size_t i : entry.unit().steps) {
        Attempt& attempt = entry.attempt(i);
        if (!attempt.running) continue;
        attempt.running = false;
        attempt.doing.clear();
        attempt.result = Result::Unknown;
        attempt.detail = say("not finished within its time limit");
        if (!first) first = i;
    }
    if (entry.backwards()) finish(entry);
    else stop(entry, first.value_or(entry.unit().steps.front()), Refusal::NotDone, say("not finished within its time limit"));
}

// Ends a forward run.
void TaskBook::stop(Entry& entry, size_t step, Refusal refusal, const Words& detail)
{
    Receipt& r = entry.receipt;
    r.failedStep = step;
    r.refusal = refusal;
    r.detail = detail;
    r.state = State::Stopped;
    r.finishedMs = host_.wallMs();
    entry.phase = Entry::Phase::Next;
    running_ = nullptr;
}

void TaskBook::withdraw(Entry& entry)
{
    Receipt& r = entry.receipt;
    const bool any = std::any_of(r.steps.begin(), r.steps.end(),
                                 [](const StepRecord& s) { return s.apply.result != Result::None; });
    r.refusal = Refusal::Withdrawn;
    r.state = any ? State::Stopped : State::Refused;
    r.finishedMs = host_.wallMs();
    entry.phase = Entry::Phase::Next;
    running_ = nullptr;
}

void TaskBook::finish(Entry& entry)
{
    Receipt& r = entry.receipt;
    if (entry.backwards()) {
        r.state = State::PutBack;
        r.putBackDoneMs = host_.wallMs();
    } else {
        r.state = State::Done;
        r.finishedMs = host_.wallMs();
    }
    entry.phase = Entry::Phase::Next;
    running_ = nullptr;
}

// Project switch or shutdown: no step is asked anything any more.
void TaskBook::interrupt(Entry& entry, Refusal refusal)
{
    entry.drop();
    back_.clear();
    undone_.clear();
    for (size_t i = 0; i < entry.steps.size() && entry.phase != Entry::Phase::Next; ++i) {
        Attempt& attempt = entry.attempt(i);
        if (!attempt.running) continue;
        attempt.running = false;
        attempt.doing.clear();
        attempt.result = entry.phase == Entry::Phase::Reading ? Result::NotConfirmed : Result::Unknown;
        attempt.readMs = host_.wallMs();
    }
    if (entry.backwards()) finish(entry);
    else if (entry.cursor < entry.units.size()) stop(entry, entry.unit().steps.front(), refusal, {});
    else finish(entry);
}

}  // namespace cunductor::edit
