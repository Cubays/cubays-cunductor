// The desk: the way of a task from the call to its end.
#include "desk_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

void wholeChain()
{
    World w;
    Json r = w.propose("a", { 0, 1 });
    CHECK(r["state"].str() == "running" && !r["over"].boolOr(true) && w.values[0] == 0.1);
    CHECK(w.shown.steps[0].title == "Mix, Comp on Vox" && w.shown.steps[0].rows[0].kind == DetailRow::Kind::Dial && w.shown.steps[0].rows[0].label == "Mix");
    CHECK(w.shown.steps[0].effect == Effect::Change && w.shown.steps[0].summary == "10 % to 60 %" && w.shown.steps[0].state == ChangeState::Waiting);

    // The same call again is the same task, however often; with other content the key is refused.
    const Json again = w.propose("a", { 0, 1 });
    CHECK(again["id"].str() == r["id"].str() && again["repeated"].boolOr(false) && again["state"].str() == "running");
    CHECK(w.propose("a", { 0 }, 8)["reason"].str() == "key_used" && w.propose("b")["reason"].str() == "another_task");

    w.click();
    r = w.status("a");
    CHECK(r["state"].str() == "done" && r["over"].boolOr(false) && w.values[0] == 0.6 && w.values[1] == 0.7);
    CHECK(r["steps"].dump().find("\"target\":[\"Vox\",\"Comp\",\"Mix\"],\"old\":\"10 %\",\"wanted\":\"60 %\",\"state\":\"done\",\"now\":\"60 %\"") != std::string::npos);
    CHECK(w.windowState() == TaskState::Done && w.offers("Put back") && w.last.steps[1].state == ChangeState::Done && w.totals() == "2 parameters changed");
    CHECK(w.propose("a", { 0, 1 })["state"].str() == "done" && w.values[0] == 0.6);

    CHECK(r["can_put_back"].boolOr(false) && !w.desk->occupied());
    w.values[1] = 0.9;                  // his own change stays
    CHECK(w.press("Put back"));
    w.run();
    CHECK(w.state("a") == "partly_put_back " && w.values[0] == 0.1 && w.values[1] == 0.9);
    CHECK(w.windowState() == TaskState::PutBackPart && w.last.steps[0].state == ChangeState::PutBack && w.last.steps[1].state == ChangeState::ChangedSince);
    w.values[1] = 0.7;
    CHECK(w.press("Put back"));
    w.run();
    CHECK(w.state("a") == "put_back " && w.windowState() == TaskState::PutBack && !w.offers("Put back"));
    CHECK(w.propose("b")["state"].str() == "running");
}

void stoppedByTheClient()
{
    World w;
    w.propose("a");
    CHECK((*w.desk->stop({}, "a"))["reason"].str() == "taken_back");
    w.going.clear();
    w.run();
    CHECK(w.state("a") == "refused taken_back" && w.values[0] == 0.1 && w.windowState() == TaskState::Refused && w.message() == "Stopped by the AI client. 1 more change not made.");

    CHECK((*w.desk->stop({}, "late"))["reason"].str() == "taken_back");     // the stop came before its call
    CHECK(w.propose("late")["reason"].str() == "taken_back" && !w.desk->occupied());
    CHECK(!w.desk->stop("nothing", {}) && !w.desk->status("nothing", {}));

    w.propose("b", { 0, 1 });
    CHECK(w.press("Apply") && w.press("Stop"));         // the first step is written, its read back is due later
    w.run();
    CHECK(w.state("b") == "stopped stopped_by_user" && w.values[0] == 0.6 && w.values[1] == 0.2);
    CHECK(w.windowState() == TaskState::Stopped && w.message() == "Stopped by you. 1 more change not made." && w.offers("Put back") && w.last.steps.size() == 1);
}

