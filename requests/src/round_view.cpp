#include "round_view.h"

#include <algorithm>
#include <ctime>

#include "change_view.h"
#include "cunductor/counted.h"
#include "cunductor/panel_texts.h"
#include "cunductor/texts.h"

namespace cunductor::requests {
namespace {

using edit::Refusal;
using edit::Result;
using edit::State;

constexpr int kStepBits = 16;
constexpr size_t kNamedLeft = 3;            // of what did not go back

bool isWritten(const edit::StepRecord& s) { return s.apply.result != Result::None; }
bool isGone(const edit::StepRecord& s) { return isWritten(s) && !s.keeps && !s.inPlace(); }

template <class F> bool anyStep(const RoundState& s, F what)
{
    return std::any_of(s.tasks.begin(), s.tasks.end(), [&](const RoundTask& t) { return std::any_of(t.receipt->steps.begin(), t.receipt->steps.end(), what); });
}

bool inPlace(const edit::StepRecord& s) { return s.inPlace(); }

bool undone(const RoundState& s) { return anyStep(s, undoneByHim); }
bool didNotShow(const edit::StepRecord& s) { return isWritten(s) ? s.apply.result != Result::Applied : s.apply.refusal != Refusal::None; }

Words totalsOf(const RoundState& s)
{
    struct Tally {
        edit::Action action;
        Words noun;
        int64_t count;
    };
    std::vector<Tally> all;                 // in order of first appearance
    for (const RoundTask& t : s.tasks)
        for (size_t i = 0; i < t.receipt->steps.size(); ++i) {
            const Result r = t.receipt->steps[i].apply.result;
            if (r != Result::Applied && r != Result::DifferentValue && r != Result::Partly && r != Result::Unknown) continue;
            const edit::Description& d = t.receipt->shown.steps[i].what;
            const auto same = std::find_if(all.begin(), all.end(), [&](const Tally& n) { return n.action == d.action && n.noun == d.noun; });
            if (same == all.end()) all.push_back({ d.action, d.noun, d.count });
            else same->count += d.count;
        }
    Words text;
    for (const Tally& n : all) {
        const Words noun = nounFor(n.count, n.noun);
        const Words one = n.action == edit::Action::Create ? say("{0} new {1}", n.count, noun)
                        : n.action == edit::Action::Delete ? say("{0} {1} deleted", n.count, noun) : say("{0} {1} changed", n.count, noun);
        text = text.empty() ? one : say(texts::kPair, text, one);
    }
    return text;
}

// The end of the last task, where it is not just done.
Words endOf(const RoundTask& t)
{
    const edit::Receipt& r = *t.receipt;
    if (r.state != State::Stopped && r.state != State::Refused) return {};
    Words s;
    switch (causeOf(r, t.cause)) {
    case Cause::StoppedByUser: s = say("Stopped by you."); break;
    case Cause::StoppedByClient: s = say("Stopped by the AI client."); break;
    case Cause::ProjectSwitched: s = say("Another project was opened."); break;
    case Cause::None: s = r.failedStep && r.refusal != Refusal::LeftBehind ? say("Stopped at \"{0}\".", Words(changeOf(r, *r.failedStep).title)) : sentenceOf(r.refusal, r.detail); break;
    }
    int64_t rest = 0;
    for (size_t i = 0; i < r.steps.size(); ++i) rest += !listed(r, i);
    if (rest) follow(s, rest == 1 ? say("1 more change not made.") : say("{0} more changes not made.", rest));
    return s;
}

Words leftText(const RoundState& s)
{
    int64_t done = 0;
    std::vector<Words> left;
    for (const RoundTask& t : s.tasks)
        for (size_t i = 0; i < t.receipt->steps.size(); ++i) {
            const edit::StepRecord& step = t.receipt->steps[i];
            if (!isWritten(step) || step.keeps) continue;
            ++done;
            if (step.inPlace()) left.push_back(changeOf(*t.receipt, i).title);
        }
    if (left.empty()) return {};
    if (left.size() == (size_t)done) return say("Nothing was put back.");
    return say("{0} of {1} changes put back. Still there: {2}.", done - (int64_t)left.size(), done, listOf(left, kNamedLeft));
}

// "Also undone: Vital on Bass and the volume of Bass (Redo in the Edit History)."
Words alsoText(const std::vector<Words>& gone, bool redo)
{
    const Words what = listOf(gone, kNamedLeft);
    return redo ? say("Also undone: {0} (Redo in the Edit History).", what) : say("Also undone: {0}.", what);
}

Words messageOf(const RoundState& s, Outcome o)
{
    if (o == Outcome::Working || o == Outcome::PuttingBack) return {};
    if (!s.backRefused.empty()) return s.backRefused;
    if (o == Outcome::PutBack || o == Outcome::PutBackPart || o == Outcome::NotPutBack) {
        const Words left = leftText(s);
        Words text;
        if (!s.alsoGone.empty()) text = alsoText(s.alsoGone, !s.under);
        else if (undone(s)) text = left.empty() ? say("Undone or deleted in Cubase.") : say("Some undone or deleted in Cubase.");
        follow(text, left);
        return text;
    }
    Words end = endOf(s.tasks.back());
    if (!anyStep(s, inPlace) && anyStep(s, goneSince)) follow(end, say("All of it changed since."));
    return end;
}

} // namespace

Outcome outcomeOf(const RoundState& s)
{
    const auto anyTask = [&](auto what) { return std::any_of(s.tasks.begin(), s.tasks.end(), [&](const RoundTask& t) { return what(*t.receipt); }); };
    if (s.goesBack || anyTask([](const edit::Receipt& r) { return r.state == State::PuttingBack; })) return Outcome::PuttingBack;
    if (s.round->open || anyTask([](const edit::Receipt& r) { return r.state == State::Open || r.state == State::Running; })) return Outcome::Working;
    if (!anyStep(s, isWritten)) return Outcome::Nothing;
    if (anyTask([](const edit::Receipt& r) { return r.state == State::PutBack; }) || undone(s)) {
        if (!anyStep(s, inPlace)) return Outcome::PutBack;
        const bool some = anyStep(s, isGone) || anyStep(s, [](const edit::StepRecord& x) { return x.back.result == Result::Partly; });
        return some ? Outcome::PutBackPart : Outcome::NotPutBack;
    }
    const State last = s.tasks.back().receipt->state;
    if (last == State::Stopped || last == State::Refused) return Outcome::Stopped;
    return anyStep(s, didNotShow) ? Outcome::NotAsAsked : Outcome::Done;
}

const char* codeOf(Outcome o)
{
    switch (o) {
    case Outcome::Working: return "working";
    case Outcome::PuttingBack: return "putting_back";
    case Outcome::Done: return "done";
    case Outcome::NotAsAsked: return "not_all_as_asked";
    case Outcome::Stopped: return "stopped";
    case Outcome::Nothing: return "nothing_changed";
    case Outcome::PutBack: return "put_back";
    case Outcome::PutBackPart: return "partly_put_back";
    case Outcome::NotPutBack: return "not_put_back";
    }
    return "unknown";
}

std::string idOf(const Round& r) { return "r" + std::to_string(r.id); }

size_t changesIn(const RoundState& s)
{
    size_t n = 0;
    for (const RoundTask& t : s.tasks)
        for (size_t i = 0; i < t.receipt->steps.size(); ++i) n += listed(*t.receipt, i);
    return n;
}

RoundLine lineOf(const RoundState& s, int64_t nowMs)
{
    using Look = RoundLine::Look;
    RoundLine l;
    l.id = s.round->id;
    l.title = s.round->title;
    const std::string& who = s.round->client.name;
    // The client last: where the line is too narrow, a name is cut.
    l.about = say("{0}, {1}, {2}", clockText(s.round->startedMs, nowMs), plural((int64_t)changesIn(s), say("change")), who.empty() ? say(texts::kAnAiClient) : Words(who)).shown();
    const auto state = [&](const Words& text, Look look) { l.state = text.shown(), l.look = look; };
    switch (outcomeOf(s)) {
    case Outcome::Working: state(say(texts::kWorking), Look::Running); break;
    case Outcome::PuttingBack: state(say(texts::kPuttingBack), Look::Running); break;
    case Outcome::Done: state(say("Done"), Look::Done); break;
    case Outcome::NotAsAsked: state(say("Not all as asked"), Look::Warns); break;
    // The change that did not work is the last one listed.
    case Outcome::Stopped: state(s.tasks.back().receipt->failedStep ? say("Stopped at change {0}", changesIn(s)) : say("Stopped"), Look::Warns); break;
    case Outcome::Nothing: state(say("Nothing changed"), Look::Warns); break;
    case Outcome::PutBack: state(say(texts::kPutBack), Look::PutBack); break;
    case Outcome::PutBackPart: state(say("Put back in part"), Look::Warns); break;
    case Outcome::NotPutBack: state(say(texts::kNotPutBack), Look::Warns); break;
    }
    return l;
}

RoundPage pageOf(const RoundState& s, int64_t nowMs)
{
    RoundPage p;
    p.line = lineOf(s, nowMs);
    p.summary = s.round->summary;
    p.totals = totalsOf(s).shown();
    for (const RoundTask& t : s.tasks)
        for (size_t i = 0; i < t.receipt->steps.size(); ++i) {
            if (!listed(*t.receipt, i)) continue;
            Change c = changeOf(*t.receipt, i);
            c.id = changeId(t.number, i);
            c.opens = !s.ended && t.open && i < t.open->size() && (*t.open)[i];
            p.changes.push_back(std::move(c));
        }
    p.offersBack = !s.ended && (s.goesBack || std::any_of(s.tasks.begin(), s.tasks.end(), [](const RoundTask& t) { return t.receipt->canPutBack() || t.receipt->state == State::PuttingBack; }));
    Words message = messageOf(s, outcomeOf(s));
    if (s.ended && anyStep(s, inPlace)) follow(message, say("Cannot be put back: the project was closed."));
    p.message = message.shown();
    return p;
}

uint64_t changeId(uint64_t task, size_t step) { return task << kStepBits | step; }
uint64_t taskOf(uint64_t change) { return change >> kStepBits; }
size_t stepOf(uint64_t change) { return (size_t)(change & ((1u << kStepBits) - 1)); }

std::string clockText(int64_t wallMs, int64_t nowMs)
{
    const time_t at = wallMs / 1000, now = nowMs / 1000;
    tm then{}, today{};
    localtime_s(&then, &at);
    localtime_s(&today, &now);
    char text[32];
    strftime(text, sizeof text, then.tm_yday == today.tm_yday && then.tm_year == today.tm_year ? "%H:%M" : "%Y-%m-%d %H:%M", &then);
    return text;
}

} // namespace cunductor::requests
