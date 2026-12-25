// The parameter step put back, and what ends with the book.
#include "check.h"
#include "param_bench.h"

namespace cunductor::edit::test {
namespace {

void putBack()
{
    Bench b;
    CHECK(b.book.putBack(b.id) == Refusal::NotApplied);
    b.book.apply(b.id);
    CHECK(b.book.putBack(b.id) == Refusal::NotApplied);  // read back first
    b.read();
    b.host.selectedTrack = 11;  // he has moved on; it still goes back where it was written
    b.host.calls.clear();
    b.host.wall += 100;
    CHECK(b.book.putBack(b.id) == Refusal::None);
    CHECK(b.host.calls == "reset begin perform end ");
    CHECK(b.host.value == 0.25);
    CHECK(b.get().state == State::PuttingBack && b.get().putBackMs == b.host.wall);
    CHECK(b.book.putBack(b.id) == Refusal::NotApplied);
    b.read();
    CHECK(b.get().state == State::PutBack && b.back().result == Result::Applied);
    CHECK(b.back().reached->text == "2.5 dB" && b.applied().result == Result::Applied);
    CHECK(b.book.putBack(b.id) == Refusal::NotApplied);  // once
    CHECK(b.host.writes == 2);

    Bench foreign;  // he turned the knob after us: his value stays
    foreign.applyAndRead();
    foreign.host.value = 0.6;
    CHECK(foreign.putBack() == Refusal::ValueChanged);
    CHECK(foreign.host.writes == 1 && foreign.host.value == 0.6);
    CHECK(foreign.get().state == State::PutBack && foreign.get().canPutBack());  // it ran, and nothing went back
    foreign.host.value = 0.75;
    CHECK(foreign.putBack() == Refusal::None);
    CHECK(foreign.host.value == 0.25);

    struct Case { void (*change)(FakeHost&); Refusal expected; };
    const Case cases[] = {
        { [](FakeHost& h) { h.writeAutomation = true; }, Refusal::WriteAutomation },
        { [](FakeHost& h) { h.modulated = true; }, Refusal::Modulated },
        { [](FakeHost& h) { h.plugin = 101; }, Refusal::PluginReplaced },
        { [](FakeHost& h) { h.project = 2; }, Refusal::OtherProject },
        { [](FakeHost& h) { h.generation = 2; }, Refusal::ParameterChanged },
        { [](FakeHost& h) { h.readable = false; }, Refusal::Unreadable },
    };
    for (const Case& c : cases) {
        Bench x;
        x.applyAndRead();
        c.change(x.host);
        CHECK(x.putBack() == c.expected);
        CHECK(x.host.writes == 1 && x.get().state == (c.expected == Refusal::OtherProject ? State::Done : State::PutBack));
    }

    Bench step;  // "ours" is what the plug-in made of the write
    step.host.stored = [](double v) { return v > 0.5 ? 0.7 : v; };
    step.applyAndRead();
    CHECK(step.putBack() == Refusal::None);
    CHECK(step.host.value == 0.25);

    Bench mode;  // our write itself changes the parameter metadata
    mode.host.duringPerform = [&] { mode.host.generation = 2; };
    mode.applyAndRead();
    mode.host.duringPerform = nullptr;
    CHECK(mode.putBack() == Refusal::None);
    mode.read();
    CHECK(mode.back().result == Result::Applied);

    Bench blind;  // not confirmed, later readable and holding what we wrote
    blind.book.apply(blind.id);
    blind.host.readable = false;
    blind.read();
    blind.host.readable = true;
    CHECK(blind.putBack() == Refusal::None);

    Bench stuck;  // the put back does not take
    stuck.applyAndRead();
    stuck.host.stored = [](double) { return 0.75; };
    stuck.book.putBack(stuck.id);
    stuck.read();
    CHECK(stuck.get().state == State::PutBack && stuck.back().result == Result::NotConfirmed);
}

// What he sets between the write and its read back is his, not what we left.
void hisValueWhileItSettles()
{
    Bench turned;
    turned.book.apply(turned.id);
    turned.host.value = 0.6;
    turned.read();
    CHECK(turned.applied().result == Result::DifferentValue && turned.applied().reached->text == "6.0 dB");
    CHECK(turned.putBack() == Refusal::ValueChanged && turned.host.value == 0.6 && turned.host.writes == 1);
    turned.host.value = 0.75;  // he takes it back himself
    CHECK(turned.putBack() == Refusal::None && turned.host.value == 0.25);

    Bench both;  // the plug-in rounds at once, then he turns it
    both.host.stored = [](double v) { return v > 0.5 ? 0.7 : v; };
    both.book.apply(both.id);
    both.host.value = 0.6;
    both.read();
    CHECK(both.putBack() == Refusal::ValueChanged && both.host.value == 0.6);
    both.host.value = 0.7;
    CHECK(both.putBack() == Refusal::None && both.host.value == 0.25);

    Bench later;  // the plug-in rounds in its own time: Cubase still holds what we sent, so nobody else set it
    later.book.apply(later.id);
    later.host.value = 0.7;
    later.host.curve = 0.75;
    later.read();
    CHECK(later.applied().result == Result::DifferentValue);
    CHECK(later.putBack() == Refusal::None && later.host.value == 0.25);
}

// The old value is back already: put back has nothing to do and says so.
void alreadyBack()
{
    for (void (*change)(FakeHost&) : { +[](FakeHost&) {}, +[](FakeHost& h) { h.writeAutomation = true; }, +[](FakeHost& h) { h.modulated = true; } }) {
        Bench b;
        b.applyAndRead();
        b.host.value = 0.25;
        change(b.host);
        CHECK(b.putBack() == Refusal::None && b.back().result == Result::NothingThere && b.host.writes == 1);
        CHECK(b.get().state == State::PutBack && !b.get().canPutBack());
    }
    for (void (*change)(FakeHost&) : { +[](FakeHost& h) { h.plugin = 101; }, +[](FakeHost& h) { h.generation = 2; }, +[](FakeHost& h) { h.readable = false; } }) {
        Bench b;  // the same number, but nobody can say of what
        b.applyAndRead();
        b.host.value = 0.25;
        change(b.host);
        CHECK(b.putBack() != Refusal::None && b.get().canPutBack());
    }
}

void putBackBesideATask()
{
    Bench b;
    b.applyAndRead();
    const std::string next = propose(b.book, b.host, 0.9).id;
    CHECK(b.book.putBack(b.id) == Refusal::None);
    CHECK(b.book.apply(next) == Refusal::Busy);  // one at a time; the open task stays
    CHECK(b.book.receipt(next)->state == State::Open);
    CHECK(propose(b.book, b.host, 0.9).refusal == Refusal::Busy);
    b.read();
    CHECK(b.book.apply(next) == Refusal::ValueChanged);

    Bench w;
    w.applyAndRead();
    const std::string other = propose(w.book, w.host, 0.9).id;
    w.book.apply(other);
    CHECK(w.book.putBack(w.id) == Refusal::Busy);
}

void shutdown()
{
    Bench b;
    b.book.apply(b.id);
    const int observed = b.host.observed;
    b.book.shutdown();
    b.book.shutdown();
    CHECK(b.host.observed == observed && b.host.writes == 1);
    CHECK(b.get().state == State::Stopped && b.applied().result == Result::NotConfirmed && !b.applied().reached);
    CHECK(b.get().refusal == Refusal::ShutDown);
    CHECK(!b.book.pump());
    CHECK(b.host.observed == observed);
    CHECK(b.book.apply(b.id) == Refusal::ShutDown);
    CHECK(b.book.putBack(b.id) == Refusal::ShutDown);
    CHECK(propose(b.book, b.host).refusal == Refusal::ShutDown);

    Bench open;
    open.book.shutdown();
    CHECK(open.get().state == State::Refused && open.get().refusal == Refusal::ShutDown);
    CHECK(open.book.apply(open.id) == Refusal::ShutDown);
    CHECK(open.host.writes == 0);

    Bench back;
    back.applyAndRead();
    back.book.putBack(back.id);
    back.book.shutdown();
    CHECK(back.get().state == State::PutBack && back.back().result == Result::NotConfirmed);
    CHECK(back.applied().result == Result::Applied);
}

void boundedReceipts()
{
    FakeHost host;
    TaskBook book{ host, { 3 } };
    std::string ids[5];
    for (std::string& id : ids) {
        id = propose(book, host).id;
        book.stop(id);
    }
    CHECK(!book.receipt(ids[0]) && !book.receipt(ids[1]));
    CHECK(book.receipt(ids[2]) && book.receipt(ids[3]) && book.receipt(ids[4]));
    CHECK(book.apply(ids[0]) == Refusal::UnknownId);
    CHECK(book.putBack(ids[0]) == Refusal::UnknownId);
}

}  // namespace

void paramBackTests()
{
    putBack();
    hisValueWhileItSettles();
    alreadyBack();
    putBackBesideATask();
    shutdown();
    boundedReceipts();
}

}  // namespace cunductor::edit::test
