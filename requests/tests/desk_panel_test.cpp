// What the panel is told: the rounds of the open project as they stand now, and what goes on.
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

// He sees what begins before Cubase may stand still with it; and nothing waits for a panel that is not painted.
void paintedFirst()
{
    World w;
    w.desk->showPanel();
    w.drawnNow = false;
    w.desk->propose(w.dialsAsk("a"));
    for (int i = 0; i < 5; ++i) w.step();
    CHECK(w.values[0] == 0.1 && w.state("a") == "running " && w.view.permission.working && w.now < 1300);
    w.drawnNow = true;
    w.step();
    CHECK(w.values[0] == 0.6);
    w.run();
    w.drawnNow = false;
    w.desk->propose(w.dialsAsk("b", { 1 }));
    w.run();
    CHECK(w.state("b") == "done " && w.values[1] == 0.7);
}

void howFarItIs()
{
    World w;
    w.desk->showPanel();
    w.going = say("a menu is open in Cubase");
    w.desk->propose(w.dialsAsk("a", { 0, 1 }));
    w.going.clear();
    w.step();
    w.step();
    CHECK(w.view.permission.what == "Change 1 of 2: Mix, Comp on Vox");
    w.run();
    w.desk->propose(w.dialsAsk("b", { 2 }));
    CHECK(w.view.permission.what == "Mix, Comp on Vox" && w.view.permission.who == "Studio");
    w.run();
    CHECK(!w.view.permission.working && w.lines() == "Softer: Working | ");
    CHECK(w.desk->done(kStudio, "Softer now.", {})["changes"].intOr(0) == 3);
    w.desk->open(1);
    CHECK(w.view.opened->summary == "Softer now." && w.view.opened->totals == "3 parameters changed" && w.view.opened->line.about.find(", 3 changes, Studio") != std::string::npos);
    w.desk->open(0);
    CHECK(!w.view.opened && w.lines() == "Softer: Done | ");
}

// Said to be done while it still runs: the entry follows the task, and the summary is there.
void doneTooEarly()
{
    World w;
    w.desk->showPanel();
    w.desk->propose(w.dialsAsk("a", { 0, 1 }));
    const Json r = w.desk->done(kStudio, "s", {});
    CHECK(r["running"].boolOr(false) && r["outcome"].str() == "working");
    w.run();
    CHECK(w.values[1] == 0.7 && w.view.rounds[0].state == "Done");
}

void eachProjectItsOwn()
{
    World w;
    w.propose("a");
    w.click();
    w.finish();
    w.switchTo(2);                      // the core closes the panel with it, and it comes back
    CHECK(!w.isUp);
    w.run();
    CHECK(w.isUp && w.view.rounds.empty() && !w.view.opened);
    w.desk->propose(w.dialsAsk("b", { 1 }));
    w.run();
    w.switchTo(1, "Song");              // in the middle of a round: that ends it
    w.run();
    CHECK(w.lines() == "Softer: Done | " && w.view.rounds[0].id == 1);
    w.switchTo(2);
    w.run();
    CHECK(w.lines() == "Softer: Done | " && w.view.rounds[0].id == 2);

    w.isUp = false;                     // closed by him: it stays closed
    w.switchTo(1, "Song");
    w.run();
    CHECK(!w.isUp);

    World slow;                         // the new project's window is not up yet
    slow.desk->showPanel();
    slow.stubborn = 5;
    slow.switchTo(2);
    slow.run();
    CHECK(slow.isUp);
    slow.stubborn = 1000;
    slow.switchTo(1);
    for (int i = 0; i < 200; ++i) { slow.now += 100; slow.desk->tick(); }
    CHECK(!slow.isUp && slow.stubborn == 950);
    slow.stubborn = 0;
    slow.desk->showPanel();             // his key command
    CHECK(slow.isUp);

    World none;                         // no project: the Hub
    none.project = 0;
    none.desk->showPanel();
    CHECK(!none.isUp);
}

// The older one first: what the newer one has changed stays, and goes back after that one has.
void orderOfPutBacks()
{
    World w;
    w.propose("a", { 0, 1 });
    w.click();
    w.propose("b", { 0 });
    w.click();
    w.finish();
    w.desk->putBack(1);
    w.run();
    CHECK(w.state("a") == "partly_put_back " && w.values[0] == 1.1 && w.values[1] == 0.2 && w.lines() == "Softer: Done | Softer: Put back in part | ");
    w.desk->putBack(2);
    w.run();
    w.desk->putBack(1);
    w.run();
    CHECK(w.values[0] == 0.1 && w.values[1] == 0.2 && w.lines() == "Softer: Put back | Softer: Put back | ");
}

