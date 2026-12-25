#include "cunductor/param_step.h"

#include <cmath>

#include "cunductor/texts.h"

namespace cunductor::edit {
namespace {

// Past the 0.3 s in which Cubase still holds an edit pending, so the next write can reset the merge window.
constexpr int64_t kSettleMs = 400;
// Cubase has the new value, the plug-in still says the old one: it takes values in with the audio, and Cubase pauses that at times.
constexpr int kLateLooks = 40;      // of kPollMs, 2 seconds

// Written so that NaN is never the same as anything.
bool same(double a, double b) { return std::fabs(a - b) <= kValueTolerance; }

bool normalised(double v) { return v >= 0.0 && v <= 1.0; }

// Whether `now` still is what a write expects; the order keeps the later answers meaningful.
Refusal recheck(const Target& target, const Observation& now, bool mustBeSelected, int32_t generation, double expected)
{
    if (now.project != target.project) return Refusal::OtherProject;
    if (mustBeSelected && now.selectedTrack != target.track) return Refusal::OtherTrack;
    if (now.plugin != target.plugin) return Refusal::PluginReplaced;
    if (now.generation < 0 || now.generation != generation) return Refusal::ParameterChanged;
    if (!now.readable) return Refusal::Unreadable;
    if (!same(now.value, expected)) return Refusal::ValueChanged;
    if (now.writeAutomation) return Refusal::WriteAutomation;
    if (now.modulated) return Refusal::Modulated;
    return Refusal::None;
}

Check verdict(Refusal why)
{
    if (why == Refusal::None) return { Check::Verdict::Go, Refusal::None, {} };
    return { Check::Verdict::Refuse, why, {} };
}

Check otherMeaning(const Words& shown, const std::string& now)
{
    return { Check::Verdict::Refuse, Refusal::MeaningChanged, now.empty() ? say("{0} is without a text now", shown) : say("{0} is now {1}", shown, now) };
}

// What a read back after a write says. With Read on the curve wins, which shows in the value Cubase holds: it is no
// longer what we wrote, even while the plug-in still shows it. Without that value, one that has moved since the turn of
// the write (`atOnce`) was moved by the curve, and one that has not moved proves nothing.
Result outcome(const Observation& now, const Observation& atOnce, double aim, double previous, Words& detail)
{
    if (now.readAutomation) {
        const bool moved = atOnce.readable && !same(now.value, atOnce.value);
        if (now.held ? !same(*now.held, aim) : moved) {
            detail = say("automation controls this parameter");
            return Result::TakenBack;
        }
        if (!now.held) {
            detail = say("automation Read is on and the value Cubase holds cannot be read");
            return Result::NotConfirmed;
        }
    }
    if (same(now.value, aim)) return Result::Applied;
    return same(now.value, previous) ? Result::NotConfirmed : Result::DifferentValue;
}

}  // namespace

ParamStep::ParamStep(ParamHost& host, ParamRequest request) : host_(host), request_(std::move(request))
{
    const Target& target = request_.target;
    const Observation now = host_.observe(target);
    const bool agrees = same(now.value, request_.seen);

    shown_.action = Action::Change;
    shown_.replaces = true;
    shown_.noun = say("parameter");
    shown_.target = { request_.track, request_.plugin, request_.param };
    // A value that is not the one the client saw is refused by check().
    shown_.old = { agrees ? now.text : std::string(), agrees ? now.value : request_.seen };
    shown_.wanted.normalized = request_.wanted;
    if (now.project == target.project && now.plugin == target.plugin && now.readable && normalised(request_.wanted))
        shown_.wanted.text = host_.valueText(target, request_.wanted);
    if (now.readAutomation) shown_.warning = shorter("automation Read is on: a curve can take the change back", say("automation Read is on"));
    generation_ = target.generation;
}

Limits ParamStep::limits() const
{
    Limits limits;
    limits.settleMs = kSettleMs;
    return limits;
}

Check ParamStep::check()
{
    if (!normalised(request_.seen) || !normalised(request_.wanted)) return verdict(Refusal::BadValue);
    checked_ = host_.observe(request_.target);
    const Refusal why = recheck(request_.target, checked_, request_.needsSelection, request_.target.generation,
                                *shown_.old.normalized);
    if (why != Refusal::None) return verdict(why);
    if (same(checked_.value, request_.wanted)) return verdict(Refusal::NoChange);
    // He clicked on the texts. A mode switched since gives the same values another meaning.
    const std::string wanted = host_.valueText(request_.target, request_.wanted);
    if (checked_.text != shown_.old.text) return otherMeaning(shown_.old.text, checked_.text);
    if (wanted != shown_.wanted.text) return otherMeaning(shown_.wanted.text, wanted);
    return verdict(Refusal::None);
}

Progress ParamStep::write()
{
    before_ = checked_.value;
    ours_ = request_.wanted;
    generation_ = request_.target.generation;
    edit(request_.wanted);
    atOnce_ = host_.observe(request_.target);
    return { Progress::Status::Done, {} };
}

std::optional<Reading> ParamStep::readBack()
{
    Observation now;
    Reading reading = look(request_.wanted, before_, now);
    if (late(reading, now, request_.wanted)) return std::nullopt;
    if (reading.reached) {
        // Another value is ours only if the plug-in made it of our write: it was there at once, or Cubase still holds what we sent.
        // Otherwise he has set it since, and put back must find it and leave it.
        const bool atOnce = atOnce_.readable && !same(atOnce_.value, before_);
        if (reading.result == Result::DifferentValue && now.held && same(*now.held, request_.wanted)) ours_ = now.value;
        else if (reading.result != Result::Applied && atOnce) ours_ = atOnce_.value;
        if (reading.result == Result::DifferentValue && !same(now.value, ours_)) reading.detail = say("it was changed again right after it was written");
        // Our own write may change the parameter metadata (a mode switch); what holds now is what put back expects.
        generation_ = now.generation;
    }
    return reading;
}

Check ParamStep::checkPutBack(bool over)
{
    // He may have selected another track since: the old value still belongs where we wrote.
    checked_ = host_.observe(request_.target);
    Refusal why = recheck(request_.target, checked_, false, generation_, ours_);
    from_ = ours_;
    // The value at the cursor is neither ours nor his.
    if ((why == Refusal::None || why == Refusal::ValueChanged) && checked_.curve == Observation::Curve::Moves)
        return { Check::Verdict::Refuse, Refusal::StepRefused, shorter("automation controls this parameter now: it can go back when the curve is gone or Read is off", say("automation controls this parameter")) };
    // The same parameter with the old value: he, Cubase or the plug-in has taken it back.
    if (why == Refusal::ValueChanged && same(checked_.value, before_)) return { Check::Verdict::Nothing, Refusal::None, {} };
    if (why != Refusal::ValueChanged) return verdict(why);
    if (checked_.curve == Observation::Curve::Rests) return verdict(recheck(request_.target, checked_, false, generation_, from_ = checked_.value));
    if (over) why = recheck(request_.target, checked_, false, generation_, from_ = checked_.value);
    Check check = verdict(why);
    check.his = Value{ checked_.text, checked_.value };
    return check;
}

Progress ParamStep::putBack()
{
    edit(before_);
    atOnce_ = host_.observe(request_.target);
    return { Progress::Status::Done, {} };
}

std::optional<Reading> ParamStep::readPutBack()
{
    Observation now;
    Reading reading = look(before_, from_, now);
    if (late(reading, now, before_)) return std::nullopt;
    return reading;
}

void ParamStep::foundAgain(uint64_t track, int32_t generation)
{
    request_.target.track = track;
    request_.target.generation = generation_ = generation;
}

void ParamStep::edit(double normalized)
{
    // Without the reset Cubase folds the write into His own edit of the last seconds, and undo would take both.
    host_.resetMergeWindow();
    host_.beginEdit(request_.target);
    host_.performEdit(request_.target, normalized);
    host_.endEdit(request_.target);
    late_ = 0;
}

bool ParamStep::late(const Reading& reading, const Observation& now, double aim)
{
    return reading.result == Result::NotConfirmed && reading.reached && now.held && same(*now.held, aim) && ++late_ <= kLateLooks;
}

Reading ParamStep::look(double aim, double previous, Observation& now)
{
    now = host_.observe(request_.target);
    Reading reading;
    if (now.project != request_.target.project || now.plugin != request_.target.plugin || !now.readable) return reading;
    reading.reached = Value{ now.text, now.value };
    reading.result = outcome(now, atOnce_, aim, previous, reading.detail);
    return reading;
}

}  // namespace cunductor::edit
