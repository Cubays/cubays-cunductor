// What a client is told of the rounds before: enough to take one thing back, or to do a round again.
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

const Json& change(const Json& round, size_t i) { return round["changes"].items().at(i); }

void theList()
{
    World w;
    CHECK(w.desk->history()["rounds"].items().empty() && !w.desk->history("r1", false));
    w.propose("a");
    w.click();
    w.finish(std::string(400, 'x'));
    w.propose("b", { 1 });
    w.click();
    w.finish();
    const Json list = w.desk->history();
    const auto& rounds = list["rounds"].items();
    CHECK(rounds.size() == 2 && rounds[0]["round"].str() == "r2" && !rounds[0].has("summary") && !rounds[0].has("went_with") && rounds[1]["summary"].str().size() < 200 && !list.has("more"));
    CHECK(rounds[1]["title"].str() == "Softer" && rounds[1]["client"].str() == "Studio" && rounds[1]["state"].str() == "done" && rounds[1]["changes"].intOr(0) == 1 && !rounds[1]["at"].str().empty());
    CHECK((*w.desk->history("r1", false))["summary"].str().size() == 400);
    for (int i = 0; i < 40; ++i) { w.propose("n" + std::to_string(i), { 2 }); w.click(); w.values[2] = 0.3; }
    CHECK(w.desk->history()["rounds"].items().size() == 30 && w.desk->history()["more"].intOr(0) == 12);

    w.switchTo(2);                      // another project has its own
    w.run();
    CHECK(w.desk->history()["rounds"].items().empty() && !w.desk->history("r1", false));
    w.switchTo(1, "Song");
    w.run();
    CHECK(w.desk->history()["rounds"].items().size() == 30);
}

// Two tasks in one round, sent again after it was put back.
void aRoundAgain()
{
    SongWorld s;
    std::string notes;
    for (int i = 0; i < 60; ++i) notes += (i ? "," : "") + std::string("[") + std::to_string(40 + i) + ",1," + std::to_string(1 + i % 4) + ",0.5,100]";
    s.cubase.addTrack(C::kAudio, "Vox");
    s.run("[{'kind':'track.create','type':'midi','name':'Keys','as':'$k'},{'kind':'part.create','track':'$k','bar':1,'bars':2,'name':'Line','as':'$p'},{'kind':'notes.write','part':'$p','notes':[" + notes + "]}]");
    s.w.finish("Keys.");
    s.run("[{'kind':'mix.set','track':'" + s.track("Vox") + "','volume':'-8 dB'}]");
    s.w.finish();

    Json r = *s.w.desk->history("r1", false);
    CHECK(r["changes"].items().size() == 3 && r["summary"].str() == "Keys." && !r.has("ids_are_old") && !change(r, 0).has("task"));
    CHECK(change(r, 0)["asked"]["as"].str() == "$k" && change(r, 1)["asked"]["track"].str() == "$k" && change(r, 0)["id"].str() == s.track("Keys") && !change(r, 0).has("id_was"));
    CHECK(change(r, 2)["asked"]["left_out"]["notes"].intOr(0) == 60 && !change(r, 2)["asked"].has("notes"));
    CHECK((*s.w.desk->history("r1", true))["changes"].items()[2]["asked"]["notes"].items().size() == 60);
    r = *s.w.desk->history("r2", false);
    CHECK(change(r, 0)["old"].str() == "0.00 dB" && change(r, 0)["now"].str() == "-8.00 dB" && change(r, 0)["asked"]["volume"].str() == "-8 dB" && change(r, 0)["state"].str() == "done");

    const std::string was = s.track("Keys");
    s.w.desk->putBack(1);
    s.w.run();
    CHECK(!s.cubase.track("Keys"));
    r = *s.w.desk->history("r1", true);
    CHECK(r["state"].str() == "put_back" && change(r, 0)["state"].str() == "put_back" && !change(r, 0).has("id") && change(r, 0)["id_was"].str() == was);
    std::string again = "[";
    for (const Json& c : r["changes"].items()) again += (again.size() > 1 ? "," : "") + c["asked"].dump();
    s.run(again + "]");
    CHECK(s.cubase.track("Keys") && s.cubase.track("Keys")->parts.begin()->second.notes.size() == 60);

    const uint64_t song = s.cubase.key;
    s.cubase.openProject("Other");
    s.w.run();
    s.cubase.switchTo(song);
    s.w.run();
    CHECK((*s.w.desk->history("r2", false))["ids_are_old"].boolOr(false));
}

// Closed and opened again: what was changed can still be read, and nothing of it goes back.
void aClosedProject()
{
    SongWorld s;
    s.cubase.filed = true;
    s.cubase.addTrack(C::kAudio, "Vox");
    s.run("[{'kind':'mix.set','track':'" + s.track("Vox") + "','volume':'-8 dB'}]");
    s.w.finish();
    const uint64_t song = s.cubase.key;
    s.cubase.reopen(song);
    s.w.run();
    Json list = s.w.desk->history();
    CHECK(list["rounds"].items().size() == 1 && list["rounds"].items()[0]["project_closed"].boolOr(false) && list["rounds"].items()[0]["changes"].intOr(0) == 1);
    const Json r = *s.w.desk->history("r1", false);
    CHECK(r["project_closed"].boolOr(false) && r["ids_are_old"].boolOr(false) && change(r, 0)["old"].str() == "0.00 dB" && change(r, 0)["now"].str() == "-8.00 dB" && !change(r, 0).has("id"));
    CHECK((*s.w.desk->goBack(kStudio, "r1"))["reason"].str() == "project_closed" && s.cubase.channel(s.cubase.track("Vox")->handle).volume < -7);
    CHECK(!s.result()["can_put_back"].boolOr(true) && !s.result().has("belongs_to"));

    s.w.desk->showPanel();
    s.w.desk->open(1);
    CHECK(s.w.view.rounds.size() == 1 && s.w.view.opened && !s.w.view.opened->offersBack && s.w.view.opened->message == "Cannot be put back: the project was closed.");

    s.run("[{'kind':'mix.set','track':'" + s.track("Vox") + "','volume':'-6 dB'}]");
    s.w.finish();
    list = s.w.desk->history();
    CHECK(list["rounds"].items().size() == 2 && !list["rounds"].items()[0].has("project_closed") && list["rounds"].items()[1].has("project_closed"));
    s.putBack();
    CHECK(s.cubase.channel(s.cubase.track("Vox")->handle).volume < -7 && s.w.desk->history()["rounds"].items()[0]["state"].str() == "put_back");

    s.cubase.openProject("Other");              // another file has its own
    s.w.run();
    CHECK(s.w.desk->history()["rounds"].items().empty() && !s.w.desk->history("r1", false));

    SongWorld never;                            // one without a file is not known again
    never.run("[{'kind':'track.create','type':'midi','name':'Keys'}]");
    never.w.finish();
    never.cubase.reopen(never.cubase.key);
    never.w.run();
    CHECK(never.w.desk->history()["rounds"].items().empty());
}

void severalTasks()
{
    World w;
    w.desk->propose(w.dialsAsk("a"));
    w.run();
    w.desk->propose(w.dialsAsk("b", { 1, 2 }));
    w.run();
    const Json r = *w.desk->history("r1", false);
    CHECK(r["changes"].items().size() == 3 && change(r, 0)["task"].intOr(0) == 1 && change(r, 2)["task"].intOr(0) == 2 && r["state"].str() == "working");
    CHECK(w.view.rounds.empty());       // nobody had the panel open for it
}

} // namespace

void historyTests()
{
    theList();
    aRoundAgain();
    aClosedProject();
    severalTasks();
}
