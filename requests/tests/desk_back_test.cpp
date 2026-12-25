// The desk: put back, and what he and the client are told of it.
#include "desk_world.h"

using namespace cunductor;
using namespace cunductor::requests;
using edit::Refusal;

namespace {

// After any end of a put back the next task is taken.
void endsWell(World& w, int line)
{
    const std::string next = w.propose("next", { 2 })["state"].str();
    if (++checks; next != "running") ++failures, printf("FAILED line %d: the next task is %s\n", line, next.c_str());
}

void nothingGoesBack()
{
    {
        World w;                        // one step, and he has turned the knob since
        w.propose("a");
        w.click();
        w.values[0] = 0.9;
        CHECK(w.press("Put back"));
        w.run();
        CHECK(w.values[0] == 0.9 && w.windowState() == TaskState::PutBackPart && w.heading() == "Not put back" && w.offers("Put back"));
        w.values[0] = 0.6;              // his click on the same button again, and now it can
        CHECK(w.press("Put back"));
        w.run();
        CHECK(w.values[0] == 0.1 && w.windowState() == TaskState::PutBack);
        endsWell(w, __LINE__);
    }
    for (const Refusal why : { Refusal::WriteAutomation, Refusal::Modulated, Refusal::PluginReplaced, Refusal::StepRefused }) {
        World w;                        // the done part of a stopped task
        w.propose("a", { 0, 1 });
        w.dials[1]->reads = Result::TakenBack;
        w.click();
        for (Dial* d : w.dials) d->backRefused = why;
        CHECK(w.press("Put back"));
        w.run();
        CHECK(w.values[0] == 0.6 && w.windowState() == TaskState::PutBackPart);
        endsWell(w, __LINE__);
    }
}

// What a step is called when it did not go back, for the client and in the window.
void whatIsLeft()
{
    struct Case { Refusal refused; Result read; const char* name; ChangeState state; const char* why; const char* shown = nullptr; };
    const Case cases[] = {
        { Refusal::WriteAutomation, Result::Applied, "kept", ChangeState::Kept, "Automation Write is on." },
        { Refusal::Modulated, Result::Applied, "kept", ChangeState::Kept, "The parameter is modulated." },
        { Refusal::None, Result::NotConfirmed, "kept", ChangeState::Kept, "It did not go back." },
        { Refusal::ValueChanged, Result::Applied, "changed_since", ChangeState::ChangedSince, "The value has changed in the meantime." },
        { Refusal::None, Result::DifferentValue, "changed_since", ChangeState::ChangedSince, "It did not go back to the old value: there is another one now.", "Another value is there now." },
        { Refusal::PluginReplaced, Result::Applied, "unknown", ChangeState::Unknown, "The plug-in was removed, moved or replaced." },
        { Refusal::Unreadable, Result::Applied, "unknown", ChangeState::Unknown, "The value cannot be read." },
        { Refusal::None, Result::Unknown, "unknown", ChangeState::Unknown, "It could not be read whether it went back. Please look yourself.", "Could not be read. Please check it in Cubase." },
    };
    for (const Case& c : cases) {
        World w;
        w.propose("a");
        w.click();
        w.dials[0]->backRefused = c.refused;
        w.dials[0]->readsBack = c.read;
        CHECK(w.press("Put back"));
        w.run();
        const Json step = w.status("a")["steps"].items()[0];
        CHECK(w.state("a") == "not_put_back " && step["state"].str() == c.name && step["why"].str() == c.why);
        CHECK(w.last.steps[0].state == c.state && w.stepMessage(0) == (c.shown ? c.shown : c.why) && w.heading() == "Not put back");
    }
    World undone;                       // he has undone it in Cubase already
    undone.propose("a");
    undone.click();
    undone.values[0] = 0.1;
    CHECK(undone.press("Put back"));
    undone.run();
    CHECK(undone.state("a") == "put_back " && undone.heading() == "Put back");
}

void putBackCutOff()
{
    World w;                            // the project is switched while it waits for its turn
    w.propose("a");
    w.click();
    w.going = say("a menu is open in Cubase");
    CHECK(w.press("Put back"));
    w.project = 2;
    w.desk->projectChanged();
    w.going.clear();
    w.run();
    w.switchTo(1, "Song");
    CHECK(w.values[0] == 0.6 && w.windowState() == TaskState::Done && w.offers("Put back"));       // it has not begun
    endsWell(w, __LINE__);

    World b;                            // ... and while a step settles
    b.propose("a", { 0, 1 });
    b.click();
    CHECK(b.press("Put back") && b.values[1] == 0.2 && b.values[0] == 0.6);
    b.project = 2;
    b.desk->projectChanged();
    b.run();
    b.switchTo(1, "Song");
    CHECK(b.values[0] == 0.6 && b.windowState() == TaskState::PutBackPart);
    endsWell(b, __LINE__);
}

// All tasks of a round with one click, the last one first: it can be built on those before it.
void theWholeRound()
{
    World w;
    w.desk->showPanel();
    for (const char* key : { "a", "b" }) {                  // the same dial twice
        w.desk->propose(w.dialsAsk(key));
        w.run();
    }
    w.desk->propose(w.dialsAsk("c", { 1 }));
    w.run();
    w.desk->done(kStudio, "s", {});
    CHECK(w.values[0] == 1.1 && w.values[1] == 0.7 && w.view.rounds.size() == 1);
    w.desk->open(1);
    CHECK(w.view.opened->changes.size() == 3 && w.view.opened->backWorks && w.view.opened->newer == 0);
    w.desk->putBack(1);
    CHECK(w.view.opened->line.state == "Putting back" && !w.view.opened->backWorks && w.view.permission.working && w.view.permission.what == "Putting back: Softer");
    CHECK(w.desk->propose(w.dialsAsk("d", { 2 }))["why"].str() == "The user is putting a round back.");
    w.run();
    CHECK(w.values[0] == 0.1 && w.values[1] == 0.2 && w.view.rounds[0].state == "Put back" && !w.view.opened->offersBack && w.view.opened->message.empty());

    World part;                         // one of them stays: which, and how many went
    part.desk->showPanel();
    part.desk->propose(part.dialsAsk("a", { 0, 1 }));
    part.run();
    part.desk->propose(part.dialsAsk("b", { 2 }));
    part.run();
    part.desk->done(kStudio, "s", {});
    part.values[2] = 0.9;
    part.desk->open(1);
    part.desk->putBack(1);
    part.run();
    CHECK(part.view.rounds[0].state == "Put back in part" && part.view.opened->message == "2 of 3 changes put back. Still there: Mix, Comp on Vox." && part.view.opened->offersBack);

    World stop;                         // Stop between two of them
    stop.desk->showPanel();
    for (const char* key : { "a", "b" }) {
        stop.desk->propose(stop.dialsAsk(key, { key[0] == 'a' ? 0u : 1u }));
        stop.run();
    }
    stop.desk->done(kStudio, "s", {});
    stop.desk->putBack(1);
    stop.desk->stopped();
    stop.run();
    CHECK(stop.values[1] == 0.2 && stop.values[0] == 0.6 && stop.view.rounds[0].state == "Put back in part");
}

} // namespace

void deskBackTests()
{
    theWholeRound();
    nothingGoesBack();
    whatIsLeft();
    putBackCutOff();
}
