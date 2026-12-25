// Rounds and the permission by themselves: when a round begins and ends, who may change something, and that only he can allow it.
#include "../src/rounds.h"

#include <set>

#include "check.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using P = Permission::State;

struct Bench {
    std::string log;
    Rounds r{ [this](const std::string& s) { log += s + '\n'; } };
    int64_t now = 5000;
    std::set<uint32_t> gone, busy;
    Client a{ 1, "Studio" }, b{ 2, "Other" };

    // A change as the desk makes it. 0 = refused.
    uint64_t change(const Client& c, const std::string& title = "Softer", uint64_t project = 1)
    {
        if (!r.mayChange(c.process)) return r.ask(c, title, now), 0;
        return r.join(c, project, title, now, now).id;
    }
    void pass(int64_t ms)
    {
        for (const int64_t end = now + ms; now < end;) {
            now += std::min<int64_t>(1000, end - now);
            r.tick(now, [this](uint32_t p) { return !gone.contains(p); }, [this](uint32_t p) { return busy.contains(p); });
        }
    }
    bool open(uint64_t id) const { return r.find(id) && r.find(id)->open; }
};

void goAhead()
{
    Bench x;
    x.r.setMode(Mode::GoAhead);
    const uint64_t one = x.change(x.a, "First");
    CHECK(one && x.change(x.a, "Second") == one && x.r.find(one)->title == "First");       // however many calls
    const uint64_t other = x.change(x.b);                                                   // another conversation has its own
    CHECK(other && other != one && x.change(x.a) == one);
    CHECK(x.r.finish(x.a, "Done it.", "Both")->id == one && !x.open(one) && x.open(other) && x.r.find(one)->title == "Both" && x.r.find(one)->summary == "Done it.");
    const uint64_t next = x.change(x.a);
    CHECK(next && next != one);
    CHECK(x.r.finish(x.a, "Again.", {})->id == next && x.r.find(next)->title == "Softer");
    CHECK(!x.r.finish(x.a, "And again.", {}) && x.r.find(next)->summary == "Again.");       // nothing was changed since
    CHECK(x.r.permission().state == P::GoAhead);
}

void readOnly()
{
    Bench x;
    CHECK(x.r.mode() == Mode::ReadOnly && !x.r.mayChange(1) && x.r.permission().state == P::ReadOnly && !x.change(x.a, "Bass"));
    CHECK(x.r.permission().state == P::Asked && x.r.permission().who == "Studio" && x.r.permission().what == "Bass" && x.r.all().empty());
    x.r.allow(x.now);                                                                       // for the one that asked, not for all
    CHECK(x.r.mayChange(1) && !x.r.mayChange(2) && x.r.permission().state == P::Allowed && x.r.permission().who == "Studio");
    const uint64_t one = x.change(x.a);
    CHECK(one && x.change(x.a) == one && !x.change(x.b));
    x.r.finish(x.a, "s", {});
    CHECK(!x.r.mayChange(1) && !x.change(x.a) && !x.open(one));                             // the next round is asked for again

    Bench first;                                                                            // pressed before anybody has asked
    first.r.allow(first.now);
    CHECK(first.r.mayChange(1) && first.r.mayChange(2) && first.r.permission().who.empty());
    CHECK(first.change(first.b) && !first.r.mayChange(1) && first.r.mayChange(2) && first.r.permission().who == "Other");

    Bench nothing;                                                                          // allowed, and it had nothing to change after all
    nothing.change(nothing.a);
    nothing.r.allow(nothing.now);
    CHECK(!nothing.r.finish(nothing.a, "s", {}) && !nothing.r.mayChange(1) && nothing.r.permission().state == P::ReadOnly);
    nothing.r.allow(nothing.now);
    nothing.change(nothing.a);
    nothing.r.finish(nothing.b, "not mine", {});                                            // another one cannot end it
    CHECK(nothing.r.mayChange(1));
}

