// The parameter step, as a task of one step.
#include "check.h"
#include "param_bench.h"
#include "script_step.h"

#include <limits>

namespace cunductor::edit::test {
namespace {

void proposalAndApply()
{
    Bench b;
    CHECK(b.id.size() == 32);
    CHECK(b.id.find_first_not_of("0123456789abcdef") == std::string::npos);
    Receipt r = b.get();
    const Description what = r.shown.steps[0].what;
    CHECK(r.state == State::Open);
    CHECK(*what.old.normalized == 0.25 && what.old.text == "2.5 dB");
    CHECK(*what.wanted.normalized == 0.75 && what.wanted.text == "7.5 dB");
    CHECK((what.target == std::vector<cunductor::Words>{ "Bass", "EQ", "High gain" }));
    CHECK(what.action == Action::Change && what.replaces && what.noun == "parameter" && what.count == 1);
    CHECK(what.canPutBack && what.warning.empty() && !r.shown.steps[0].checkedInPart);
    CHECK(r.proposedMs == b.host.wall);
    CHECK(r.closedMs == 0 && !r.steps[0].apply.reached);
    CHECK(b.host.writes == 0 && b.host.calls.empty());

    b.host.wall += 10;
    CHECK(b.book.apply(b.id) == Refusal::None);
    CHECK(b.host.calls == "reset begin perform end ");
    r = b.get();
    CHECK(r.state == State::Running && r.steps[0].apply.running);
    CHECK(r.steps[0].apply.result == Result::None && !r.steps[0].apply.reached);
    CHECK(r.closedMs == b.host.wall && b.book.busy());

    const int observed = b.host.observed;  // the read back that counts comes later
    CHECK(b.book.pump() == kSettle);
    b.host.steady += kSettle - 1;
    CHECK(b.book.pump() == 1);
    CHECK(b.host.observed == observed && b.get().state == State::Running);

    b.host.steady += 1;
    b.host.wall += 20;
    CHECK(!b.book.pump());
    r = b.get();
    CHECK(r.state == State::Done && r.steps[0].apply.result == Result::Applied && !b.book.busy());
    CHECK(r.steps[0].apply.reached && *r.steps[0].apply.reached->normalized == 0.75);
    CHECK(r.steps[0].apply.reached->text == "7.5 dB");
    CHECK(r.steps[0].apply.readMs == b.host.wall && r.finishedMs == b.host.wall && r.canPutBack());
    CHECK(!b.book.pump());
}

// Every change between proposal and click writes nothing and ends the task with its own reason.
void refusedOnApply(void (*change)(FakeHost&), Refusal expected, int line, bool alsoProposed = true)
{
    Bench b;
    change(b.host);
    check(b.book.apply(b.id) == expected, "apply refuses with its reason", __FILE__, line);
    check(b.host.writes == 0 && b.host.calls.empty(), "nothing written", __FILE__, line);
    const Receipt r = b.get();
    check(r.state == State::Refused && r.refusal == expected, "recorded as refused", __FILE__, line);
    check(b.book.apply(b.id) == Refusal::NotOpen, "refused is final", __FILE__, line);
    check(b.book.putBack(b.id) == Refusal::NotApplied, "nothing to put back", __FILE__, line);
    check(!b.book.pump(), "nothing runs", __FILE__, line);
    if (!alsoProposed) return;
    // The same change seen at proposal time: nothing is recorded.
    FakeHost host;
    TaskBook book{ host };
    const ParamRequest req = request(host);
    change(host);
    const Proposed p = propose(book, host, req);
    check(p.refusal == expected && p.id.empty(), "propose refuses too", __FILE__, line);
}

void recheckOnApply()
{
    refusedOnApply([](FakeHost& h) { h.value = 0.5; }, Refusal::ValueChanged, __LINE__);
    refusedOnApply([](FakeHost& h) { h.value = 0.25 + 2e-6; }, Refusal::ValueChanged, __LINE__);
    refusedOnApply([](FakeHost& h) { h.value = std::numeric_limits<double>::quiet_NaN(); }, Refusal::ValueChanged, __LINE__);
    refusedOnApply([](FakeHost& h) { h.plugin = 101; }, Refusal::PluginReplaced, __LINE__);
    refusedOnApply([](FakeHost& h) { h.plugin = 0; }, Refusal::PluginReplaced, __LINE__);
    refusedOnApply([](FakeHost& h) { h.selectedTrack = 11; }, Refusal::OtherTrack, __LINE__);
    refusedOnApply([](FakeHost& h) { h.selectedTrack = 0; }, Refusal::OtherTrack, __LINE__);
    refusedOnApply([](FakeHost& h) { h.project = 2; }, Refusal::OtherProject, __LINE__);
    refusedOnApply([](FakeHost& h) { h.generation = 2; }, Refusal::ParameterChanged, __LINE__);
    refusedOnApply([](FakeHost& h) { h.generation = -1; }, Refusal::ParameterChanged, __LINE__);
    refusedOnApply([](FakeHost& h) { h.readable = false; }, Refusal::Unreadable, __LINE__);
    refusedOnApply([](FakeHost& h) { h.writeAutomation = true; }, Refusal::WriteAutomation, __LINE__);
    refusedOnApply([](FakeHost& h) { h.modulated = true; }, Refusal::Modulated, __LINE__);

    refusedOnApply([](FakeHost& h) { h.unit = "ms"; }, Refusal::MeaningChanged, __LINE__, false);

    // Only one of the two texts he read is another one now.
    for (double at : { 0.25, 0.75 }) {
        Bench half;
        half.host.renamed = at;
        CHECK(half.book.apply(half.id) == Refusal::MeaningChanged && half.host.writes == 0);
        CHECK(half.get().detail == (at == 0.25 ? "2.5 dB is now 1/4" : "7.5 dB is now 1/4"));
    }

    FakeHost host;  // an earlier step of the same task switches the mode
    TaskBook book{ host };
    auto mode = script("mode");
    mode->duringWrite = [&] { host.unit = "ms"; };
    Task both = task(host, request(host));
    both.steps.insert(both.steps.begin(), std::make_unique<ScriptStep>(mode));
    const std::string id = book.propose(std::move(both)).id;
    book.apply(id);
    run(book, host);
    CHECK(book.receipt(id)->state == State::Stopped && book.receipt(id)->failedStep == size_t{ 1 } && host.writes == 0);
    CHECK(book.receipt(id)->refusal == Refusal::MeaningChanged && book.receipt(id)->detail == "2.5 dB is now 2.5 ms");

    Bench b;  // a float's worth of noise is the same value, and put back writes what was there just before
    const double noisy = 0.25 + 5e-7;
    b.host.value = noisy;
    b.applyAndRead();
    CHECK(b.applied().result == Result::Applied);
    CHECK(b.putBack() == Refusal::None);
    CHECK(b.host.value == noisy);
}

void refusedOnPropose()
{
    FakeHost host;
    TaskBook book{ host };
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (double bad : { nan, -0.1, 1.1 }) {
        CHECK(propose(book, host, bad).refusal == Refusal::BadValue);
        ParamRequest seen = request(host);
        seen.seen = bad;
        CHECK(propose(book, host, seen).refusal == Refusal::BadValue);
    }
    CHECK(propose(book, host, 0.25).refusal == Refusal::NoChange);
    host.randomWorks = false;
    CHECK(propose(book, host).refusal == Refusal::NoRandom);
    host.randomWorks = true;

    host.randomRepeats = true;  // a generator that repeats must not give two receipts one id
    const Proposed first = propose(book, host);
    CHECK(first.refusal == Refusal::None);
    book.stop(first.id);
    CHECK(propose(book, host).refusal == Refusal::NoRandom);
}

// A task that is not to begin leaves nothing: neither a receipt nor its place.
void forgotten()
{
    Bench b;
    b.host.steady += 60 * 60 * 1000;
    CHECK(b.get().state == State::Open);        // it waits as long as it has to
    b.book.forget(b.id);
    CHECK(!b.book.receipt(b.id) && b.book.apply(b.id) == Refusal::UnknownId && b.host.writes == 0);
    CHECK(propose(b.book, b.host).refusal == Refusal::None);

    Bench begun;
    begun.applyAndRead();
    begun.book.forget(begun.id);
    CHECK(begun.get().state == State::Done);
}

void doubleApply()
{
    Bench b;
    CHECK(b.book.apply(b.id) == Refusal::None);
    b.host.value = 0.25;  // even if the write has not landed yet
    CHECK(b.book.apply(b.id) == Refusal::NotOpen);
    CHECK(b.host.writes == 1);
    b.read();
    CHECK(b.book.apply(b.id) == Refusal::NotOpen);
    CHECK(b.host.writes == 1);

    Bench inside;  // the second click delivered from inside the edit call
    Refusal nested = Refusal::None;
    inside.host.duringPerform = [&] {
        inside.host.duringPerform = nullptr;
        inside.host.value = 0.25;
        nested = inside.book.apply(inside.id);
        inside.host.value = 0.75;
    };
    CHECK(inside.book.apply(inside.id) == Refusal::None);
    CHECK(nested == Refusal::NotOpen);
    CHECK(inside.host.writes == 1);

    CHECK(inside.book.apply("nothing") == Refusal::UnknownId);
}

void oneAtATime()
{
    Bench b;
    const Proposed second = propose(b.book, b.host, 0.9);
    CHECK(second.refusal == Refusal::Busy && second.id.empty());
    CHECK(b.get().state == State::Open && *b.get().shown.steps[0].what.wanted.normalized == 0.75);
    b.book.apply(b.id);
    CHECK(propose(b.book, b.host, 0.9).refusal == Refusal::Busy);  // read back due
    b.read();
    CHECK(propose(b.book, b.host, 0.9).refusal == Refusal::None);
}

void readbackResults()
{
    Bench step;  // the plug-in rounds what it gets
    step.host.stored = [](double) { return 0.7; };
    step.applyAndRead();
    CHECK(step.applied().result == Result::DifferentValue && step.get().state == State::Done);
    CHECK(step.applied().reached->text == "7.0 dB");

    Bench ignored;
    ignored.host.stored = [](double) { return 0.25; };
    ignored.applyAndRead();
    CHECK(ignored.get().state == State::Stopped && ignored.applied().result == Result::NotConfirmed);
    CHECK(*ignored.applied().reached->normalized == 0.25);
    CHECK(ignored.putBack() == Refusal::None && ignored.back().result == Result::NothingThere);  // nothing of ours is there
    CHECK(ignored.host.writes == 1 && ignored.get().state == State::PutBack && !ignored.get().canPutBack());

    Bench late;     // Cubase has the new value and the plug-in still says the old one, forwards and back
    late.host.lateLooks = 6;
    const auto wait = [](Bench& b) { for (b.read(); b.book.busy(); b.book.pump()) b.host.steady += kPollMs; };
    late.book.apply(late.id), wait(late);
    CHECK(late.get().state == State::Done && late.applied().result == Result::Applied && late.host.value == late.applied().reached->normalized);
    CHECK(late.putBack() == Refusal::None), wait(late);
    CHECK(late.back().result == Result::Applied && late.host.value == 0.25 && late.host.writes == 2);
    Bench never;    // for ever: it says so after two seconds
    never.host.lateLooks = -1;
    const int64_t since = never.host.steady;
    never.book.apply(never.id), wait(never);
    CHECK(never.get().state == State::Stopped && never.applied().result == Result::NotConfirmed && never.host.steady - since >= 2000 && never.host.steady - since < 3000);

    for (void (*lose)(FakeHost&) : { +[](FakeHost& h) { h.plugin = 101; }, +[](FakeHost& h) { h.project = 2; },
                                     +[](FakeHost& h) { h.readable = false; } }) {
        Bench b;
        b.book.apply(b.id);
        lose(b.host);
        b.read();
        CHECK(b.get().state == State::Stopped && b.applied().result == Result::NotConfirmed && !b.applied().reached);
        CHECK(!b.book.busy());
    }

    Bench moved;  // another track selected before the read back: still confirmed
    moved.book.apply(moved.id);
    moved.host.selectedTrack = 11;
    moved.read();
    CHECK(moved.applied().result == Result::Applied);
}

// Automation and the value Cubase holds (cunductor-plan.md, "Measured").
void automation()
{
    Bench playing;  // the curve pulls the value back after the write
    playing.host.readAutomation = true;
    playing.book.apply(playing.id);
    playing.host.value = 0.25;
    playing.read();
    CHECK(playing.applied().result == Result::TakenBack && playing.get().state == State::Stopped);
    CHECK(playing.applied().detail == "automation controls this parameter");

    Bench other;  // the curve is somewhere else entirely
    other.host.readAutomation = true;
    other.book.apply(other.id);
    other.host.value = 0.4;
    other.read();
    CHECK(other.applied().result == Result::TakenBack);

    Bench stopped;  // the plug-in shows the new value, Cubase's own stays on the curve
    stopped.host.readAutomation = true;
    stopped.host.curve = 0.25;
    stopped.applyAndRead();
    CHECK(stopped.applied().result == Result::TakenBack);
    CHECK(stopped.putBack() == Refusal::None && stopped.host.value == 0.25);

    Bench blind;  // Read is on and Cubase's value cannot be read: no claim
    blind.host.readAutomation = true;
    blind.host.heldReadable = false;
    blind.applyAndRead();
    CHECK(blind.applied().result == Result::NotConfirmed);

    Bench idle;  // Read on without a curve is the normal case
    idle.host.readAutomation = true;
    idle.applyAndRead();
    CHECK(idle.applied().result == Result::Applied);

    Bench moving;  // the same, and the value moves after the write
    moving.host.readAutomation = true;
    moving.host.heldReadable = false;
    moving.book.apply(moving.id);
    moving.host.value = 0.25;
    moving.read();
    CHECK(moving.applied().result == Result::TakenBack);

    for (bool readOn : { false, true }) {  // Cubase keeps what was sent, the plug-in rounds it: not automation
        Bench rounded;
        rounded.host.readAutomation = readOn;
        rounded.host.curve = 0.75;
        rounded.host.stored = [](double) { return 0.7; };
        rounded.applyAndRead();
        CHECK(rounded.applied().result == Result::DifferentValue && rounded.get().state == State::Done);
    }

    Bench off;  // without Read, what Cubase holds is not asked
    off.host.curve = 0.25;
    off.applyAndRead();
    CHECK(off.applied().result == Result::Applied);

    FakeHost host;
    host.readAutomation = true;
    TaskBook book{ host };
    const std::string id = propose(book, host).id;
    CHECK(!book.receipt(id)->shown.steps[0].what.warning.empty());  // said before the click
}

void selection()
{
    FakeHost host;
    TaskBook book{ host };
    ParamRequest r = request(host);
    r.needsSelection = false;
    const std::string id = propose(book, host, r).id;
    host.selectedTrack = 11;
    CHECK(book.apply(id) == Refusal::None);
}

}  // namespace

void paramTests()
{
    proposalAndApply();
    recheckOnApply();
    refusedOnPropose();
    forgotten();
    doubleApply();
    oneAtATime();
    readbackResults();
    automation();
    selection();
}

}  // namespace cunductor::edit::test