void aTrackAndWhatCameOnIt()
{
    SongWorld s;
    s.run("[{'kind':'track.create','type':'midi','name':'Keys','as':'$k'},{'kind':'part.create','track':'$k','bar':1,'bars':2,'name':'Mine'}]");
    const std::string first = s.key;
    s.run("[{'kind':'part.create','track':'" + s.track("Keys") + "','bar':5,'bars':2,'name':'Later'}]");
    s.cubase.edit("Move", [](host::FakeCubase&) {});    // else the newer round would go with it
    s.w.finish();
    s.w.desk->putBack(1);
    s.w.run();
    CHECK(s.w.state(first) == "partly_put_back " && s.cubase.track("Keys") && s.cubase.track("Keys")->parts.size() == 1);
    s.key = first;
    CHECK(s.stepState(0) == "changed_since" && !s.step(0)["why"].str().empty() && s.stepState(1) == "put_back");
    s.w.desk->putBack(2);
    s.w.run();
    s.w.desk->putBack(1);
    s.w.run();
    CHECK(!s.cubase.track("Keys") && s.w.lines() == "Add a bass: Put back | Add a bass: Put back | ");
}

// The list tells what is there when it is opened, and a round what is there when it is picked.
void undoneByHimMeanwhile()
{
    SongWorld s;
    s.run("[{'kind':'track.create','type':'midi','name':'Keys'}]");
    s.run("[{'kind':'track.create','type':'midi','name':'Bass'}]");
    s.w.finish();
    s.w.desk->open(0);
    CHECK(s.w.lines() == "Add a bass: Done | Add a bass: Done | ");
    s.cubase.edit("his", [](host::FakeCubase& c) { c.tracks.pop_back(); });
    s.w.desk->open(2);
    CHECK(s.w.view.opened->line.state == "Put back" && !s.w.view.opened->offersBack && s.w.view.opened->message == "Undone or deleted in Cubase.");
    s.w.isUp = false;
    s.cubase.edit("his", [](host::FakeCubase& c) { c.tracks.clear(); });
    s.w.desk->showPanel();
    CHECK(s.w.lines() == "Add a bass: Put back | Add a bass: Put back | ");
}

// A later round sets something back: the earlier one was done all the same, until he undoes it himself.
void changedByALaterRound()
{
    SongWorld s;
    const uint64_t bass = s.cubase.addTrack(host::FakeCubase::kMidi, "Bass");
    const auto mute = [&](const char* on) { s.run("[{'kind':'mix.set','track':'" + host::trackId(bass) + "','mute':" + on + "}]"); };
    mute("true");
    mute("false");
    s.w.finish();
    s.later();
    CHECK(s.w.lines() == "Add a bass: Done | Add a bass: Done | ");
    s.w.desk->open(1);
    CHECK(s.w.view.opened->message == "All of it changed since." && !s.w.view.opened->offersBack);
    CHECK(s.w.view.opened->changes[0].state == ChangeState::ChangedSince && (*s.w.desk->history("r1", false))["changes"].items().at(0)["state"].str() == "replaced");
    s.w.desk->putBack(2);
    s.w.run();
    CHECK(s.cubase.channel(bass).mute && s.w.lines() == "Add a bass: Put back | Add a bass: Done | ");
    s.cubase.channel(bass).mute = false;
    s.later();
    CHECK(s.w.lines() == "Add a bass: Not put back | Add a bass: Put back | ");
}

// He takes a round back with Cubase's Undo, and later rounds follow: it stays taken back.
void undoneBeforeALaterRound()
{
    SongWorld s;
    s.run("[{'kind':'track.create','type':'midi','name':'Keys'}]");
    s.w.finish();
    s.cubase.undo();
    s.run("[{'kind':'track.create','type':'midi','name':'Bass'}]");
    s.w.finish();
    s.w.desk->open(0);
    s.later();
    CHECK(s.w.lines() == "Add a bass: Done | Add a bass: Put back | ");
    const Json list = s.w.desk->history();
    CHECK(list["rounds"].items().at(1)["state"].str() == "put_back" && (*s.w.desk->history("r1", false))["changes"].items().at(0)["state"].str() == "put_back");
}

// A later task of the round deletes what an earlier one has made: that is no undo of his.
void madeAndRemovedInOneRound()
{
    SongWorld s;
    s.w.desk->showPanel();
    const auto task = [&](std::string steps) {
        std::replace(steps.begin(), steps.end(), '\'', '"');
        Ask a;
        a.key = "k" + std::to_string(++s.asked);
        a.client = kStudio;
        a.task.title = "Keys";
        a.task.project = host::project();
        TaskDraft draft;
        const Json list = *Json::parse(steps);
        for (const Json& j : list.items()) {
            draft.step = a.task.steps.size();
            a.task.steps.push_back(makeStep(j, draft).step);
        }
        CHECK(s.w.desk->propose(std::move(a))["state"].str() == "running");
        s.w.run();
    };
    task("[{'kind':'track.create','type':'midi','name':'Keys'},{'kind':'track.create','type':'midi','name':'Bass'}]");
    task("[{'kind':'track.delete','track':'" + s.track("Keys") + "'}]");
    s.w.desk->done(kStudio, "s", {});
    s.w.desk->tick();
    CHECK(!s.cubase.track("Keys") && s.w.lines() == "Keys: Done | ");
}

} // namespace

void deskPanelTests()
{
    paintedFirst();
    howFarItIs();
    doneTooEarly();
    eachProjectItsOwn();
    orderOfPutBacks();
    aTrackAndWhatCameOnIt();
    undoneByHimMeanwhile();
    changedByALaterRound();
    madeAndRemovedInOneRound();
    undoneBeforeALaterRound();
}