void takenBack()
{
    Bench x;
    x.r.allow(x.now);
    const uint64_t one = x.change(x.a);
    x.r.takeBack();
    CHECK(!x.open(one) && !x.r.mayChange(1) && !x.change(x.a));
    CHECK(x.r.finish(x.a, "He stopped me.", {})->id == one);                                // it can still say what it was
    x.r.allow(x.now);
    const uint64_t two = x.change(x.a);
    x.r.setMode(Mode::GoAhead);
    CHECK(x.change(x.a) == two && x.change(x.b));
    x.r.setMode(Mode::ReadOnly);
    CHECK(!x.open(two) && !x.r.mayChange(1) && !x.r.mayChange(2));
}

// The panel may come up for a request once, and again for another message of his.
void news()
{
    Bench x;
    CHECK(x.r.ask(x.a, "Bass", x.now) && !x.r.ask(x.a, "Bass", x.now + 30'000) && !x.r.ask(x.a, "Bass, once more", x.now + 60'000));
    CHECK(x.r.ask(x.b, "Keys", x.now + 61'000));
    CHECK(x.r.ask(x.b, "Keys", x.now + 61'000 + kAsksAgainMs));
    x.r.allow(x.now);
    CHECK(x.change(x.b));
    x.r.finish(x.b, "s", {});
    CHECK(x.r.ask(x.b, "More", x.now + 1000));
}

void nobodyEndsIt()
{
    Bench x;
    x.r.setMode(Mode::GoAhead);
    const uint64_t silent = x.change(x.a);
    x.pass(kSilenceMs - 1000);
    CHECK(x.open(silent));
    x.r.heard(1, x.now);                                                                    // any call counts, reading too
    x.pass(kSilenceMs - 1000);
    CHECK(x.open(silent));
    x.pass(1000);
    CHECK(!x.open(silent) && x.r.find(silent)->summary.empty());
    CHECK(x.r.finish(x.a, "Late.", {})->id == silent && x.r.find(silent)->summary == "Late.");

    const uint64_t slow = x.change(x.a);                                                    // a long render
    x.busy = { 1 };
    x.pass(3 * kSilenceMs);
    CHECK(x.open(slow));
    x.busy.clear();
    x.gone = { 1 };
    x.pass(1000);
    CHECK(!x.open(slow));

    const uint64_t left = x.change(x.b);
    x.r.projectChanged(0);                                                                  // between two
    CHECK(x.open(left));
    x.r.projectChanged(1);
    CHECK(x.open(left));
    x.r.projectChanged(2);
    CHECK(!x.open(left));
}

// He presses it and then writes his message: that may take a while.
void unusedPermission()
{
    Bench x;
    x.r.allow(x.now);
    x.pass(kFirstChangeMs - 1000);
    CHECK(x.r.mayChange(1));
    x.pass(1000);
    CHECK(!x.r.mayChange(1) && x.r.permission().state == P::ReadOnly);

    x.change(x.a);
    x.r.allow(x.now);
    x.pass(kSilenceMs + 1000);                                                              // asked, allowed, and he is still to tell it
    CHECK(x.r.mayChange(1));
    x.gone = { 1 };
    x.pass(1000);
    CHECK(!x.r.mayChange(1));
    x.gone.clear();

    x.r.allow(x.now);
    CHECK(x.change(x.a));
    x.pass(kFirstChangeMs / 10);
    CHECK(x.r.mayChange(1));
    x.pass(kSilenceMs);                                                                     // used, and then silent: over with its round
    CHECK(!x.r.mayChange(1));

    x.change(x.b, "Bass");
    x.r.projectChanged(2);
    CHECK(x.r.permission().state == P::ReadOnly);
    x.r.allow(x.now);
    x.r.projectChanged(3);
    CHECK(!x.r.mayChange(1));
    x.change(x.b, "Bass");
    x.pass(kFirstChangeMs);
    CHECK(x.r.permission().state == P::ReadOnly);
}

} // namespace

void roundsTests()
{
    goAhead();
    readOnly();
    takenBack();
    news();
    nobodyEndsIt();
    unusedPermission();
}
