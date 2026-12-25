#include "task_result.h"

#include <algorithm>
#include <cstdio>

#include "cunductor/texts.h"

namespace cunductor::requests {
namespace {

using edit::Refusal;
using edit::Result;
using edit::State;

// A step that only looks: it has not stopped the others.
bool failedToShow(const edit::StepRecord& s)
{
    const Result r = s.apply.result;
    return r == Result::None ? s.apply.refusal != Refusal::None : r != Result::Applied && r != Result::DifferentValue;
}
bool anyUndone(const edit::Receipt& r) { return std::any_of(r.steps.begin(), r.steps.end(), undoneByHim); }
// Put back by us, and he has redone it.
bool isBackAgain(const edit::StepRecord& s) { return s.there == true && (s.back.result == Result::Applied || s.back.result == Result::NothingThere); }

const char* nameOf(Result r)
{
    switch (r) {
    case Result::None: return "not_started";
    case Result::Applied: return "done";
    case Result::DifferentValue: return "other_value";
    case Result::Partly: return "partly";
    case Result::TakenBack: return "taken_by_automation";
    case Result::NotConfirmed: return "not_confirmed";
    case Result::Unknown: return "unknown";
    case Result::NothingThere: return "put_back";
    }
    return "unknown";
}

const char* codeOf(Cause cause)
{
    switch (cause) {
    case Cause::None: break;
    case Cause::ProjectSwitched: return "project_switched";
    case Cause::StoppedByUser: return "stopped_by_user";
    case Cause::StoppedByClient: return "taken_back";
    }
    return nullptr;
}

std::string shown(const edit::Value& v)
{
    if (!v.text.empty() || !v.normalized) return v.text;
    char buf[32];
    snprintf(buf, sizeof buf, "%.4g (0 to 1)", *v.normalized);
    return buf;
}

Json stepResult(const edit::ShownStep& shownStep, const edit::StepRecord& s, size_t number)
{
    Json target = Json::array();
    for (const Words& t : shownStep.what.target) target.push(t.en());
    Json j = Json::object().set("step", (int64_t)number).set("target", std::move(target));
    if (const std::string old = shown(shownStep.what.old); !old.empty()) j.set("old", old);
    if (const std::string wanted = shown(shownStep.what.wanted); !wanted.empty()) j.set("wanted", wanted);
    if (!shownStep.what.title.empty()) j.set("what", shownStep.what.title.en());
    if (!shownStep.what.oldCurve.empty()) j.set("old_curve", Json::parse(shownStep.what.oldCurve).value_or(Json()));
    if (!shownStep.what.newCurve.empty()) j.set("new_curve", Json::parse(shownStep.what.newCurve).value_or(Json()));
    if (shownStep.what.count > 1 && shownStep.what.along.empty()) j.set("count", (int64_t)shownStep.what.count);
    if (!shownStep.what.along.empty()) {
        Json along = Json::array();
        for (const edit::Along& a : shownStep.what.along) along.push(a.name.en());
        j.set("moves_along", std::move(along));
    }

    const bool back = s.back.running || s.back.result != Result::None || s.back.refusal != Refusal::None;
    const edit::Attempt& a = back ? s.back : s.apply;
    std::string state = nameOf(a.result), why = a.detail;
    if (a.running) state = "running", why = sentenceOf(Refusal::None, a.doing);
    else if (goneSince(s) && s.replaced) state = "replaced", why = "a later change of an AI client took its place";
    else if (undoneByHim(s)) state = "put_back", why = shownStep.what.action == edit::Action::Create ? "it is not in the project any more, undone or deleted in Cubase" : "it was undone or changed again since";
    else if (back && !s.inPlace()) state = "put_back";
    else if (back) state = leftOf(s) == Left::Ours ? "kept" : leftOf(s) == Left::Changed ? "changed_since" : "unknown";
    else if (a.result == Result::None && a.refusal != Refusal::None) state = "refused";
    if (a.refusal != Refusal::None && !goneSince(s)) why = sentenceOf(a.refusal, a.detail);
    if (back && !a.running && s.inPlace()) why = whyLeft(s);
    j.set("state", state);
    const bool stays = back && !a.running && s.inPlace();
    if (stays && !a.over && a.his) j.set("now", shown(*a.his));
    else if (a.reached && !goneSince(s)) j.set("now", shown(*a.reached));       // what was read after the write is gone with his undo
    if (stays) j.set("with_consent", a.ifAgreed);
    if (tookHis(s)) {
        j.set("overwrote", shown(*a.his));
        if (std::optional<Json> as = Json::parse(a.hisAgain); as && !as->members().empty()) j.set("overwrote_as", std::move(*as));
    }
    if (!back && !shownStep.what.note.empty()) j.set("note", shownStep.what.note.en());
    if (!why.empty()) j.set("why", why);
    else if (state == "not_started" && !shownStep.what.warning.empty()) j.set("warning", shownStep.what.warning.en());
    return j;
}

} // namespace

const char* stateName(const edit::Receipt& r)
{
    switch (anyUndone(r) && r.state != State::PuttingBack ? State::PutBack : r.state) {
    case State::Open:
    case State::Running: return "running";
    case State::Done: return "done";
    case State::Stopped: return "stopped";
    case State::Refused: return "refused";
    case State::PuttingBack: return "putting_back";
    case State::PutBack: break;
    }
    const auto any = [&](auto what) { return std::any_of(r.steps.begin(), r.steps.end(), what); };
    if (!any([](const edit::StepRecord& s) { return s.inPlace(); })) return "put_back";
    return any([](const edit::StepRecord& s) { return s.apply.result != Result::None && !s.inPlace() && !s.keeps; }) ? "partly_put_back" : "not_put_back";
}

Cause causeOf(const edit::Receipt& r, Cause asked)
{
    const bool fits = r.state == State::Running || r.refusal == Refusal::Withdrawn;
    return fits && r.state != State::PuttingBack && r.state != State::PutBack ? asked : Cause::None;
}

bool goneSince(const edit::StepRecord& s)
{
    const Result r = s.apply.result, b = s.back.result;
    return s.there == false && !s.inPlace() && (r == Result::Applied || r == Result::DifferentValue || r == Result::Partly) && b != Result::Applied && b != Result::NothingThere;
}

bool undoneByHim(const edit::StepRecord& s) { return goneSince(s) && !s.replaced; }

bool tookHis(const edit::StepRecord& s) { return s.back.over && s.back.his && s.back.result != Result::None && !isBackAgain(s); }

Left leftOf(const edit::StepRecord& s)
{
    if (isBackAgain(s)) return Left::Ours;
    const edit::Attempt& b = s.back;
    switch (b.refusal) {
    case Refusal::None: break;
    case Refusal::ValueChanged:
    case Refusal::HasChanged: return Left::Changed;
    case Refusal::OtherProject:
    case Refusal::LeftBehind:
    case Refusal::PluginReplaced:
    case Refusal::ParameterChanged:
    case Refusal::Unreadable: return Left::Unsure;
    // A step that never knew what it had left does not know it now either.
    case Refusal::StepRefused: return s.apply.result == Result::Unknown || s.apply.result == Result::NotConfirmed ? Left::Unsure : Left::Ours;
    default: return Left::Ours;
    }
    if (b.result == Result::DifferentValue || b.result == Result::TakenBack) return Left::Changed;
    return b.result == Result::Partly || (b.result == Result::NotConfirmed && b.reached) ? Left::Ours : Left::Unsure;
}

Words whyLeft(const edit::StepRecord& s)
{
    const edit::Attempt& b = s.back;
    if (isBackAgain(s)) return shorter("It is in the project again, redone in Cubase.", say("Redone in Cubase."));
    if (b.refusal != Refusal::None) return sentenceOf(b.refusal, b.detail);
    if (!b.detail.empty()) return sentenceOf(Refusal::StepRefused, b.detail);
    switch (leftOf(s)) {
    case Left::Ours: return b.result == Result::Partly ? say("Only part of it went back.") : say("It did not go back.");
    case Left::Changed: return shorter("It did not go back to the old value: there is another one now.", say("Another value is there now."));
    case Left::Unsure: break;
    }
    return shorter("It could not be read whether it went back. Please look yourself.", say("Could not be read. Please check it in Cubase."));
}

const char* codeOf(Refusal why)
{
    switch (why) {
    case Refusal::None: return "none";
    case Refusal::UnknownId: return "unknown_task";
    case Refusal::NotOpen: return "not_open";
    case Refusal::NotApplied: return "not_applied";
    case Refusal::Busy: return "another_task";
    case Refusal::ShutDown: return "stopping";
    case Refusal::NoRandom: return "failed";
    case Refusal::OtherProject: return "project_switched";
    case Refusal::Withdrawn: return "taken_back";
    case Refusal::NoSteps: return "no_steps";
    case Refusal::TooManySteps: return "too_many_steps";
    case Refusal::TooMuch: return "too_much";
    case Refusal::TextTooLong: return "text_too_long";
    case Refusal::BadStep: return "bad_step";
    case Refusal::ChangedAfterShown: return "changed_after_shown";
    case Refusal::StepRefused: return "step_refused";
    case Refusal::HasChanged: return "has_changed";
    case Refusal::CannotCheck: return "cannot_check";
    case Refusal::NotDone: return "not_done";
    case Refusal::Needed: return "needed";
    case Refusal::CannotPutBack: return "cannot_put_back";
    case Refusal::LeftBehind: return "left_behind";
    case Refusal::BadValue: return "bad_value";
    case Refusal::NoChange: return "no_change";
    case Refusal::OtherTrack: return "other_track";
    case Refusal::PluginReplaced: return "gone";
    case Refusal::ParameterChanged: return "parameter_changed";
    case Refusal::Unreadable: return "unreadable";
    case Refusal::ValueChanged: return "value_changed";
    case Refusal::MeaningChanged: return "meaning_changed";
    case Refusal::WriteAutomation: return "automation_write";
    case Refusal::Modulated: return "modulated";
    }
    return "failed";
}

Words sentenceOf(Refusal why, const Words& detail)
{
    // What the step says is the more exact part where the refusal only says "no".
    const bool plain = why == Refusal::None || why == Refusal::StepRefused || why == Refusal::HasChanged || why == Refusal::NotDone || why == Refusal::BadStep || why == Refusal::TextTooLong;
    if (plain && (why == Refusal::None || !detail.empty())) return sentence(detail);
    return sentence(plain || detail.empty() ? edit::describe(why) : say("{0}: {1}", edit::describe(why), detail));
}

Json taskResult(const edit::Receipt& r, Cause cause, const std::string& waitingFor)
{
    const bool over = r.state != State::Open && r.state != State::Running && r.state != State::PuttingBack;
    Json j = Json::object().set("id", r.id).set("title", r.shown.title).set("state", stateName(r)).set("over", over);
    if (over && anyUndone(r)) j.set("reason", "undone_in_cubase");
    else if (const char* c = codeOf(causeOf(r, cause))) j.set("reason", c);
    else if (r.refusal != Refusal::None && r.state != State::PutBack) j.set("reason", codeOf(r.refusal)).set("why", sentenceOf(r.refusal, r.detail).en());
    else if (r.state == State::Done && std::any_of(r.steps.begin(), r.steps.end(), failedToShow)) j.set("reason", "not_all");
    if (r.failedStep) j.set("failed_step", (int64_t)*r.failedStep + 1);
    if (!waitingFor.empty()) j.set("waiting_for", waitingFor);
    Json steps = Json::array();
    for (size_t i = 0; i < r.steps.size(); ++i) steps.push(stepResult(r.shown.steps[i], r.steps[i], i + 1));
    return j.set("steps", std::move(steps));
}

Json alreadySo(size_t step, const std::string& why) { return Json::object().set("step", (int64_t)step + 1).set("state", "already_so").set("why", why); }

Json withPassed(Json result, const std::vector<size_t>& numbers, const std::vector<Json>& passed)
{
    if (passed.empty() && (numbers.empty() || numbers.back() + 1 == numbers.size())) return result;     // each is the one the client counts
    const auto number = [&](int64_t of) { return of >= 1 && (size_t)of <= numbers.size() ? (int64_t)numbers[(size_t)of - 1] + 1 : of; };
    Json steps = Json::array();
    size_t next = 0;
    for (const Json& s : result["steps"].items()) {
        const int64_t n = number(s["step"].intOr(0));
        for (; next < passed.size() && passed[next]["step"].intOr(0) < n; ++next) steps.push(passed[next]);
        Json step = s;
        step.set("step", n);
        steps.push(std::move(step));
    }
    for (; next < passed.size(); ++next) steps.push(passed[next]);
    if (const int64_t failed = result["failed_step"].intOr(0)) result.set("failed_step", number(failed));
    return result.set("steps", std::move(steps));
}

Json notTaken(const std::string& reason, const std::string& why, std::optional<size_t> step)
{
    Json j = Json::object().set("state", "not_taken").set("over", true).set("reason", reason).set("why", why);
    if (step) j.set("step", (int64_t)*step + 1);
    return j;
}

} // namespace cunductor::requests
