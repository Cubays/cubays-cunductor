// Back to before a round, for him and for a client, and the rows of the Edit History as a client reads them.
#include "song_world.h"

#include "cunductor/edit_history.h"

using namespace cunductor;
using namespace cunductor::requests;
using host::Answer;

namespace cunductor::requests {
Json historyReply(const std::vector<host::HistoryRow>& all, size_t most);
}

namespace {

using C = host::FakeCubase;

constexpr char kKeys[] = "[{'kind':'track.create','type':'midi','name':'Keys','as':'$k'},{'kind':'mix.set','track':'$k','volume':'100'},{'kind':'part.create','track':'$k','bar':1,'bars':2}]";
constexpr char kBass[] = "[{'kind':'track.create','type':'midi','name':'Bass'}]";

std::string stateOf(SongWorld& s, const std::string& round) { return (*s.w.desk->history(round, false))["state"].str(); }

void withTheNewerOnes()
{
    SongWorld s;
    const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
    s.run("[{'kind':'mix.set','track':'" + s.track("Vox") + "','volume':'-8 dB'}]");
    s.w.finish();
    s.run(kKeys);
    s.w.finish();
    s.run(kBass);
    s.run("[{'kind':'track.delete','track':'" + s.track("Vox") + "'}]");
    s.w.finish();
    s.w.desk->open(2);
    const size_t newer = s.w.view.opened ? s.w.view.opened->newer : 0;
    CHECK(newer == 2);

    const Json j = *s.w.desk->goBack(kStudio, "r2");
    CHECK(j["state"].str() == "putting_back" && j["with"].items().size() == newer && !s.w.desk->goBack(kStudio, "r77"));
    s.w.run();
    CHECK(s.cubase.rows.empty() && !s.cubase.track("Keys") && !s.cubase.track("Bass") && s.cubase.track("Vox") && s.cubase.channel(vox).volume < 1);
    CHECK(stateOf(s, "r1") == "done" && stateOf(s, "r2") == "put_back" && stateOf(s, "r3") == "put_back" && (*s.w.desk->history("r3", false))["went_with"].str() == "r2");
}

void hisOnTop()
{
    SongWorld s;
    s.run(kKeys);
    s.w.finish();
    s.cubase.edit("Rename Track", [](C& c) { c.tracks[0].name = "Rhodes"; });
    s.run(kBass);
    s.w.finish();
    const Json j = *s.w.desk->goBack(kStudio, "r1");
    CHECK(j["reason"].str() == "not_on_top" && j["row"].str() == "Rename Track" && s.cubase.rows.size() == 3 && !s.w.desk->occupied());
    s.w.desk->open(1);
    CHECK(s.w.view.opened && s.w.view.opened->newer == 0);
    CHECK((*s.w.desk->goBack(kStudio, "r2"))["with"].items().empty());
    s.w.run();
    CHECK(!s.cubase.track("Bass") && s.cubase.track("Rhodes") && s.cubase.rows.size() == 2);

    s.w.ahead = false;
    s.w.desk->modeChanged();
    CHECK((*s.w.desk->goBack(kStudio, "r1"))["reason"].str() == "read_only");
}

// One that did not begin leaves the client's round as it was.
void refusedWhileOpen()
{
    SongWorld s;
    s.w.goesOn = true;
    s.run(kKeys);
    s.his();
    const Json j = *s.w.desk->goBack(kStudio, "r1");
    CHECK(j["state"].str() == "not_taken" && j["reason"].str() == "not_on_top" && j["row"].str() == "His");
    s.run(kBass);
    CHECK((*s.w.desk->history("r1", false))["changes"].items().size() == 4 && !s.w.desk->history("r2", false));
}

// The first task of a round can be one Undo knows nothing of.
void valuesFirst()
{
    SongWorld s;
    s.w.goesOn = true;
    s.cubase.addTrack(C::kAudio, "Vox");
    s.run("[{'kind':'mix.set','track':'" + s.track("Vox") + "','volume':'-8 dB'}]");
    s.run(kBass);
    s.w.finish();
    s.his();
    const Json j = *s.w.desk->goBack(kStudio, "r1");
    CHECK(j["reason"].str() == "not_on_top" && j["row"].str() == "His");
}

// Something of his comes on top while a menu or a dialog holds it up: a client's is off, a click of his goes on by the single ways.
void hisWhileItWaits()
{
    SongWorld s;
    s.run(kBass);
    s.w.finish();
    s.cubase.typing = true;             // the name of the track he is about to add
    CHECK((*s.w.desk->goBack(kStudio, "r1"))["state"].str() == "putting_back");
    for (int i = 0; i < 20; ++i) s.w.step();
    CHECK((*s.w.desk->history("r1", false))["state"].str() == "putting_back");
    s.his();
    s.cubase.typing = false;
    s.w.run();
    CHECK(s.cubase.track("Bass") && s.cubase.rows.size() == 2 && (*s.w.desk->history("r1", false))["state"].str() == "done");

    s.cubase.undo();
    s.cubase.typing = true;             // and leaves it open: the client gets an answer, and nothing begins later
    const int64_t since = s.w.now;
    CHECK((*s.w.desk->goBack(kStudio, "r1"))["state"].str() == "putting_back");
    s.w.run();
    const Json over = *s.w.desk->history("r1", false);
    CHECK(s.w.now - since >= edit::kNotNowMs && s.w.now - since < edit::kNotNowMs + 2000 && over["state"].str() == "done");
    CHECK(over["why"].str() == "A text field is open in Cubase, for example the name of a track, or a change in the MixConsole is not in its history yet.");
    s.cubase.typing = false;
    s.later();
    CHECK(s.cubase.track("Bass") && s.cubase.rows.size() == 1);

    s.w.going = say("a menu or a list is open in Cubase");
    CHECK((*s.w.desk->goBack(kStudio, "r1"))["state"].str() == "putting_back");
    s.w.going.clear();
    s.his();
    s.w.run();
    const Json j = *s.w.desk->history("r1", false);
    CHECK(s.cubase.track("Bass") && s.cubase.rows.size() == 2 && j["state"].str() == "done" && j["why"].str() == "\"His\" came after it in Cubase.");
    s.w.desk->putBack(1);
    s.w.run();
    CHECK(!s.cubase.track("Bass") && !(*s.w.desk->history("r1", false)).has("why"));
}

// A fader or plug-in edit has no row of its own in the Edit History. Keep the channel it belongs to.
void keepLaterMixEdits()
{
    SongWorld s;
    s.run("[{'kind':'track.create','type':'audio','name':'Unused'},{'kind':'track.create','type':'audio','name':'Lead','as':'$a'},{'kind':'mix.set','track':'$a','volume':'-6'}]");
    s.w.finish();
    const uint64_t lead = s.cubase.track("Lead")->handle;
    s.cubase.channel(lead).volume = 0.2;
    s.cubase.turn();
    s.w.desk->goBack(kStudio, "r1");
    s.w.run();
    const Json result = *s.w.desk->backResult("r1");
    CHECK(!s.cubase.track("Unused") && s.cubase.track("Lead") && s.cubase.channel(lead).volume == 0.2);
    CHECK(result["went_back"].intOr(-1) == 1 && result["held_back"].items().size() == 2 && !result.has("went_too"));

    s.w.desk->goBack(kStudio, "r1");
    s.w.run();
    CHECK(s.cubase.track("Lead") && s.cubase.channel(lead).volume == 0.2);
    s.w.desk->goBack(kStudio, "r1", { true, {} });
    s.w.run();
    CHECK(!s.cubase.track("Lead"));

    SongWorld panel;
    panel.run("[{'kind':'track.create','type':'audio','name':'Bass'}]");
    panel.w.finish();
    panel.cubase.addInsert(panel.cubase.track("Bass")->handle, 0, "Echo");
    panel.cubase.turn();
    panel.w.desk->putBack(1);
    panel.w.run();
    CHECK(panel.cubase.track("Bass") && !(*panel.w.desk->history("r1", false)).has("went_too"));
}

// With explicit consent the extra edits go too, and the receipt lists them.
void hisGoesAlong()
{
    SongWorld s;
    s.run("[{'kind':'track.create','type':'instrument','name':'Keys'}]");
    s.w.finish();
    s.run(kBass);
    s.w.finish();
    const uint64_t keys = s.cubase.track("Keys")->handle, bass = s.cubase.track("Bass")->handle;
    s.cubase.addInsert(keys, 0, "Echo");
    s.cubase.channel(bass).volume = 60;
    s.cubase.turn();
    s.w.desk->goBack(kStudio, "r1", { true, {} });
    s.w.run();
    CHECK(!s.cubase.track("Keys") && !s.cubase.track("Bass"));
    s.w.desk->open(1);
    CHECK(s.w.view.opened->line.state == "Put back" && s.w.view.opened->message == "Also undone: Echo on Keys and the volume of Bass (Redo in the Edit History).");
    s.w.desk->open(2);
    CHECK(s.w.view.opened->message == "Also undone: the volume of Bass (Redo in the Edit History).");
    CHECK((*s.w.desk->history("r1", false))["went_too"].dump() == "[\"Echo on Keys\",\"the volume of Bass\"]" && (*s.w.desk->history("r2", false))["went_too"].items().size() == 1);
    CHECK(s.w.desk->history()["rounds"].items()[1]["went_too"].items().size() == 2);        // who reads only the list knows it too
    s.cubase.redo();
    s.later();
    CHECK(s.cubase.track("Keys") && !(*s.w.desk->history("r1", false))["went_too"].dump().starts_with("[\"Echo"));

    SongWorld late;                     // Redo is over once something else was made
    late.run(kBass);
    late.w.finish();
    late.cubase.channel(late.cubase.track("Bass")->handle).volume = 60;
    late.w.desk->goBack(kStudio, "r1", { true, {} });
    late.w.run();
    late.run(kKeys);
    late.w.finish();
    late.w.desk->open(1);
    CHECK(late.w.view.opened->message == "Also undone: the volume of Bass.");

    struct { const char *at, *text; } held[] = {
        { "channel/SendFolder/Slot[0]/Volume/Value", "Also undone: a send on Bass (Redo in the Edit History)." },
        { "channel/EQ/Band[0]/Gain", "Also undone: the EQ of Bass (Redo in the Edit History)." },
        { "channel/InsertFolder/Slot[0]/State", "" },       // what a plug-in has left behind
    };
    for (const auto& h : held) {
        SongWorld more;
        more.run(kBass);
        more.w.finish();
        more.cubase.track("Bass")->more = Answer::Yes;
        more.cubase.track("Bass")->moreAt = h.at;
        more.w.desk->goBack(kStudio, "r1", { true, {} });
        more.w.run();
        more.w.desk->open(1);
        CHECK(!more.cubase.track("Bass") && more.w.view.opened->message == h.text);
    }

    SongWorld own;                      // what the round itself did there is not his
    own.run("[{'kind':'track.create','type':'midi','name':'Keys','as':'$k'},{'kind':'mix.set','track':'$k','volume':'100'}]");
    own.w.finish();
    own.w.desk->putBack(1);
    own.w.run();
    own.w.desk->open(1);
    CHECK(!own.cubase.track("Keys") && own.w.view.opened->line.state == "Put back" && own.w.view.opened->message.empty());
}

void theRows()
{
    SongWorld s;
    s.run(kBass);
    s.cubase.edit("Move", [](C&) {});
    s.cubase.undo();
    const Json j = historyReply(host::historyRows(), 50);
    const auto& rows = j["rows"].items();
    CHECK(rows.size() == 2 && rows[0]["title"].str() == "Move" && rows[0]["undone"].boolOr(false) && !rows[0].has("by") && rows[0]["time"].str() == "01:00:00" && !j.has("more"));
    CHECK(rows.size() == 2 && rows[1]["by"].str() == "cunductor" && !rows[1].has("undone") && historyReply(host::historyRows(), 1)["more"].intOr(0) == 1);
}

// Cubase's Undo brings a deleted track back without its mute and solo.
void muteAndSoloOfADeletedTrack()
{
    const auto deleted = [](SongWorld& s, bool mute, bool solo) {
        const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
        s.cubase.addTrack(C::kAudio, "Drums");
        s.cubase.channel(vox).mute = mute;
        s.cubase.channel(vox).solo = solo;
        s.run("[{'kind':'track.delete','track':'" + s.track("Vox") + "'}]");
        s.w.finish();
        return vox;
    };
    const auto back = [](SongWorld& s) {
        s.w.desk->goBack(kStudio, "r1");
        s.w.run();
        return *s.w.desk->backResult("r1");
    };
    SongWorld both;
    uint64_t vox = deleted(both, true, true);
    Json j = back(both);
    CHECK(both.cubase.track("Vox") && both.cubase.channel(vox).mute && both.cubase.channel(vox).solo && j["state"].str() == "put_back" && !j.has("remarks"));

    SongWorld none;             // what was off stays off
    vox = deleted(none, false, false);
    back(none);
    CHECK(none.cubase.track("Vox") && !none.cubase.channel(vox).mute && !none.cubase.channel(vox).solo);

    SongWorld his;              // he has soloed another one since, and then a mute does not stay
    vox = deleted(his, true, false);
    his.cubase.channel(his.cubase.track("Drums")->handle).solo = true;
    j = back(his);
    CHECK(!his.cubase.channel(vox).mute && j["state"].str() == "put_back" && j["remarks"].items().size() == 1 && j["remarks"].items()[0]["why"].str() == "the mute of Vox did not come back");
    his.w.desk->open(1);
    CHECK(his.w.view.opened->changes[0].message == "The mute of Vox did not come back.");

    SongWorld curve;            // a curve has it
    const uint64_t t = curve.cubase.addTrack(C::kAudio, "Vox");
    curve.cubase.track("Vox")->curves.push_back({ 3, 0, 0, 0, { { 0, 1 }, { 40, 0 } } });
    curve.cubase.readOn.insert("channel " + std::to_string(curve.cubase.channelOf(t)));
    curve.cubase.channel(t).mute = true;
    curve.run("[{'kind':'track.delete','track':'" + curve.track("Vox") + "'}]");
    curve.w.finish();
    curve.cubase.cursor = 60;
    j = back(curve);
    CHECK(!j.has("remarks") && !curve.cubase.channel(t).mute);

    SongWorld group;            // the mute of a group goes on to its sources: only where they have it too
    const uint64_t bus = group.cubase.addTrack(C::kGroup, "Bus"), one = group.cubase.addTrack(C::kAudio, "One");
    group.cubase.channel(bus).mute = true;
    group.cubase.links.push_back({ 4, { one }, bus });
    group.run("[{'kind':'track.delete','track':'" + group.track("Bus") + "'}]");
    group.w.finish();
    j = back(group);
    CHECK(!group.cubase.channel(bus).mute && !group.cubase.channel(one).mute && j["remarks"].items().size() == 1);
}

} // namespace

void roundBackTests()
{
    muteAndSoloOfADeletedTrack();
    withTheNewerOnes();
    hisOnTop();
    refusedWhileOpen();
    valuesFirst();
    hisWhileItWaits();
    keepLaterMixEdits();
    hisGoesAlong();
    theRows();
}
