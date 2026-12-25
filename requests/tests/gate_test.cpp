// Read only, and the round he allows: what a client gets, when the panel comes up, and that nothing is written before.
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

// The tab does where he sees it: no window on top of it. His key command opens the window all the same.
void tabInSight()
{
    World w;
    w.ahead = false;
    w.desk->modeChanged();
    w.tabSeen = true;
    w.desk->panelSeen();
    CHECK(w.desk->propose(w.dialsAsk("a"))["reason"].str() == "read_only" && w.opened == 0);
    CHECK(w.view.permission.state == Permission::State::Asked && w.view.permission.what == "Softer");
    w.desk->showPanel();
    CHECK(w.opened == 1);
    World hidden;                                   // behind another tab
    hidden.ahead = false;
    hidden.desk->modeChanged();
    hidden.desk->propose(hidden.dialsAsk("a"));
    CHECK(hidden.opened == 1);
}

// It comes on the screen with what is true then, and goes on with it.
void tabComes()
{
    World w;
    w.desk->propose(w.dialsAsk("a"));
    w.run();
    CHECK(w.view.rounds.empty());
    w.tabSeen = true;
    w.desk->panelSeen();
    CHECK(w.view.rounds.size() == 1 && w.due == 1000);
    w.shares = false;
    w.step();
    CHECK(w.view.permission.state == Permission::State::Off && w.due == 1000);
}

using P = Permission::State;

const Client kOther{ 2, "Other" };

void refusedAndAllowed()
{
    World w;
    w.ahead = false;
    w.desk->modeChanged();
    Json r = w.desk->propose(w.dialsAsk("a"));
    CHECK(r["state"].str() == "not_taken" && r["reason"].str() == "read_only" && w.values[0] == 0.1 && !w.desk->status({}, "a") && !w.desk->occupied());
    CHECK(w.isUp && w.view.permission.state == P::Asked && w.view.permission.who == "Studio" && w.view.permission.what == "Softer" && w.view.rounds.empty() && !w.view.opened);
    CHECK(std::string(w.desk->heard(1)) == "read_only");

    w.desk->allow();
    CHECK(w.view.permission.state == P::Allowed && std::string(w.desk->heard(1)) == "round_allowed" && std::string(w.desk->heard(2)) == "read_only");
    CHECK(w.desk->propose(w.dialsAsk("other", { 2 }, 7, kOther))["reason"].str() == "read_only");
    CHECK(w.desk->propose(w.dialsAsk("a"))["state"].str() == "running");           // the key was not used up
    w.run();
    CHECK(w.values[0] == 0.6 && w.lines() == "Softer: Working | ");
    CHECK(w.desk->propose(w.dialsAsk("b", { 1 }))["state"].str() == "running");
    w.run();
    CHECK(w.values[1] == 0.7 && w.view.rounds.size() == 1);

    r = w.desk->done(kStudio, "The mix is softer.", "Softer mix");
    CHECK(r["state"].str() == "ended" && r["round"].str() == "r1" && r["outcome"].str() == "done" && r["changes"].intOr(0) == 2 && !r.has("running"));
    CHECK(w.lines() == "Softer mix: Done | " && w.view.permission.state != P::Allowed && std::string(w.desk->heard(1)) == "read_only");
    CHECK(w.desk->propose(w.dialsAsk("c", { 2 }))["reason"].str() == "read_only" && w.values[2] == 0.3);
    CHECK(w.desk->done(kStudio, "s", {})["state"].str() == "no_round");
}

// What cannot be done is said at once, before he is asked for it.
void checkedFirst()
{
    SongWorld s;
    s.w.ahead = false;
    s.w.desk->modeChanged();
    CHECK(s.propose("[{'kind':'mix.set','track':'t-nothing','volume':'-8'}]")["reason"].str() != "read_only" && !s.w.isUp);
    CHECK(s.propose("[{'kind':'track.create','type':'midi','name':'Keys'}]")["reason"].str() == "read_only" && s.w.isUp && s.cubase.tracks.empty() && s.cubase.rows.empty());
}

// It comes up once for a message of his; closed, it stays away until the next one.
void thePanelComesUpOnce()
{
    World w;
    w.ahead = false;
    w.desk->modeChanged();
    w.desk->tick();
    CHECK(!w.isUp);
    w.desk->propose(w.dialsAsk("a"));
    CHECK(w.isUp && w.opened == 1);
    w.isUp = false;                     // his cross
    w.now += 20'000;
    w.desk->propose(w.dialsAsk("a"));
    CHECK(!w.isUp);
    w.now += 5 * 60'000;
    w.desk->propose(w.dialsAsk("b"));
    CHECK(w.isUp && w.opened == 2);

    World ahead;                        // nothing else brings it up
    ahead.desk->propose(ahead.dialsAsk("a"));
    ahead.run();
    ahead.desk->done(kStudio, "s", {});
    ahead.run();
    CHECK(ahead.values[0] == 0.6 && !ahead.isUp && ahead.opened == 0);
    ahead.desk->showPanel();
    CHECK(ahead.isUp && ahead.lines() == "Softer: Done | ");
}

