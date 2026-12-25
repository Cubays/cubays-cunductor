// The calls from outside: proposal with its checks and summary, start, stop and put back, receipts.
#include "entry.h"

#include <algorithm>

namespace cunductor::edit {
namespace {

// What is wrong with a description as such, before anything is asked of the project.
Refusal judgeShape(const Description& what, size_t position, std::string& detail)
{
    if (what.noun.empty() || what.count < 1 || what.target.empty() || what.target.size() > kMaxTargetParts) {
        detail = "a step needs a noun, a count of at least 1 and a target";
        return Refusal::BadStep;
    }
    for (size_t needed : what.needs)
        if (needed >= position) {
            detail = "a step can only need an earlier one";
            return Refusal::BadStep;
        }
    size_t longest = std::max({ what.noun.size(), what.title.size(), what.old.text.size(), what.wanted.text.size(), what.brief.size(), what.warning.size(), what.note.size() });
    for (const std::string& part : what.target) longest = std::max(longest, part.size());
    for (const Along& a : what.along) longest = std::max({ longest, a.name.size(), a.old.text.size() });
    if (longest > kMaxStepText) {
        detail = "a text of a step is longer than " + std::to_string(kMaxStepText) + " bytes";
        return Refusal::TextTooLong;
    }
    return Refusal::None;
}

Limits bounded(Limits limits)
{
    if (limits.settleMs != 0) limits.settleMs = std::clamp(limits.settleMs, kMinSettleMs, kMaxTimeLimitMs / 2);
    limits.timeLimitMs = std::clamp(limits.timeLimitMs, limits.settleMs + 1000, kMaxTimeLimitMs);
    return limits;
}

void count(std::vector<Tally>& tallies, const Description& what)
{
    for (Tally& tally : tallies)
        if (tally.action == what.action && tally.noun == what.noun) {
            tally.count += what.count;
            return;
        }
    tallies.push_back({ what.action, what.noun, what.count });
}

}  // namespace

Words undoBringsItBack() { return shorter("only Cubase's own Undo brings it back, and that takes the whole task as the newest change: see Edit > History", say("only Undo in Cubase brings it back (Edit > History)")); }

Words describe(Refusal refusal)
{
    switch (refusal) {
    case Refusal::None:              return "ok";
    case Refusal::UnknownId:         return say("no task with this id");
    case Refusal::NotOpen:           return say("the task is no longer open");
    case Refusal::NotApplied:        return say("there is nothing to put back");
    case Refusal::Busy:              return say("another task is still running");
    case Refusal::ShutDown:          return say("Cunductor is shutting down");
    case Refusal::NoRandom:          return say("no id could be made");
    case Refusal::OtherProject:      return say("another project became active");
    case Refusal::Withdrawn:         return say("the task was taken back");
    case Refusal::NoSteps:           return say("the task has no steps");
    case Refusal::TooManySteps:      return say("the task has too many steps");
    case Refusal::TooMuch:           return say("the task changes too many things at once");
    case Refusal::TextTooLong:       return say("a text is too long");
    case Refusal::BadStep:           return say("the task is not well formed");
    case Refusal::ChangedAfterShown: return say("the project has changed since the step was checked");
    case Refusal::StepRefused:       return say("the step cannot be done now");
    case Refusal::HasChanged:        return say("it is not as the task left it");
    case Refusal::CannotCheck:       return say("the step cannot be checked");
    case Refusal::NotDone:           return say("the step did not come out as asked");
    case Refusal::Needed:            return say("something that stays is built on it");
    case Refusal::CannotPutBack:     return say("Cunductor cannot put this back");
    case Refusal::LeftBehind:        return say("Cubase could not take back what was done so far, so some of it may be in the project");
    case Refusal::BadValue:          return say("a value is not between 0 and 1");
    case Refusal::NoChange:          return say("the parameter already has this value");
    case Refusal::OtherTrack:        return say("another track is selected");
    case Refusal::PluginReplaced:    return say("the plug-in was removed, moved or replaced");
    case Refusal::ParameterChanged:  return say("the plug-in's parameters have changed");
    case Refusal::Unreadable:        return say("the value cannot be read");
    case Refusal::ValueChanged:      return say("the value has changed in the meantime");
    case Refusal::MeaningChanged:    return say("the value no longer means what was shown");
    case Refusal::WriteAutomation:   return say("automation Write is on");
    case Refusal::Modulated:         return say("the parameter is modulated");
    }
    return say("refused");
}

bool Receipt::canPutBack() const
{
    if (state != State::Done && state != State::Stopped && state != State::PutBack) return false;
    for (size_t i = 0; i < steps.size(); ++i)
        if (steps[i].inPlace() && shown.steps[i].what.canPutBack) return true;
    return false;
}

TaskBook::TaskBook(Host& host, Options options) : host_(host), options_(options) {}

TaskBook::~TaskBook() = default;

Proposed TaskBook::propose(Task task)
{
    if (shutDown_) return { Refusal::ShutDown, {}, {}, {} };
    if (busy()) return { Refusal::Busy, {}, {}, {} };
    for (const auto& entry : entries_)
        if (entry->receipt.state == State::Open) return { Refusal::Busy, {}, {}, {} };

    if (task.steps.empty()) return { Refusal::NoSteps, {}, {}, {} };
    if (task.steps.size() > kMaxSteps)
        return { Refusal::TooManySteps, {}, "more than " + std::to_string(kMaxSteps) + " steps", {} };
    if (task.title.empty()) return { Refusal::BadStep, {}, "the task has no title", {} };
    if (task.title.size() > kMaxTitle)
        return { Refusal::TextTooLong, {}, "the title is longer than " + std::to_string(kMaxTitle) + " bytes", {} };
    if (task.project == 0 || task.project != host_.activeProject()) return { Refusal::OtherProject, {}, {}, {} };

    auto entry = std::make_unique<Entry>();
    entry->steps = std::move(task.steps);
    Receipt& r = entry->receipt;
    r.project = task.project;
    r.shown.title = std::move(task.title);

    int64_t things = 0;
    for (size_t i = 0; i < entry->steps.size(); ++i) {
        if (!entry->steps[i]) return { Refusal::BadStep, i, "a step is missing", {} };
        ShownStep shown;
        shown.what = entry->steps[i]->describe();
        std::string detail;
        const Refusal why = judgeShape(shown.what, i, detail);
        if (why != Refusal::None) return { why, i, detail, {} };
        things += shown.what.count;
        shown.destructive = shown.what.replaces || shown.what.action == Action::Delete;
        if (shown.destructive) r.shown.destructive.push_back(i);
        count(r.shown.tallies, shown.what);
        entry->limits.push_back(bounded(entry->steps[i]->limits()));
        r.shown.steps.push_back(std::move(shown));
    }
    if (things > kMaxCount)
        return { Refusal::TooMuch, {}, "more than " + std::to_string(kMaxCount) + " things in one task", {} };

    entry->addUnits();

    const Objection objection = checkAll(*entry, &r.shown);
    if (objection.refusal != Refusal::None) return { objection.refusal, objection.step, objection.detail, {} };
    if (!makeId(r.id)) return { Refusal::NoRandom, {}, {}, {} };

    r.steps.resize(entry->steps.size());
    for (size_t i = 0; i < r.steps.size(); ++i) r.steps[i].keeps = r.shown.steps[i].what.keeps;
    r.proposedMs = host_.wallMs();

    // Nothing is open or running here, so the oldest is always free to go.
    while (!entries_.empty() && entries_.size() >= options_.capacity) entries_.pop_front();
    entries_.push_back(std::move(entry));
    return { Refusal::None, {}, {}, entries_.back()->receipt.id };
}

TaskBook::Objection TaskBook::checkAll(Entry& entry, Summary* shown)
{
    const Summary& said = shown ? *shown : entry.receipt.shown;
    for (size_t i = 0; i < entry.steps.size(); ++i) {
        const Description& what = said.steps[i].what;
        if (!shown && entry.steps[i]->describe() != what) return { Refusal::ChangedAfterShown, i, {} };
        const Check check = entry.steps[i]->check();
        const bool later = check.verdict == Check::Verdict::Later;
        if (later && what.needs.empty()) return { Refusal::CannotCheck, i, check.detail };
        if (check.verdict != Check::Verdict::Go && !later) return { reasonOf(check), i, check.detail };
        // What an earlier step has yet to make or change was not there to be looked at, whatever the step says. Within a
        // batch that is no risk: it leaves nothing when it does not work.
        const bool apart = std::any_of(what.needs.begin(), what.needs.end(), [&](size_t n) { return !entry.inOneUnit(i, n); });
        if (shown && (apart || (later && !check.detail.empty()))) {
            shown->steps[i].checkedInPart = true;
            shown->steps[i].unchecked =
                later && !check.detail.empty() ? check.detail : Words("what depends on the steps before it");
        }
    }
    return {};
}

Refusal TaskBook::apply(const std::string& id)
{
    if (shutDown_) return Refusal::ShutDown;
    Entry* entry = find(id);
    if (!entry) return Refusal::UnknownId;
    Receipt& r = entry->receipt;
    if (r.state != State::Open) return Refusal::NotOpen;
    if (busy()) return Refusal::Busy;  // a put back is running: the task stays open

    const Objection objection = r.project != host_.activeProject() ? Objection{ Refusal::OtherProject, {}, {} }
                                                                   : checkAll(*entry, nullptr);
    // A check may have let other calls in (a second click, the mod being unloaded): what they did stands.
    if (shutDown_) return Refusal::ShutDown;
    if (r.state != State::Open) return Refusal::NotOpen;
    if (busy()) return Refusal::Busy;
    if (objection.refusal != Refusal::None) {
        r.failedStep = objection.step;
        r.detail = objection.detail;
        close(*entry, State::Refused, objection.refusal);
        return objection.refusal;
    }
    noteThere(*entry);
    close(*entry, State::Running, Refusal::None);
    startRun(*entry, State::Running);
    return Refusal::None;
}

void TaskBook::forget(const std::string& id)
{
    std::erase_if(entries_, [&](const auto& entry) { return entry->receipt.id == id && entry->receipt.state == State::Open; });
}

Refusal TaskBook::stop(const std::string& id)
{
    if (shutDown_) return Refusal::ShutDown;
    Entry* entry = find(id);
    if (!entry) return Refusal::UnknownId;
    if (entry->receipt.state == State::Open) {
        close(*entry, State::Refused, Refusal::Withdrawn);
        return Refusal::None;
    }
    if (entry->receipt.state != State::Running) return Refusal::NotOpen;
    entry->stopAsked = true;  // drive() ends it between two steps
    return Refusal::None;
}

Refusal TaskBook::putBack(const std::string& id) { return putBack(std::vector<std::string>{ id }); }

Refusal TaskBook::putBack(const std::vector<std::string>& ids, const std::map<std::string, Steps>& over, bool his)
{
    if (shutDown_) return Refusal::ShutDown;
    std::deque<std::string> go;
    for (const std::string& id : ids) {
        const Entry* entry = find(id);
        if (!entry) return Refusal::UnknownId;
        // What a newer one of them has replaced is there again when its turn comes; a row of ours goes too where nothing of it showed.
        const std::vector<StepRecord>& steps = entry->receipt.steps;
        if (!entry->receipt.canPutBack() && !entry->rowStands(host_.historyRows()) &&
            std::none_of(steps.begin(), steps.end(), [](const StepRecord& s) { return s.replaced; })) continue;
        if (busy()) return Refusal::Busy;
        if (entry->receipt.project != host_.activeProject()) return Refusal::OtherProject;
        go.push_back(id);
    }
    if (std::none_of(go.begin(), go.end(), [&](const std::string& id) { return find(id)->receipt.canPutBack(); })) return Refusal::NotApplied;
    back_ = std::move(go);
    over_ = over;
    his_ = his;
    nextBack();
    return Refusal::None;
}

bool TaskBook::windUp()
{
    back_.clear();
    if (running_) running_->stopAsked = true;
    return running_ != nullptr;
}

bool TaskBook::onlyReads() const
{
    return running_ && running_->stopAsked && running_->phase != Entry::Phase::Working;
}

void TaskBook::shutdown()
{
    if (shutDown_) return;
    shutDown_ = true;
    back_.clear();
    if (running_) interrupt(*running_, Refusal::ShutDown);
    for (const auto& entry : entries_)
        if (entry->receipt.state == State::Open) close(*entry, State::Refused, Refusal::ShutDown);
}

std::optional<Receipt> TaskBook::receipt(const std::string& id) const
{
    const Receipt* r = peek(id);
    return r ? std::optional<Receipt>(*r) : std::nullopt;
}

const Receipt* TaskBook::peek(const std::string& id) const
{
    for (const auto& entry : entries_)
        if (entry->receipt.id == id) return &entry->receipt;
    return nullptr;
}

TaskBook::Entry* TaskBook::find(const std::string& id)
{
    for (const auto& entry : entries_)
        if (entry->receipt.id == id) return entry.get();
    return nullptr;
}

void TaskBook::close(Entry& entry, State state, Refusal refusal)
{
    entry.receipt.state = state;
    entry.receipt.refusal = refusal;
    entry.receipt.closedMs = host_.wallMs();
}

bool TaskBook::makeId(std::string& out)
{
    uint8_t bytes[16] = {};
    if (!host_.randomBytes(bytes, sizeof bytes)) return false;
    static const char digits[] = "0123456789abcdef";
    out.clear();
    for (uint8_t b : bytes) {
        out += digits[b >> 4];
        out += digits[b & 15];
    }
    return !find(out);
}

}  // namespace cunductor::edit
