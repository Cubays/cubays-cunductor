// The rules of a task on its way forwards (cunductor-plan.md, "One confirmation per task").
#include "check.h"
#include "script_step.h"

namespace cunductor::edit::test {
namespace {

int written(const std::vector<std::shared_ptr<Script>>& all)
{
    int n = 0;
    for (const auto& s : all) n += s->written;
    return n;
}

void runsInOrder()
{
    Rig rig;
    const auto all = scripts({ "a", "b", "c" });
    CHECK(rig.propose(all).refusal == Refusal::None);
    CHECK(rig.log == "check:a check:b check:c ");
    CHECK(rig.apply() == Refusal::None);
    // all checked before the first write, each again right before its own
    CHECK(rig.log == "check:a check:b check:c check:a write:a read:a check:b write:b read:b check:c write:c read:c ");
    CHECK(rig.get().state == State::Done && written(all) == 3 && !rig.get().failedStep);
}

void nothingChangesAfterShown()
{
    Rig rig;
    auto all = scripts({ "a", "b" });
    rig.propose(all);
    all[1]->what.count = 500;
    CHECK(rig.get().shown.steps[1].what.count == 1 && rig.get().shown.tallies[0].count == 2);
    CHECK(rig.apply() == Refusal::ChangedAfterShown);
    CHECK(written(all) == 0 && rig.get().state == State::Refused && rig.get().failedStep == 1u);

    Rig mid;  // and not while it runs either
    auto two = scripts({ "a", "b" });
    two[0]->duringWrite = [&] { two[1]->what.target = { "Lead" }; };
    mid.propose(two);
    mid.apply();
    CHECK(two[0]->written == 1 && two[1]->written == 0);
    CHECK(mid.get().state == State::Stopped && mid.get().refusal == Refusal::ChangedAfterShown);
    CHECK(mid.get().shown.steps[1].what.target[0] == "b");
}

void allCheckedBeforeTheFirstWrite()
{
    Rig rig;
    auto all = scripts({ "a", "b", "c" });
    rig.propose(all);
    all[2]->go = { Check::Verdict::Refuse, Refusal::StepRefused, "the track is frozen" };
    CHECK(rig.apply() == Refusal::StepRefused);
    CHECK(written(all) == 0);
    const Receipt r = rig.get();
    CHECK(r.state == State::Refused && r.failedStep == 2u && r.detail == "the track is frozen");

    Rig early;  // the same when it is proposed
    const Proposed p = early.propose(all);
    CHECK(p.refusal == Refusal::StepRefused && p.step == 2u && p.detail == "the track is frozen" && p.id.empty());

    Rig unnamed;  // a refusal without a reason is one all the same
    auto one = scripts({ "a" });
    one[0]->go = { Check::Verdict::Refuse, Refusal::None, {} };
    CHECK(unnamed.propose(one).refusal == Refusal::StepRefused);
}

void checkedAgainRightBeforeItsWrite()
{
    Rig rig;
    auto all = scripts({ "a", "b", "c" });
    all[0]->duringWrite = [&] { all[1]->go = { Check::Verdict::Refuse, Refusal::ValueChanged, {} }; };
    rig.propose(all);
    CHECK(rig.apply() == Refusal::None);
    CHECK(all[0]->written == 1 && all[1]->written == 0 && all[2]->written == 0);
    const Receipt r = rig.get();
    CHECK(r.state == State::Stopped && r.failedStep == 1u && r.refusal == Refusal::ValueChanged);
    CHECK(r.steps[0].apply.result == Result::Applied);
    CHECK(r.steps[1].apply.result == Result::None && r.steps[1].apply.refusal == Refusal::ValueChanged);
    CHECK(r.steps[2].apply.result == Result::None && r.steps[2].apply.refusal == Refusal::None);
}

void laterSteps()
{
    Rig rig;
    auto all = scripts({ "track", "notes", "mix" });
    all[1]->what.needs = { 0 };
    all[1]->go = { Check::Verdict::Later, Refusal::None, "whether the new track takes notes" };
    all[2]->what.needs = { 0 };  // says Go, but what it is built on is not there yet
    all[0]->duringWrite = [&] { all[1]->go = { Check::Verdict::Go, Refusal::None, {} }; };
    CHECK(rig.propose(all).refusal == Refusal::None);
    const Summary shown = rig.get().shown;
    CHECK(!shown.steps[0].checkedInPart && shown.steps[0].unchecked.empty());
    CHECK(shown.steps[1].checkedInPart && shown.steps[1].unchecked == "whether the new track takes notes");
    CHECK(shown.steps[2].checkedInPart && !shown.steps[2].unchecked.empty());
    rig.apply();
    CHECK(rig.get().state == State::Done);

    Rig alone;  // nothing to wait for: "later" is no answer
    auto one = scripts({ "a" });
    one[0]->go = { Check::Verdict::Later, Refusal::None, {} };
    CHECK(alone.propose(one).refusal == Refusal::CannotCheck);

    Rig never;  // still "later" when it is its turn
    auto two = scripts({ "a", "b" });
    two[1]->what.needs = { 0 };
    two[1]->go = { Check::Verdict::Later, Refusal::None, {} };
    never.propose(two);
    never.apply();
    CHECK(two[1]->written == 0 && never.get().state == State::Stopped);
    CHECK(never.get().refusal == Refusal::CannotCheck);
}

void firstFailureStopsTheTask()
{
    for (Result bad : { Result::NotConfirmed, Result::TakenBack, Result::Partly, Result::Unknown }) {
        Rig rig;
        auto all = scripts({ "a", "b", "c" });
        all[1]->reads = bad;
        rig.propose(all);
        rig.apply();
        const Receipt r = rig.get();
        CHECK(r.state == State::Stopped && r.failedStep == 1u && r.refusal == Refusal::NotDone);
        CHECK(r.steps[1].apply.result == bad && all[2]->written == 0);
    }
    Rig rounded;  // there, with another value: the task goes on
    auto all = scripts({ "a", "b" });
    all[0]->reads = Result::DifferentValue;
    rounded.propose(all);
    rounded.apply();
    CHECK(rounded.get().state == State::Done && all[1]->written == 1);

    Rig nothing;  // the write itself says that nothing came of it
    auto two = scripts({ "a", "b" });
    two[0]->writes = { Progress::Status::Nothing, "the instrument did not load" };
    nothing.propose(two);
    nothing.apply();
    const Receipt r = nothing.get();
    CHECK(r.state == State::Stopped && r.failedStep == 0u && r.detail == "the instrument did not load");
    CHECK(r.steps[0].apply.result == Result::None && two[1]->written == 0 && !r.canPutBack());
}

void noRetryAndNoRepair()
{
    Rig rig;
    auto all = scripts({ "a", "b" });
    all[1]->reads = Result::NotConfirmed;
    rig.propose(all);
    rig.apply();
    for (int i = 0; i < 5; ++i) {
        rig.host.steady += 60000;
        CHECK(!rig.book.pump());
        rig.get();
    }
    CHECK(rig.book.apply(rig.id) == Refusal::NotOpen);
    CHECK(all[0]->written == 1 && all[1]->written == 1);
    CHECK(all[0]->putBack == 0 && all[1]->putBack == 0);
    CHECK(rig.get().canPutBack());  // offered, not done
}

void severalTurns()
{
    Rig rig;
    auto all = scripts({ "a", "b" });
    all[0]->turns = 3;
    all[0]->limits.settleMs = 100;
    rig.propose(all);
    rig.log.clear();
    CHECK(rig.book.apply(rig.id) == Refusal::None);
    CHECK(rig.log == "check:a check:b check:a write:a ");  // resume() belongs to a later turn
    CHECK(rig.book.busy() && rig.get().steps[0].apply.running);
    CHECK(rig.book.pump() == kPollMs && rig.book.pump() == kPollMs && all[1]->written == 0);
    CHECK(rig.book.pump() == 100);  // done now; the read back has yet to come
    run(rig.book, rig.host);
    CHECK(all[0]->resumed == 3 && rig.get().state == State::Done && all[1]->written == 1);

    Rig slow;  // cannot tell yet
    auto one = scripts({ "a" });
    one[0]->unsure = 2;
    slow.propose(one);
    slow.log.clear();
    slow.book.apply(slow.id);
    CHECK(slow.log == "check:a check:a write:a read:a ");
    CHECK(slow.book.pump() == kPollMs);
    run(slow.book, slow.host);
    CHECK(slow.get().state == State::Done);
}

// Something open in Cubase: the step is tried until it goes, and Stop is there all the while.
void waitsForHim()
{
    Rig rig;
    const auto all = scripts({ "a", "b" });
    all[1]->turns = 1;
    all[1]->doing = "loading b";
    all[1]->writes = { Progress::Status::NotNow, "a list is open" };
    rig.propose(all);
    rig.log.clear();
    CHECK(rig.book.apply(rig.id) == Refusal::None && rig.get().steps[1].apply.doing == "loading b" && rig.book.waitingFor().empty());
    rig.book.pump();
    CHECK(rig.book.waitingFor() == "a list is open" && !rig.get().steps[1].apply.running && rig.get().steps[1].apply.doing.empty());
    for (int i = 0; i < 1000; ++i) rig.host.steady += rig.book.pump().value_or(0);     // far longer than a put back waits
    CHECK(rig.get().state == State::Running && rig.get().steps[0].apply.result == Result::Applied);
    all[1]->writes = { Progress::Status::Done, {} };
    run(rig.book, rig.host);
    CHECK(rig.get().state == State::Done && rig.get().steps[1].apply.result == Result::Applied && rig.get().steps[1].apply.doing.empty());

    all[1]->writesBack = { Progress::Status::NotNow, "a list is open" };
    const int64_t since = rig.host.steady;
    rig.putBack();
    CHECK(rig.host.steady - since >= kNotNowMs && rig.get().steps[1].back.detail == "a list is open" && rig.get().steps[0].back.result == Result::Applied);
    CHECK(rig.get().steps[1].inPlace() && rig.get().canPutBack());

    Rig stopped;
    const auto one = scripts({ "a", "b" });
    one[1]->writes = { Progress::Status::NotNow, "a list is open" };
    stopped.propose(one);
    stopped.book.apply(stopped.id);
    stopped.book.pump();
    stopped.book.stop(stopped.id);
    run(stopped.book, stopped.host);
    CHECK(stopped.get().state == State::Stopped && stopped.get().refusal == Refusal::Withdrawn && !stopped.get().steps[1].inPlace());
}

void readBackComesLater()
{
    for (int64_t asked : { int64_t{ 1 }, int64_t{ 100 }, int64_t{ 700 } }) {
        Rig rig;
        auto one = scripts({ "a" });
        one[0]->limits.settleMs = asked;
        rig.propose(one);
        rig.log.clear();
        rig.book.apply(rig.id);
        const int64_t wait = asked < 100 ? 100 : asked;  // never sooner than 100 ms
        CHECK(rig.book.pump() == wait);
        rig.host.steady += wait - 1;
        CHECK(rig.book.pump() == 1 && rig.log == "check:a check:a write:a ");
        rig.host.steady += 1;
        CHECK(!rig.book.pump() && rig.get().state == State::Done);
    }
}

void timeLimit()
{
    Rig rig;  // never finishes
    auto all = scripts({ "a", "b" });
    all[0]->turns = -1;
    all[0]->limits.timeLimitMs = 5000;
    rig.propose(all);
    rig.book.apply(rig.id);
    rig.host.steady += 4999;
    CHECK(rig.book.pump() && rig.get().state == State::Running);
    rig.host.steady += 1;
    CHECK(!rig.book.pump());
    const Receipt r = rig.get();
    CHECK(r.state == State::Stopped && r.failedStep == 0u);
    CHECK(r.steps[0].apply.result == Result::Unknown && !r.steps[0].apply.running && !r.steps[0].apply.detail.empty());
    CHECK(all[1]->written == 0 && !rig.book.busy());

    Rig mute;  // never able to tell
    auto one = scripts({ "a" });
    one[0]->unsure = -1;
    one[0]->limits.timeLimitMs = 5000;
    mute.propose(one);
    CHECK(mute.apply() == Refusal::None);
    CHECK(mute.get().steps[0].apply.result == Result::Unknown && mute.get().state == State::Stopped);

    Rig greedy;  // no kind may hold the book for ever
    auto two = scripts({ "a" });
    two[0]->turns = -1;
    two[0]->limits.timeLimitMs = int64_t{ 1 } << 60;
    greedy.propose(two);
    greedy.book.apply(greedy.id);
    greedy.host.steady += kMaxTimeLimitMs;
    CHECK(!greedy.book.pump() && greedy.get().state == State::Stopped);
}

void oneTaskAtATime()
{
    Rig rig;
    auto first = scripts({ "a" });
    rig.propose(first);
    rig.apply();
    const std::string done = rig.id;

    auto slow = scripts({ "b" });
    slow[0]->turns = 3;
    rig.propose(slow);
    const std::string open = rig.id;
    CHECK(rig.book.propose(rig.task(scripts({ "c" }))).refusal == Refusal::Busy);
    rig.book.apply(open);
    CHECK(rig.book.busy());
    CHECK(rig.book.propose(rig.task(scripts({ "c" }))).refusal == Refusal::Busy);
    CHECK(rig.book.putBack(done) == Refusal::Busy);
    CHECK(first[0]->putBack == 0);
}

void projectSwitch()
{
    Rig waiting;  // written, read back due
    auto all = scripts({ "a", "b" });
    all[0]->limits.settleMs = 100;
    waiting.propose(all);
    waiting.book.apply(waiting.id);
    waiting.host.project = 2;
    waiting.log.clear();
    CHECK(!waiting.book.pump() && waiting.log.empty());  // no step is asked anything
    Receipt r = waiting.get();
    CHECK(r.state == State::Stopped && r.refusal == Refusal::OtherProject && r.failedStep == 0u);
    CHECK(r.steps[0].apply.result == Result::NotConfirmed && all[1]->written == 0);
    CHECK(waiting.book.putBack(waiting.id) == Refusal::OtherProject && all[0]->putBack == 0);

    Rig working;
    auto slow = scripts({ "a", "b" });
    slow[0]->turns = 3;
    working.propose(slow);
    working.book.apply(working.id);
    working.host.project = 2;
    working.log.clear();
    CHECK(!working.book.pump() && working.log.empty());
    CHECK(working.get().steps[0].apply.result == Result::Unknown && slow[1]->written == 0);

    Rig inside;  // the switch happens inside a write
    auto two = scripts({ "a", "b" });
    two[0]->duringWrite = [&] { inside.host.project = 2; };
    inside.propose(two);
    inside.apply();
    CHECK(inside.log.find("read:a") == std::string::npos && two[1]->written == 0);
    CHECK(inside.get().steps[0].apply.result == Result::NotConfirmed);

    Rig pause;  // between two projects there is none for a moment: that ends nothing
    auto three = scripts({ "a", "b" });
    three[0]->limits.settleMs = 100;
    pause.propose(three);
    pause.book.apply(pause.id);
    pause.host.project = 0;
    pause.log.clear();
    for (int i = 0; i < 12; ++i) {
        CHECK(pause.book.pump() == kPollMs);
        pause.host.steady += 50;
    }
    CHECK(pause.log.empty() && pause.get().state == State::Running);
    pause.host.project = 1;
    run(pause.book, pause.host);
    CHECK(pause.get().state == State::Done && three[1]->written == 1);

    Rig empty;  // ... but not for good
    auto four = scripts({ "a", "b" });
    four[0]->limits.settleMs = 100;
    empty.propose(four);
    empty.book.apply(empty.id);
    empty.host.project = 0;
    CHECK(empty.book.pump().has_value());
    empty.host.steady += kPauseMs;
    CHECK(!empty.book.pump() && empty.get().state == State::Stopped && empty.get().refusal == Refusal::OtherProject && four[1]->written == 0);

    Rig atClick;  // at the click it is a no
    atClick.propose(scripts({ "a" }));
    atClick.host.project = 0;
    CHECK(atClick.book.apply(atClick.id) == Refusal::OtherProject && atClick.get().state == State::Refused);

    Rig returned;  // away and back: what waited can be applied, what was done put back
    auto last = scripts({ "a" });
    returned.propose(last);
    returned.host.project = 2;
    returned.host.project = 1;
    returned.apply();
    CHECK(returned.get().state == State::Done);
    returned.host.project = 2;
    CHECK(returned.book.putBack(returned.id) == Refusal::OtherProject && returned.get().canPutBack());
    returned.host.project = 1;
    CHECK(returned.book.putBack(returned.id) == Refusal::None);
    run(returned.book, returned.host);
    CHECK(returned.get().state == State::PutBack && last[0]->putBack == 1);

    Rig back;  // in the middle of a put back
    auto pair = scripts({ "c", "d" });
    pair[1]->limits.settleMs = 100;
    back.propose(pair);
    back.apply();
    back.book.putBack(back.id);
    back.host.project = 2;
    back.log.clear();
    CHECK(!back.book.pump() && back.log.empty() && pair[0]->putBack == 0);
    r = back.get();
    CHECK(r.state == State::PutBack && r.steps[1].back.result == Result::NotConfirmed);
    CHECK(r.steps[0].inPlace());
}

void shutdownInTheMiddle()
{
    Rig rig;
    auto all = scripts({ "a", "b" });
    all[0]->turns = 3;
    rig.propose(all);
    rig.book.apply(rig.id);
    rig.log.clear();
    rig.book.shutdown();
    CHECK(!rig.book.pump() && rig.log.empty());
    const Receipt r = rig.get();
    CHECK(r.state == State::Stopped && r.refusal == Refusal::ShutDown);
    CHECK(r.steps[0].apply.result == Result::Unknown && all[1]->written == 0);
    CHECK(rig.book.putBack(rig.id) == Refusal::ShutDown);

    Rig checking;  // from inside the check right before a write
    auto three = scripts({ "a", "b" });
    three[0]->duringWrite = [&] { three[1]->duringCheck = [&] { checking.book.shutdown(); }; };
    checking.propose(three);
    checking.apply();
    CHECK(three[1]->written == 0 && checking.get().state == State::Stopped);
}

// The mod is unloaded from inside a call into a step: nothing more is asked, and what the call answers is not believed
// over what shutdown() noted.
void shutdownFromInsideACall()
{
    struct Case { const char* call; Result noted; };
    const Case cases[] = { { "write", Result::Unknown },      { "resume", Result::Unknown }, { "read", Result::NotConfirmed },
                           { "checkBack", Result::None },     { "back", Result::Unknown },
                           { "readBack", Result::NotConfirmed } };
    for (const Case& c : cases) {
        const std::string call = c.call;
        const bool putting = call == "checkBack" || call == "back" || call == "readBack";
        Rig rig;
        auto all = scripts({ "a", "b" });
        const size_t at = putting ? 1 : 0;  // the first step of that direction
        Script& hit = *all[at];
        if (call == "resume") hit.turns = 1;
        if (call == "write" || call == "resume") hit.writes = { Progress::Status::Nothing, {} };
        if (call == "back") hit.writesBack = { Progress::Status::Nothing, {} };
        rig.propose(all);
        if (putting) rig.apply();
        hit.inside = [&](const std::string& now) {
            if (now == call) rig.book.shutdown();
        };
        if (putting) rig.putBack();
        else rig.apply();

        const Receipt r = rig.get();
        const Attempt& attempt = putting ? r.steps[at].back : r.steps[at].apply;
        CHECK(rig.log.ends_with(call + ':' + hit.name + ' '));
        CHECK(!attempt.running && attempt.result == c.noted && attempt.refusal == Refusal::None);
        if (putting) CHECK(r.state == State::PutBack);
        else CHECK(r.state == State::Stopped && r.refusal == Refusal::ShutDown && all[1]->written == 0);
    }
}

// A check that lets the message loop run can deliver the same click again.
void secondClickFromInsideACheck()
{
    Rig rig;
    auto one = scripts({ "a" });
    rig.propose(one);
    Refusal nested = Refusal::Busy;
    one[0]->duringCheck = [&] {
        one[0]->duringCheck = nullptr;
        nested = rig.book.apply(rig.id);
    };
    CHECK(rig.apply() == Refusal::NotOpen);
    CHECK(nested == Refusal::None && one[0]->written == 1 && rig.get().state == State::Done);

    Rig unloading;
    auto two = scripts({ "a" });
    unloading.propose(two);
    two[0]->duringCheck = [&] { unloading.book.shutdown(); };
    CHECK(unloading.apply() == Refusal::ShutDown);
    CHECK(two[0]->written == 0 && unloading.get().state == State::Refused);
}

void pumpFromInsideAStep()
{
    Rig rig;
    auto all = scripts({ "a", "b" });
    all[0]->duringWrite = [&] { rig.book.pump(); };
    rig.propose(all);
    rig.apply();
    CHECK(rig.log == "check:a check:b check:a write:a read:a check:b write:b read:b ");
}

}  // namespace

void taskTests()
{
    runsInOrder();
    nothingChangesAfterShown();
    allCheckedBeforeTheFirstWrite();
    checkedAgainRightBeforeItsWrite();
    laterSteps();
    firstFailureStopsTheTask();
    noRetryAndNoRepair();
    severalTurns();
    waitsForHim();
    readBackComesLater();
    timeLimit();
    oneTaskAtATime();
    projectSwitch();
    shutdownInTheMiddle();
    shutdownFromInsideACall();
    secondClickFromInsideACheck();
    pumpFromInsideAStep();
}

}  // namespace cunductor::edit::test
