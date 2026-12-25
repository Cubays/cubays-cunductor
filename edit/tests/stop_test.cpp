// The client takes its task back.
#include "check.h"
#include "script_step.h"

namespace cunductor::edit::test {
namespace {

bool withdrawn(const Receipt& r, State state) { return r.state == state && r.refusal == Refusal::Withdrawn && !r.failedStep; }

void whileItWaits()
{
    Rig rig;
    const auto all = scripts({ "a" });
    rig.propose(all);
    CHECK(rig.book.stop(rig.id) == Refusal::None && withdrawn(rig.get(), State::Refused));
    CHECK(rig.book.stop(rig.id) == Refusal::NotOpen && rig.apply() == Refusal::NotOpen);
    CHECK(all[0]->written == 0 && !rig.get().canPutBack());
    CHECK(rig.book.stop("nothing") == Refusal::UnknownId);
    CHECK(rig.propose(scripts({ "b" })).refusal == Refusal::None);  // the place is free again
}

void betweenHisClickAndTheFirstWrite()
{
    Rig rig;  // in the checks of all steps
    auto all = scripts({ "a", "b" });
    rig.propose(all);
    all[1]->duringCheck = [&] { rig.book.stop(rig.id); };
    CHECK(rig.apply() == Refusal::NotOpen);
    CHECK(all[0]->written == 0 && withdrawn(rig.get(), State::Refused));

    Rig last;  // in the check right before the write
    auto one = scripts({ "a" });
    last.propose(one);
    int checks = 0;
    one[0]->duringCheck = [&] {
        if (++checks == 2) last.book.stop(last.id);
    };
    last.apply();
    CHECK(checks == 2 && one[0]->written == 0 && withdrawn(last.get(), State::Refused) && !last.book.busy());
}

void fromInsideAWrite()
{
    Rig rig;
    auto all = scripts({ "a", "b", "c" });
    all[1]->duringWrite = [&] {
        CHECK(rig.book.stop(rig.id) == Refusal::None);
        CHECK(rig.book.stop(rig.id) == Refusal::None);  // twice is once
    };
    rig.propose(all);
    rig.apply();
    CHECK(rig.log == "check:a check:b check:c check:a write:a read:a check:b write:b read:b ");
    const Receipt r = rig.get();
    CHECK(withdrawn(r, State::Stopped) && r.steps[1].apply.result == Result::Applied);
    CHECK(r.steps[2].apply.result == Result::None && r.canPutBack());

    rig.log.clear();
    CHECK(rig.putBack() == Refusal::None);
    CHECK(rig.log == "checkBack:b back:b readBack:b checkBack:a back:a readBack:a ");
    CHECK(rig.get().state == State::PutBack && !rig.get().canPutBack());
}

void aStepThatTakesLong()
{
    Rig rig;
    auto all = scripts({ "load", "next" });
    all[0]->turns = 5;
    all[0]->limits.settleMs = 400;
    rig.propose(all);
    CHECK(rig.book.apply(rig.id) == Refusal::None);
    rig.book.pump();
    CHECK(rig.book.stop(rig.id) == Refusal::None && rig.book.busy());  // not cut off
    run(rig.book, rig.host);
    CHECK(all[0]->resumed == 5 && all[1]->written == 0);
    CHECK(withdrawn(rig.get(), State::Stopped) && rig.get().steps[0].apply.result == Result::Applied);

    Rig never;  // one that never ends is waited for up to its own limit
    auto two = scripts({ "load", "next" });
    two[0]->turns = -1;
    never.propose(two);
    never.book.apply(never.id);
    never.book.stop(never.id);
    run(never.book, never.host);
    CHECK(never.get().state == State::Stopped && never.get().refusal == Refusal::NotDone);
    CHECK(never.get().steps[0].apply.result == Result::Unknown && two[1]->written == 0);
}

void beforeTheReadBack()
{
    Rig rig;
    auto all = scripts({ "a", "b" });
    all[0]->limits.settleMs = 400;
    rig.propose(all);
    rig.book.apply(rig.id);
    CHECK(rig.log.find("read:a") == std::string::npos);
    rig.book.stop(rig.id);
    run(rig.book, rig.host);
    CHECK(rig.log.find("read:a") != std::string::npos && all[1]->written == 0 && withdrawn(rig.get(), State::Stopped));

    Rig last;  // nothing was left to start: the task is done, and says so
    auto one = scripts({ "a" });
    one[0]->limits.settleMs = 400;
    last.propose(one);
    last.book.apply(last.id);
    last.book.stop(last.id);
    run(last.book, last.host);
    CHECK(last.get().state == State::Done && last.get().refusal == Refusal::None);
    CHECK(last.book.stop(last.id) == Refusal::NotOpen);
}

void whileItIsPutBack()
{
    Rig rig;
    auto all = scripts({ "a", "b" });
    rig.propose(all);
    rig.apply();
    for (auto& s : all) s->limits.settleMs = 0;
    all[1]->inside = [&](const std::string& call) {
        if (call == "back") CHECK(rig.book.stop(rig.id) == Refusal::NotOpen);
    };
    rig.putBack();
    CHECK(rig.get().state == State::PutBack && all[0]->putBack == 1);
}

// The mod is about to go: the step on its way ends, no other one starts, forwards and back.
void windUp()
{
    for (const bool back : { false, true }) {
        Rig rig;
        auto all = scripts({ "a", "b" });
        for (auto& s : all) s->limits.settleMs = 400;
        CHECK(!rig.book.windUp());
        rig.propose(all);
        if (back) rig.apply();
        rig.log.clear();
        CHECK((back ? rig.book.putBack(rig.id) : rig.book.apply(rig.id)) == Refusal::None && !rig.book.onlyReads());
        CHECK(rig.book.windUp() && rig.book.onlyReads());
        run(rig.book, rig.host);
        const Receipt r = rig.get();
        if (back) CHECK(rig.log == "checkBack:b back:b readBack:b " && r.state == State::PutBack && r.canPutBack());
        else CHECK(rig.log == "check:a check:b check:a write:a read:a " && r.state == State::Stopped);
    }
    Rig loads;  // a step that takes turns is not cut off
    auto one = scripts({ "load" });
    one[0]->turns = 2;
    loads.propose(one);
    loads.book.apply(loads.id);
    CHECK(loads.book.windUp() && !loads.book.onlyReads());
}

}  // namespace

void stopTests()
{
    windUp();
    whileItWaits();
    betweenHisClickAndTheFirstWrite();
    fromInsideAWrite();
    aStepThatTakesLong();
    beforeTheReadBack();
    whileItIsPutBack();
}

}  // namespace cunductor::edit::test