void hisStop()
{
    World w;
    w.ahead = false;
    w.desk->modeChanged();
    w.desk->allow();
    w.desk->showPanel();
    CHECK(w.view.permission.state == P::Allowed && w.view.permission.who.empty() && !w.view.permission.working);
    w.going = say("a menu is open in Cubase");
    w.desk->propose(w.dialsAsk("a", { 0, 1 }));
    CHECK(w.view.permission.working && w.view.permission.who == "Studio" && w.view.permission.what == "Waiting: a menu is open in Cubase.");
    w.desk->stopped();
    w.going.clear();
    w.run();
    CHECK(w.state("a") == "refused stopped_by_user" && w.values[0] == 0.1 && !w.view.permission.working && w.view.permission.state == P::ReadOnly);
    CHECK(w.desk->propose(w.dialsAsk("b"))["reason"].str() == "read_only");

    w.desk->allow();
    w.desk->propose(w.dialsAsk("c", { 1 }));
    w.run();
    w.desk->stopped();                  // "End this round": nothing runs
    CHECK(w.values[1] == 0.7 && w.view.permission.state == P::ReadOnly && w.view.rounds[0].state == "Done" && std::string(w.desk->heard(1)) == "read_only");
}

void theSwitch()
{
    World w;
    w.ahead = false;
    w.desk->modeChanged();
    w.desk->showPanel();
    w.desk->propose(w.dialsAsk("a"));
    w.desk->setMode(Mode::GoAhead);
    CHECK(w.ahead && w.view.mode == Mode::GoAhead && w.view.permission.state == P::GoAhead && std::string(w.desk->heard(1)) == "go_ahead");
    CHECK(w.desk->propose(w.dialsAsk("a"))["state"].str() == "running");
    w.run();
    w.ahead = false;                    // on the Settings page
    w.desk->modeChanged();
    CHECK(w.view.mode == Mode::ReadOnly && w.view.rounds[0].state == "Done" && w.desk->propose(w.dialsAsk("b", { 1 }))["reason"].str() == "read_only");
    w.shares = false;
    w.desk->tick();
    CHECK(w.view.permission.state == P::Off);
}

// A client can take a round back too, by the same way as his button and under the same rule.
void goneBackByAClient()
{
    World w;
    w.desk->showPanel();
    w.desk->propose(w.dialsAsk("a"));
    w.run();
    w.desk->done(kStudio, "s", {});
    w.desk->setMode(Mode::ReadOnly);
    CHECK((*w.desk->goBack(kStudio, "r1"))["reason"].str() == "read_only" && w.view.permission.what == "Put back: Softer" && w.values[0] == 0.6);
    CHECK(!w.desk->goBack(kStudio, "r7"));
    w.desk->allow();
    CHECK((*w.desk->goBack(kStudio, "r1"))["state"].str() == "putting_back");
    w.run();
    CHECK(w.values[0] == 0.1 && w.lines() == "Softer: Put back | ");
}

// Before the client has said that it is done: the round is over with that, and the answer says what became of it.
void goneBackWhileOpen()
{
    World w;
    w.desk->showPanel();
    w.goesOn = true;
    w.desk->propose(w.dialsAsk("a"));
    w.run();
    CHECK(w.lines() == "Softer: Working | " && (*w.desk->goBack(kStudio, "r1"))["state"].str() == "putting_back");
    w.run();
    const Json back = *w.desk->backResult("r1");
    CHECK(w.values[0] == 0.1 && back["state"].str() == "put_back" && back["over"].boolOr(false) && back["went_back"].intOr(0) == 1);
    CHECK(w.lines() == "Softer: Put back | " && (*w.desk->history("r1", false))["state"].str() == "put_back");
    const Json done = w.desk->done(kStudio, "s", {});
    CHECK(done["round"].str() == "r1" && done["outcome"].str() == "put_back");

    w.desk->propose(w.dialsAsk("b", { 0, 1 }));
    w.run();
    w.values[1] = 0.9;                  // his
    w.desk->goBack(kStudio, "r2");
    w.run();
    const Json part = *w.desk->backResult("r2");
    CHECK(part["state"].str() == "partly_put_back" && part["held_back"].items().size() == 1 && w.values[0] == 0.1);

    w.desk->propose(w.dialsAsk("c", { 2 }));
    w.run();
    w.dials[0]->backRefused = edit::Refusal::Unreadable;
    w.desk->goBack(kStudio, "r3");
    w.run();
    const Json none = *w.desk->backResult("r3");
    CHECK(none["state"].str() == "not_put_back" && !none["held_back"].items()[0]["why"].str().empty());
}

// The round he has allowed goes back: what he has asked for can still be done, until the client says that it is through.
void allowedAfterItWentBack()
{
    World w;
    w.ahead = false;
    w.desk->modeChanged();
    w.desk->showPanel();
    w.desk->allow();
    w.desk->propose(w.dialsAsk("a"));
    w.run();
    w.desk->goBack(kStudio, "r1");
    w.run();
    CHECK(w.lines() == "Softer: Put back | " && w.view.permission.state == P::Allowed);
    CHECK(w.desk->propose(w.dialsAsk("b"))["state"].str() == "running");
    w.run();
    CHECK(w.lines() == "Softer: Working | Softer: Put back | ");
    w.desk->goBack(kStudio, "r2");
    w.run();
    w.gone.insert(1);                   // it never says so
    w.step();
    CHECK(w.view.permission.state == P::ReadOnly);
}

} // namespace

void gateTests()
{
    tabInSight();
    tabComes();
    refusedAndAllowed();
    checkedFirst();
    thePanelComesUpOnce();
    hisStop();
    theSwitch();
    goneBackByAClient();
    goneBackWhileOpen();
    allowedAfterItWentBack();
}