void inTheMiddleOfSomething()
{
    World w;
    w.going = say("a menu is open in Cubase");
    w.propose("a");
    for (int i = 0; i < 20; ++i) w.step();
    CHECK(w.values[0] == 0.1 && w.status("a")["waiting_for"].str() == w.going && w.message() == "Waiting: a menu is open in Cubase.");
    w.going.clear();
    w.run();
    CHECK(w.state("a") == "done " && w.values[0] == 0.6 && w.status("a")["waiting_for"].isNull() && w.status("a")["can_put_back"].boolOr(false));

    w.going = say("a menu is open in Cubase");
    w.propose("b", { 1 });              // taken back while it waits
    w.desk->stop({}, "b");
    w.going.clear();
    w.run();
    CHECK(w.state("b") == "refused taken_back" && w.values[1] == 0.2 && w.windowState() == TaskState::Refused);
}

void wentWrong()
{
    World w;
    w.propose("a", { 0, 1, 2 });
    w.dials[1]->reads = Result::TakenBack;
    w.click();
    const Json r = w.status("a");
    CHECK(r["state"].str() == "stopped" && r["failed_step"].intOr(0) == 2 && r["why"].str() == "Automation controls this parameter.");
    CHECK(r["steps"].dump().find("\"state\":\"taken_by_automation\"") != std::string::npos && w.values[2] == 0.3);
    CHECK(w.heading() == "Stopped at change 2" && w.last.steps.size() == 2 && w.last.steps[1].state == ChangeState::Failed);
    CHECK(w.message() == "Stopped at \"Mix, Comp on Vox\". 1 more change not made.");

    World other;                        // written, and the plug-in shows it differently from what was asked for
    other.propose("a", { 0, 1 });
    other.dials[1]->shows = "1/4";
    other.click();
    CHECK(other.windowState() == TaskState::Done && !other.last.steps[0].reached && other.last.steps[1].reached && other.last.steps[1].reached->text == "1/4" && other.status("a")["steps"].items()[1]["now"].str() == "1/4");

    w.propose("b", { 1, 2 });           // changed between the check and the write
    w.values[2] = 0.4;
    w.click();
    CHECK(w.state("b") == "refused value_changed" && w.windowState() == TaskState::Refused && w.values[2] == 0.4 && w.status("b")["failed_step"].intOr(0) == 2);

    w.propose("c", { 0, 2 });           // the project goes away between two steps
    CHECK(w.press("Apply"));
    w.project = 9;
    w.desk->projectChanged();
    CHECK(w.state("c") == "stopped project_switched" && !w.desk->occupied());
}

// The client is told how its task ended; everything else is gone with the desk.
void reloaded()
{
    World w;
    w.propose("a", { 0, 1 });
    CHECK(w.press("Apply"));
    w.desk->shutdown();                 // finishes and reads the step on its way, begins no other
    CHECK(w.values[0] == 0.6 && w.values[1] == 0.2 && !w.kept.empty());
    CHECK(w.propose("b")["reason"].str() == "stopping");
    w.start();
    w.desk->resume(w.kept);
    w.run();
    CHECK(w.state("a") == "stopped interrupted" && !w.desk->occupied() && w.desk->history()["rounds"].items().empty());
    CHECK(w.status("a")["steps"].items()[0]["state"].str() == "done" && w.status("a")["steps"].items()[1]["state"].str() == "not_started" && !w.status("a")["can_put_back"].boolOr(true));
    CHECK(w.propose("a", { 0, 1 })["reason"].str() == "interrupted");       // the key still means that task
    CHECK(w.propose("b", { 2 })["state"].str() == "running");
    w.click();
    CHECK(w.state("b") == "done " && w.values[2] == 0.8);

    World idle;
    idle.propose("a");
    idle.click();
    idle.desk->shutdown();
    CHECK(idle.kept.empty());
    idle.desk->resume("{nonsense");
}

} // namespace

void deskTests()
{
    wholeChain();
    stoppedByTheClient();
    inTheMiddleOfSomething();
    wentWrong();
    reloaded();
}
