// The desk: stops, reloads and keys that come at a bad moment.
#include "desk_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

// Any number of stops for keys that never came does not push out the task that runs.
void manyKeys()
{
    World w;
    w.propose("a", { 0, 1 });
    const auto flood = [&](const std::string& with) {
        for (int i = 0; i < 300; ++i) w.desk->stop({}, with + std::to_string(i));
    };
    flood("x");
    w.click();
    CHECK(w.state("a") == "done " && w.windowState() == TaskState::Done && w.values[1] == 0.7);
    CHECK(w.press("Put back"));
    flood("y");
    w.run();
    CHECK(w.windowState() == TaskState::PutBack && w.values[1] == 0.2 && w.state("a") == "put_back ");
    CHECK(w.state("y299") == "not_taken taken_back" && !w.desk->status({}, "x0"));     // the oldest of those are gone

    World many;                         // more tasks than the book keeps receipts: the oldest rounds go
    for (int i = 0; i < 210; ++i) {
        CHECK(many.propose("t" + std::to_string(i))["state"].str() == "running");
        many.click();
        many.values[0] = 0.1;
    }
    CHECK(many.state("t0") == "not_taken forgotten" && many.view.rounds.size() == 200 && many.view.rounds.back().id == 11);
}

// The mod goes while it puts back: the step on its way is read, no other begins.
void reloadedWhilePuttingBack()
{
    World w;
    w.propose("a", { 0, 1 });
    w.click();
    CHECK(w.press("Put back") && w.values[1] == 0.2);
    w.desk->shutdown();
    CHECK(w.kept.empty() && w.values[0] == 0.6);
    w.start();
    w.desk->showPanel();
    w.run();
    CHECK(w.values[0] == 0.6 && w.values[1] == 0.2 && w.view.rounds.empty());
}

// A stop was asked for, and the task ended for another reason: that one is told.
void stoppedAndEndedOtherwise()
{
    World w;
    w.propose("a", { 0, 1 });
    w.dials[0]->reads = Result::TakenBack;
    CHECK(w.press("Apply"));
    CHECK((*w.desk->stop({}, "a"))["reason"].str() == "taken_back");       // it is on its way
    w.run();
    CHECK(w.state("a") == "stopped not_done" && w.status("a")["failed_step"].intOr(0) == 1 && w.stepMessage(0) == "Automation controls this parameter.");

    World last;                         // nothing was left to stop
    last.propose("a");
    CHECK(last.press("Apply"));
    last.desk->stop({}, "a");
    last.run();
    CHECK(last.state("a") == "done " && last.message().empty());
    CHECK(last.press("Put back"));      // the late stop does not hold this up
    last.run();
    CHECK(last.state("a") == "put_back " && last.values[0] == 0.1);

    World away;
    away.propose("a", { 0, 1 });
    CHECK(away.press("Apply"));
    away.desk->stop({}, "a");
    away.project = 2;
    away.desk->projectChanged();
    CHECK(away.state("a") == "stopped project_switched");
}

// Stop works while a menu keeps the next step waiting: it needs no write.
void stoppedWhileItWaits()
{
    for (const bool his : { true, false }) {
        World w;
        w.propose("a", { 0, 1 });
        CHECK(w.press("Apply"));
        w.going = say("a menu is open in Cubase");
        for (int i = 0; i < 5; ++i) w.step();
        CHECK(w.state("a") == "running " && w.status("a")["waiting_for"].str() == w.going);
        if (his) CHECK(w.press("Stop"));
        else w.desk->stop({}, "a");
        w.run();
        CHECK(w.state("a") == (his ? "stopped stopped_by_user" : "stopped taken_back") && w.status("a")["waiting_for"].isNull());
        CHECK(w.values[0] == 0.6 && w.values[1] == 0.2 && w.windowState() == TaskState::Stopped);
        CHECK(w.last.steps[0].state == ChangeState::Done && w.message().find("Waiting") == std::string::npos);
    }
}

// The click that closes the menu can be one on Stop: it comes before the first write.
void stoppedWithTheMenu()
{
    World w;
    w.going = say("a menu is open in Cubase");
    w.propose("a");
    for (int i = 0; i < 5; ++i) w.step();
    w.going.clear();
    w.step();
    CHECK(w.values[0] == 0.1 && w.due == 100 && w.message().find("Waiting: a menu") != std::string::npos);
    CHECK(w.press("Stop"));
    w.run();
    CHECK(w.state("a") == "refused stopped_by_user" && w.values[0] == 0.1);
}

} // namespace

void deskEdgeTests()
{
    manyKeys();
    reloadedWhilePuttingBack();
    stoppedAndEndedOtherwise();
    stoppedWhileItWaits();
    stoppedWithTheMenu();
}
