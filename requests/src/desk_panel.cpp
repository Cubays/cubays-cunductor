// What the desk gives the panel: the rounds of the active project and whether AI clients may change anything.
#include <algorithm>

#include "change_view.h"
#include "cunductor/texts.h"
#include "cunductor/own_change.h"
#include "desk.h"

namespace cunductor::requests {
namespace {

constexpr size_t kLooked = 500;             // steps read again in one turn
constexpr int kTriesToReopen = 50;          // once every 100 ms

} // namespace

RoundState Desk::stateOf(const Round& r) const
{
    RoundState s{ &r };
    for (const Kept& k : kept_)
        if (const edit::Receipt* task = receiptOf(k); task && k.round == r.id) s.tasks.push_back({ task, k.cause, k.number, &k.open });
        else if (task && !s.tasks.empty() && task->project == r.project)
            s.under |= std::any_of(task->steps.begin(), task->steps.end(), [](const edit::StepRecord& step) { return step.inPlace(); });
    for (const Kept& k : kept_) {
        const Round* of = rounds_.find(k.round);
        const edit::Receipt* task = of && (of->id == r.id || of->wentWith == r.id) ? receiptOf(k) : nullptr;
        if (task && std::any_of(task->steps.begin(), task->steps.end(), [](const edit::StepRecord& step) { return !step.inPlace(); }))
            for (const std::string& title : folded(task->undoneHis)) s.alsoGone.push_back(title);
        for (size_t i = 0; task && i < task->steps.size(); ++i)
            if (const edit::StepRecord& step = task->steps[i]; !step.inPlace()) s.alsoGone.insert(s.alsoGone.end(), step.alsoGone.begin(), step.alsoGone.end());
    }
    if (backwards_) {
        s.goesBack = going() && std::find(back_.begin(), back_.end(), r.id) != back_.end();
        if (r.id == round_) s.backRefused = backRefused_;
    }
    return s;
}

void Desk::noteFile()
{
    if (const uint64_t active = out_.host.activeProject())
        if (std::string file = out_.projectFile(); !file.empty()) files_[active] = std::move(file);
}

bool Desk::closedSince(uint64_t project) const
{
    const auto was = files_.find(project), now = files_.find(out_.host.activeProject());
    return was != files_.end() && now != files_.end() && was != now && was->second == now->second;
}

std::vector<RoundState> Desk::here() const
{
    std::vector<RoundState> all = told();
    std::erase_if(all, [](const RoundState& s) { return s.ended; });
    return all;
}

std::vector<RoundState> Desk::told() const
{
    const uint64_t active = out_.host.activeProject();
    std::vector<RoundState> all;
    for (auto r = rounds_.all().rbegin(); active && r != rounds_.all().rend(); ++r)
        if (const bool ended = r->project != active; !ended || closedSince(r->project))
            if (RoundState s = stateOf(*r); !s.tasks.empty()) {
                s.ended = ended;
                all.push_back(std::move(s));
            }
    return all;
}

bool Desk::rowsChanged()
{
    std::string now = out_.editsAt();
    if (now.empty()) {
        const std::vector<edit::HistoryRow> rows = out_.host.historyRows();
        now = std::to_string(rows.size());
        if (!rows.empty()) now += ' ' + std::to_string(rows.front().id) + ' ' + rows.front().title;
    }
    return std::exchange(rowsWere_, now) != now;
}

// He may have undone some of it in Cubase since.
void Desk::lookAgain(bool all)
{
    size_t steps = 0;
    const uint64_t active = out_.host.activeProject();
    for (auto k = kept_.rbegin(); k != kept_.rend(); ++k) {
        const edit::Receipt* r = receiptOf(*k);
        if (!r || r->project != active || (opened_ && !all && k->round != opened_)) continue;
        steps += r->steps.size();
        if (steps > kLooked || !look(*k)) return;
    }
}

Permission Desk::permission() const
{
    if (!out_.sharing()) return { Permission::State::Off, {}, {}, going() };
    Permission p = rounds_.permission();
    const Round* round = going() ? rounds_.find(round_) : nullptr;
    if (!round) return p;
    p.working = true;
    p.who = backwards_ ? "Cunductor" : round->client.name;
    if (backwards_) p.what = say("Putting back: {0}", round->title).shown();
    if (!waitingFor_.empty()) p.what = say("Waiting: {0}.", waitingFor_).shown();
    else if (const edit::Receipt* r = backwards_ ? nullptr : book_.peek(task_))
        for (size_t i = 0; i < r->steps.size(); ++i) {
            const edit::Attempt& a = r->steps[i].apply;
            if (!a.running && a.result != edit::Result::None) continue;
            p.what = a.doing.empty() ? changeOf(*r, i).title : sentence(a.doing).shown();
            if (r->steps.size() > 1) p.what = say("Change {0} of {1}: {2}", i + 1, r->steps.size(), p.what).shown();
            break;
        }
    return p;
}

void Desk::toggleAudioCheck()
{
    audioCheckProject_ = audioCheckProject_ ? 0 : out_.host.activeProject();
    refresh();
}

bool Desk::takeAudioCheck()
{
    if (!audioCheckProject_) return false;
    const bool deliver = audioCheckProject_ == out_.host.activeProject();
    audioCheckProject_ = 0;
    refresh();
    return deliver;
}

// Tells the panel what is true now; it ignores what it knows already.
void Desk::refresh()
{
    PanelView v;
    v.mode = rounds_.mode();
    v.permission = permission();
    v.waitsFor = out_.waitsFor();
    const int64_t steady = out_.host.steadyMs();
    v.failed = failedUntil_ > steady;
    if (editing_ && !going() && !rounds_.anyOpen()) {
        editing_ = false;
        out_.editingRound(false);
        graceUntil_ = steady + host::kHistoryGraceSeconds * 1000;
        out_.callMeIn(kWatchMs);
    }
    if (graceUntil_ <= steady) graceUntil_ = 0;
    v.editing = editing_;
    if (graceUntil_) v.graceSeconds = int((graceUntil_ - steady + 999) / 1000);
    if (v.permission.working) {
        v.showProgress = backwards_ || !waitingFor_.empty();
        if (!backwards_) v.workHint = workHint_;
    }
    // The strip is visible with another tab selected. Skip the history walk when the panel is hidden.
    if (!out_.panel.isOpen()) {
        out_.panel.set(v);
        return;
    }
    if (const auto project = out_.host.activeProject()) v.audioCheck = audioCheckProject_ == project;
    v.marks = !marked_.empty();
    const int64_t now = out_.host.wallMs();
    for (const RoundState& s : told()) {
        v.rounds.push_back(lineOf(s, now));
        if (s.round->id != opened_) continue;
        v.opened = pageOf(s, now);
        v.opened->backWorks = !going();
        v.opened->newer = s.ended ? 0 : roundsOf(goingBack(opened_).tasks).size() - 1;
    }
    out_.panel.set(v);
}

void Desk::bringForward()
{
    if (!out_.panel.inSight()) openPanel();
}

// The window. The list first, unless he has the panel open already.
bool Desk::openPanel()
{
    if (!out_.host.activeProject()) return false;
    if (!out_.panel.isOpen()) opened_ = 0;
    if (!out_.panel.show()) {
        out_.log("the panel did not open");
        return false;
    }
    lost_ = false;
    lookAgain();
    refresh();
    return true;
}

void Desk::showPanel(bool forControl)
{
    if (closed_) return;
    if (forControl && out_.panel.inSight()) refresh();
    else if (!openPanel()) return;
    if (!going()) out_.callMeIn(kWatchMs);
}

void Desk::panelSeen()
{
    if (closed_) return;
    lookAgain();
    refresh();
    if (!going()) out_.callMeIn(kWatchMs);
}

void Desk::open(uint64_t round)
{
    opened_ = round;
    lookAgain();
    refresh();
}

void Desk::panelLost()
{
    if (closed_) return;
    lost_ = true;
    triedToReopen_ = 0;
    if (!going()) out_.callMeIn(kWatchMs);
}

// The core has closed the window with a project switch: it comes back with the next project. True = look again soon.
bool Desk::bringBack()
{
    if (!out_.host.activeProject()) return false;       // the next switch calls
    // A project that is being opened is the active one some seconds before it has a window; Cubase's progress dialog is up.
    if (!out_.notNow().empty()) return true;
    if (openPanel()) return false;
    if (++triedToReopen_ < kTriesToReopen) return true;
    lost_ = false;
    return false;
}

} // namespace cunductor::requests
