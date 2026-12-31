#include "desk.h"

#include "cunductor/panel_texts.h"
#include "cunductor/texts.h"

#include <algorithm>
#include <utility>

namespace cunductor::requests {
namespace {

constexpr size_t kKeys = 256;               // more than the tasks the book keeps: an old key must not make a new one
constexpr int kLookAgainMs = 100;           // while Cubase is in the middle of something
constexpr int kNextTurnMs = 5;              // Cubase's own input comes first
constexpr int kDrawnMs = 300;               // how long a task waits at most for the panel to be painted
constexpr int kLastStepMs = 500;            // how long the last step may hold up an unload

} // namespace

Desk::Desk(Outside outside) : out_(std::move(outside)), book_(out_.host, { .capacity = kTasks }), rounds_(out_.log)
{
    rounds_.setMode(out_.goesAhead() ? Mode::GoAhead : Mode::ReadOnly);
}

Desk::Kept* Desk::byId(const std::string& id)
{
    for (Kept& k : kept_)
        if (!id.empty() && k.id == id) return &k;
    return nullptr;
}

Desk::Kept* Desk::byName(const std::string& id, const std::string& key)
{
    if (!id.empty()) return byId(id);
    for (Kept& k : kept_)
        if (!key.empty() && k.key == key) return &k;
    return nullptr;
}

const edit::Receipt* Desk::receiptOf(const Kept& k) const { return k.id.empty() || k.last ? nullptr : book_.peek(k.id); }

void Desk::remember(Kept k)
{
    for (auto old = kept_.begin(); kept_.size() >= kKeys && old != kept_.end();)
        old = going() && old->round == round_ ? old + 1 : kept_.erase(old);
    kept_.push_back(std::move(k));
    std::vector<uint64_t> empty;            // nobody can tell anything about them any more
    for (const Round& r : rounds_.all())
        if (r.id != kept_.back().round && stateOf(r).tasks.empty()) empty.push_back(r.id);
    for (const uint64_t id : empty) rounds_.forget(id);
}

bool Desk::works(uint32_t process) const
{
    if (!going() || backwards_) return false;
    const Round* r = rounds_.find(round_);
    return r && r->client.process == process;
}

// What the task's own steps say of it, beside what the book knows.
Json Desk::stepOf(const Kept& k, const edit::Receipt& r, Json step, size_t i) const
{
    if (r.project == out_.host.activeProject() && r.steps[i].inPlace() && i < k.ids.size() && k.ids[i])
        if (std::string id = k.ids[i](); !id.empty()) step.set("id", std::move(id));
    if (i < k.notes.size())
        for (const Json::Member& m : k.notes[i].members()) step.set(m.first, m.second);
    if (i < k.found.size() && k.found[i]) {
        const Json found = k.found[i]();
        for (const Json::Member& m : found.members()) step.set(m.first, m.second);
    }
    return step;
}

Json Desk::resultOf(const Kept& k)
{
    if (k.last) return *k.last;
    if (k.id.empty()) return notTaken("taken_back", "It was stopped before it came.");
    const std::optional<edit::Receipt> r = book_.receipt(k.id);
    if (!r) return notTaken("forgotten", "It is over, and too many tasks have come since to say how it went.");
    Json j = taskResult(*r, k.cause, going() && k.id == task_ ? waitingFor_.en() : std::string());
    const bool here = r->project == out_.host.activeProject();
    const bool reachable = here || (out_.comesBack(r->project) && !closedSince(r->project));
    if (!here && reachable && (r->state == edit::State::Open || r->canPutBack())) j.set("belongs_to", k.project);
    Json steps = Json::array();
    for (size_t i = 0; i < r->steps.size(); ++i) steps.push(stepOf(k, *r, j["steps"].items()[i], i));
    j.set("steps", std::move(steps));
    j = withPassed(std::move(j), k.numbers, k.passed);
    if (r->canPutBack()) j.set("can_put_back", reachable);
    return j;
}

std::optional<Json> Desk::known(const std::string& key, uint64_t content)
{
    const Kept* k = byName({}, key);
    if (!k) return std::nullopt;
    if (!k->id.empty() && k->content != content)
        return notTaken("key_used", "This key belongs to another task. A new task needs a new key.");
    return resultOf(*k).set("repeated", true);
}

std::optional<Json> Desk::occupied()
{
    if (going()) return notTaken("another_task", backwards_ ? "The user is putting a round back." : "Another task is still running.");
    return std::nullopt;
}

Json Desk::propose(Ask ask)
{
    if (closed_) return notTaken("stopping", "Cunductor is shutting down.");
    if (auto same = known(ask.key, ask.content)) return *same;
    if (auto why = occupied()) return *why;
    const std::string title = ask.task.title;
    const edit::Proposed p = book_.propose(std::move(ask.task));
    if (p.refusal != edit::Refusal::None) {
        const std::optional<size_t> step = p.step && *p.step < ask.numbers.size() ? std::optional(ask.numbers[*p.step]) : p.step;
        return notTaken(codeOf(p.refusal), sentenceOf(p.refusal, p.detail).en(), step);
    }

    if (!rounds_.mayChange(ask.client.process)) {
        book_.forget(p.id);
        return notAllowed(ask.client, title);
    }

    Kept k;
    k.key = std::move(ask.key);
    k.id = p.id;
    k.content = ask.content;
    k.number = ++numbers_;
    k.asked = std::move(ask.asked);
    k.open = std::move(ask.open);
    k.ids = std::move(ask.ids);
    k.notes = std::move(ask.notes);
    k.found = std::move(ask.found);
    k.numbers = std::move(ask.numbers);
    k.passed = std::move(ask.passed);
    k.touched = std::move(ask.touched);
    k.project = out_.projectName();
    k.visit = out_.visit();
    const edit::Receipt& r = *book_.peek(p.id);
    const uint64_t round = k.round = rounds_.join(ask.client, r.project, title, out_.host.steadyMs(), out_.host.wallMs()).id;
    out_.log("task " + p.id + ": " + std::to_string(r.steps.size()) + " step(s), round " + std::to_string(round));
    workHint_ = std::move(ask.hint);
    task_ = p.id;
    remember(std::move(k));
    want(Want::Apply, round);
    return resultOf(kept_.back());
}

Json Desk::notAllowed(const Client& c, const std::string& what)
{
    out_.log("not begun: read only");
    if (rounds_.ask(c, what, out_.host.steadyMs())) bringForward();
    refresh();
    out_.callMeIn(kWatchMs);
    return notTaken("read_only", "The user has not allowed this round.").set("button", say(texts::kAllow).shown());     // as he sees it
}

std::optional<Json> Desk::status(const std::string& id, const std::string& key)
{
    const Kept* k = byName(id, key);
    if (!k) return std::nullopt;
    look(*k);
    return resultOf(*k);
}

std::optional<Json> Desk::stop(const std::string& id, const std::string& key)
{
    Kept* k = byName(id, key);
    if (!k) {
        if (!id.empty() || key.empty()) return std::nullopt;
        remember({ key });
        return resultOf(kept_.back());
    }
    if (!k->id.empty() && !k->last && book_.stop(k->id) == edit::Refusal::None) {
        k->cause = Cause::StoppedByClient;
        out_.log("task " + k->id + ": stopped by the client");
        if (want_ == Want::Apply && k->id == task_) want_ = Want::Nothing;
        refresh();
    }
    return resultOf(*k);
}

Json Desk::done(const Client& c, const std::string& summary, const std::string& title)
{
    const bool running = works(c.process);
    const Round* r = rounds_.finish(c, summary, title);
    Json j = Json::object().set("state", r ? "ended" : "no_round");
    if (r) {
        const RoundState s = stateOf(*r);
        j.set("round", idOf(*r)).set("outcome", codeOf(outcomeOf(s))).set("changes", (int64_t)changesIn(s));
        if (running) j.set("running", true);
    }
    refresh();
    return j;
}

const char* Desk::heard(uint32_t process)
{
    noteFile();
    rounds_.heard(process, out_.host.steadyMs());
    if (rounds_.mode() == Mode::GoAhead) return "go_ahead";
    return rounds_.mayChange(process) ? "round_allowed" : "read_only";
}

void Desk::allow()
{
    rounds_.allow(out_.host.steadyMs());
    tick();
}

void Desk::stopped()
{
    out_.log("the user clicked Stop");
    if (going() && !backwards_) {
        if (Kept* k = byId(task_); k && book_.stop(k->id) == edit::Refusal::None) k->cause = Cause::StoppedByUser;
        // In Go ahead there is no one-round permission for takeBack() to close.
        if (const Round* r = rounds_.find(round_); r && r->open && rounds_.mode() == Mode::GoAhead)
            rounds_.finish(r->client, {}, {});
    } else {
        book_.windUp();
    }
    want_ = Want::Nothing;
    rounds_.takeBack();
    tick();
}

void Desk::setMode(Mode m)
{
    out_.setGoesAhead(m == Mode::GoAhead);
    modeChanged();
}

void Desk::modeChanged()
{
    if (closed_) return;
    rounds_.setMode(out_.goesAhead() ? Mode::GoAhead : Mode::ReadOnly);
    refresh();
}

// With the round go the newer ones above it in the Edit History, while there is nothing else above it. A task without a row there
// tells nothing about that.
Desk::GoesBack Desk::goingBack(uint64_t round, bool his)
{
    edit::Above above;
    for (const Kept& k : kept_)
        if (const edit::Receipt* r = k.round == round ? receiptOf(k) : nullptr; r && r->canPutBack()) {
            above = book_.above(k.id);
            if (!above.tasks.empty() || !above.inTheWay.empty()) break;
        }
    std::vector<uint64_t> rounds = { round };
    if (above.inTheWay.empty() || his)
        for (const uint64_t r : roundsOf(above.tasks)) rounds.push_back(r);
    GoesBack all{ {}, above.inTheWay, std::move(above.his) };
    for (auto k = kept_.rbegin(); k != kept_.rend(); ++k)
        if (receiptOf(*k) && std::find(rounds.begin(), rounds.end(), k->round) != rounds.end()) all.tasks.push_back(k->id);
    return all;
}

std::vector<uint64_t> Desk::roundsOf(const std::vector<std::string>& tasks) const
{
    std::vector<uint64_t> rounds;
    for (const Kept& k : kept_)
        if (k.round && std::find(tasks.begin(), tasks.end(), k.id) != tasks.end() && std::find(rounds.begin(), rounds.end(), k.round) == rounds.end()) rounds.push_back(k.round);
    return rounds;
}

void Desk::putBack(uint64_t round) { beginBack(round, false, {}); }

void Desk::beginBack(uint64_t round, bool client, Agreed agreed)
{
    if (going() || !rounds_.find(round)) return;
    out_.log("round " + std::to_string(round) + ": put back is asked for");
    back_ = roundsOf(goingBack(round, agreed.everything).tasks);
    clients_ = client;
    agreed_ = std::move(agreed);
    want(Want::PutBack, round);
}

void Desk::openPlugin(uint64_t change)
{
    for (const Kept& k : kept_)
        if (k.number && k.number == requests::taskOf(change))
            if (const size_t step = requests::stepOf(change); step < k.open.size() && k.open[step]) return k.open[step]();
}

void Desk::want(Want w, uint64_t round)
{
    failedUntil_ = 0;
    if (!editing_) out_.editingRound(true);
    editing_ = true;
    graceUntil_ = 0;
    want_ = w;
    wantedAt_ = out_.host.steadyMs();
    round_ = round;
    backwards_ = w == Want::PutBack;
    backRefused_.clear();
    backRow_.clear();
    tick();
}

void Desk::tick()
{
    if (closed_) return;
    noteFile();
    rounds_.tick(out_.host.steadyMs(), out_.alive, [this](uint32_t p) { return works(p); });
    int next = drive();
    if (next < 0) {
        const bool list = out_.panel.isOpen() && !opened_;
        const bool rows = (list || framing()) && rowsChanged();
        marksOld_ |= rows;
        const bool looks = list ? rows : out_.panel.isOpen();
        if (looks) lookAgain();
        if ((looks || marksOld_) && framing()) frame();
    }
    refresh();
    if (lost_ && bringBack() && next < 0) next = kLookAgainMs;
    if (next < 0 && (failedUntil_ > out_.host.steadyMs() || out_.panel.isOpen() || rounds_.watching() || framing())) next = kWatchMs;
    if (graceUntil_) {
        const int64_t left = graceUntil_ - out_.host.steadyMs();
        const int delay = left > 0 ? int((left - 1) % 1000) + 1 : 1;
        if (next < 0 || next > delay) next = delay;
    }
    if (next >= 0) out_.callMeIn(next);
}

// One turn of what runs or is wanted. In how many ms the next one is due, -1 = nothing runs.
int Desk::drive()
{
    if (!going()) {
        waitingFor_.clear();
        return -1;
    }
    // Nobody else gets a turn before this one ends, so what is not going on now does not begin during the writes.
    const Words before = std::exchange(waitingFor_, out_.notNow());
    const bool clients = want_ == Want::PutBack && clients_;
    if (waitingFor_.empty() && clients) waitingFor_ = out_.undoNotNow();    // what he types can become a row on top
    const bool none = want_ != Want::Nothing && !out_.host.activeProject();     // between two projects
    if (none) waitingFor_ = say("no project is active");
    const bool writes = want_ != Want::Nothing || !book_.onlyReads();
    if (!writes) waitingFor_.clear();       // a stop needs no write
    const bool waited = std::exchange(waited_, !waitingFor_.empty());
    if (!waited_ && waited && writes) {
        waitingFor_ = before;               // the click that closed a menu comes first: it can be one on Stop
        return kLookAgainMs;
    }
    if (!waited_ && want_ != Want::Nothing && !out_.panel.drawn() && out_.host.steadyMs() - wantedAt_ < kDrawnMs)
        return kNextTurnMs;                 // Cubase can stand still during the writes: he sees first what begins
    if (waited_ && clients && out_.host.steadyMs() - wantedAt_ >= edit::kNotNowMs) {
        want_ = Want::Nothing;
        waited_ = false;
        backReason_ = "not_now";
        backRefused_ = sentence(std::exchange(waitingFor_, {}));
        out_.log("round " + std::to_string(round_) + ": not put back, it has waited for long enough");
        return -1;
    }
    if (waited_) {
        if (before.empty()) out_.log("waiting, " + waitingFor_.en());
        return none ? kWatchMs : kLookAgainMs;
    }
    const bool starts = want_ != Want::Nothing;
    if (starts) start();
    // What has just begun goes on in a later turn: a VCA fader, for one, moves the others only then.
    const auto ms = starts && book_.busy() ? std::optional<int64_t>(0) : book_.pump();
    waitingFor_ = book_.waitingFor();
    if (!waitingFor_.empty() && before.empty()) out_.log("waiting, " + waitingFor_.en());
    if (ms) return std::max((int)*ms, kNextTurnMs);
    if (const Round* r = rounds_.find(round_); r && backwards_) {
        out_.log("round " + std::to_string(round_) + ": " + codeOf(outcomeOf(stateOf(*r))));
    } else if (Kept* k = byId(task_)) {
        const Json result = resultOf(*k);
        const std::string& state = result["state"].str();
        if (k->cause == Cause::None && (state == "refused" || state == "stopped" || result["reason"].str() == "not_all"))
            failedUntil_ = out_.host.steadyMs() + 5000;
        k->made.resize(k->ids.size());
        for (size_t i = 0; i < k->ids.size(); ++i)
            if (k->ids[i]) k->made[i] = k->ids[i]();
        out_.log("task " + task_ + ": " + result["state"].str() + (result["reason"].isNull() ? "" : ", " + result["reason"].str()));
    }
    frame();
    return -1;
}

void Desk::start()
{
    if (std::exchange(want_, Want::Nothing) == Want::Apply) {
        marksFor(round_);
        book_.apply(task_);                 // what it says is in the receipt too
        return;
    }
    // A round that has just gone back can have brought back what this one is about.
    for (const Kept& k : kept_)
        if (k.round == round_) look(k);
    const auto [ids, inTheWay, his] = goingBack(round_, agreed_.everything);
    back_ = roundsOf(ids);
    if (clients_ && !agreed_.any() && !inTheWay.empty()) {
        backReason_ = "not_on_top";
        backRow_ = inTheWay;
        backRefused_ = say("\"{0}\" came after it in Cubase.", inTheWay);
        out_.log("round " + std::to_string(round_) + ": not put back, something else came on top");
        return;
    }
    if (const edit::Refusal why = book_.putBack(ids, agreedSteps(), agreed_.everything); why != edit::Refusal::None) backReason_ = codeOf(why), backRefused_ = sentenceOf(why, {});
    else for (const uint64_t r : back_) rounds_.wentBack(r, round_);
}

// What is in the project now. Not while Cubase is in the middle of something: a project that is being activated has its tracks
// before it has their values, and that would pass for his undo. False = not now.
bool Desk::look(const Kept& k)
{
    if (!receiptOf(k) || !out_.notNow().empty()) return false;
    book_.look(k.id);
    return true;
}

void Desk::projectChanged()
{
    failedUntil_ = 0;
    if (closed_) return;
    const uint64_t active = out_.host.activeProject();
    if (audioCheckProject_ != active) audioCheckProject_ = 0;
    const Round* on = want_ == Want::Nothing ? nullptr : rounds_.find(round_);
    // It was meant for then, so another project ends it. Without one it waits.
    if (on && on->project != active && (active || !out_.comesBack(on->project))) {
        if (Kept* k = want_ == Want::Apply ? byId(task_) : nullptr) {
            k->cause = Cause::ProjectSwitched;
            book_.stop(k->id);
        }
        want_ = Want::Nothing;
        out_.log("round " + std::to_string(round_) + ": what was to begin is off, another project is active");
    }
    rounds_.projectChanged(active);
    if (const Round* marks = rounds_.find(marksOf_); !marks || marks->project != active) marksFor(0);
    if (active && opened_ && (!rounds_.find(opened_) || rounds_.find(opened_)->project != active)) opened_ = 0;
    // What runs is stopped by the book, which sees the other project; no dialog can hold that up.
    if (book_.busy()) book_.pump();
    refresh();
    out_.callMeIn(kLookAgainMs);
}

void Desk::shutdown()
{
    if (closed_) return;
    const Kept* k = book_.busy() && !backwards_ ? byId(task_) : nullptr;
    if (book_.windUp()) {
        // The step on its way is only read: that needs no more than its settling time.
        if (const auto ms = book_.pump(); ms && *ms <= kLastStepMs) {
            out_.pause((int)*ms + 1);
            book_.pump();
        }
    }
    book_.shutdown();
    if (editing_) out_.editingRound(false);
    if (k) {
        const edit::Receipt& r = *receiptOf(*k);
        Json result = taskResult(r, Cause::None, {});
        result.set("can_put_back", false);
        if (r.state != edit::State::Done) result.set("reason", "interrupted").set("why", "Cunductor was updated or switched off while it ran.");
        out_.keep(Json::object().set("key", k->key).set("content", std::to_string(k->content)).set("result", std::move(result)).dump());
        out_.log("task " + k->id + ": cut off by the unload");
    }
    closed_ = true;
}

void Desk::resume(const std::string& kept)
{
    const std::optional<Json> j = Json::parse(kept);
    if (!j || !(*j)["result"].isObject()) return;
    Kept k;
    k.key = (*j)["key"].str();
    k.content = strtoull((*j)["content"].str().c_str(), nullptr, 10);
    k.last = (*j)["result"];
    k.id = (*k.last)["id"].str();
    remember(std::move(k));
}

} // namespace cunductor::requests
