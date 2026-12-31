// What he has changed, told to the client: his hands and ours on the made-up Cubase.
#include "chain_world.h"
#include "changes_lines.h"
#include "cunductor/what_changed.h"
#include "his_changes.h"
#include "list.h"

namespace cunductor::requests {
namespace {

using C = host::FakeCubase;

struct ChangesWorld : ChainWorld {
    uint64_t bass = cubase.addTrack(C::kAudio, "Bass"), keys = cubase.addTrack(C::kMidi, "Keys");
    uint64_t verse = cubase.addPart(keys, 0, 16, "Verse");
    uint64_t lead = instrument("Lead", "Vital", vital("Init", 60), "Init");
    HisChanges watch{ host::project };

    ChangesWorld() { heard(); }
    void heard() { watch.heard(w.desk->rounds()); }
    // A round of ours, over when it returns.
    void round(const std::string& steps)
    {
        run(steps);
        CHECK(result()["state"].str() == "done");
        w.finish();
        heard();
        pass(7);
    }
    void pass(int seconds)
    {
        cubase.clock += seconds;
        w.now += seconds * 1000;
    }
    Json tell(const std::string& since = {}, uint32_t process = 1, size_t most = 100)
    {
        const auto t = watch.tell(w.desk->rounds(), process, since, most);
        CHECK(t);
        for (std::optional<Json> j; t;)
            if ((j = watch.turn(*t))) return *j;
        return {};
    }
    // "Volume Bass -6.00 dB>-3.00 dB | ", with * where it came while we wrote; "part muted 2 Keys Verse,Chorus bar 1-8 | "
    std::string told(const std::string& since = {})
    {
        std::string s;
        const Json j = tell(since);
        for (const Json& c : j["changes"].items()) {
            s += c["what"].str();
            if (c.has("count")) s += ' ' + c["count"].dump();
            if (c.has("times")) s += 'x' + c["times"].dump();
            for (const char* member : { "track", "tracks", "plugin", "name", "names", "part", "parts" }) {
                if (c[member].isString()) s += ' ' + c[member].str();
                for (size_t i = 0; i < c[member].items().size(); ++i) s += (i ? ',' : ' ') + c[member].items()[i].str();
            }
            if (c.has("from_bar")) s += " bar " + c["from_bar"].dump() + '-' + c["to_bar"].dump();
            if (c.has("now")) s += " now " + c["now"].str();
            if (c.has("old") || c.has("new")) s += ' ' + c["old"].str() + '>' + c["new"].str();
            if (c["undone"].boolOr(false)) s += " undone";
            if (c["during_task"].boolOr(false)) s += " *";
            s += " | ";
        }
        return s;
    }
    void is(const std::string& want, const std::string& since = {})
    {
        const std::string got = told(since);
        CHECK(got == want);
        if (got != want) printf("  is \"%s\"\n  not \"%s\"\n", got.c_str(), want.c_str());
    }
    std::string volume(const std::string& name, const char* text) { return "[{'kind':'mix.set','track':'" + track(name) + "','volume':'" + text + "'}]"; }
};

void faders()
{
    ChangesWorld c;
    c.round(c.volume("Bass", "-6 dB"));
    const std::string ours = "Volume Bass 0.00 dB>-6.00 dB * | ";
    c.is("");
    c.is(ours, "open");                     // Cubase does not say who made it, only when
    c.pass(5);
    c.cubase.fader(c.bass, -3);             // the value we have written, a few seconds ago
    c.is("Volume Bass -6.00 dB>-3.00 dB | ");
    c.pass(1);
    c.cubase.fader(c.bass, -2);
    c.is("Volume Bass -6.00 dB>-2.00 dB | ");
    c.pass(20);                             // a row of its own, and still one line
    c.cubase.fader(c.bass, -1);
    CHECK(c.cubase.mixRows.size() == 3);
    c.is("Volume Bass -6.00 dB>-1.00 dB | ");
    const Json line = c.tell()["changes"].items()[0];
    CHECK(line["at"].str() == timeText(c.cubase.clock) && line["track_id"].str() == c.track("Bass"));
    c.pass(20);
    c.cubase.fader(c.bass, -6);             // back where we had it
    c.is("");
    c.pass(20);
    c.cubase.fader(c.bass, -9);
    c.pass(20);
    c.round(c.volume("Bass", "-4 dB"));     // ours after his
    c.is("");
    c.is("Volume Bass -9.00 dB>-4.00 dB * | Volume Bass -6.00 dB>-9.00 dB | ", "r1");
    c.is("Volume Bass -9.00 dB>-4.00 dB * | Volume Bass -6.00 dB>-9.00 dB | " + ours, "open");
    c.round("[{'kind':'mix.set','track':'" + c.track("Bass") + "','pan':'L20'}]");      // to Cubase a parameter of its panner
    c.is("");
    CHECK(c.tell("r9")["state"].str() == "no_round");
    c.cubase.moved({ { 0, c.bass, 0, "", "", 0, 0, "", "", false }, { 0, c.bass, 0, "", "", 0, 0, "", "", false } });
    CHECK(c.tell()["changes"].items().size() == 1);             // an insert dragged to another slot
    // A knob whose text stays the same: the numbers tell it apart.
    c.cubase.moved({ { 77, c.bass, 5, "Serum", "WT Pos", 0.01, 0.05, " 1", " 1", true, true } });
    const Json knob = c.tell()["changes"].items()[0];
    CHECK(knob["new"].str() == " 1" && knob["old_normalized"].numberOr(0) == 0.01 && knob["new_normalized"].numberOr(0) == 0.05);
}

// The row of a value a modulator moves holds where it was at that moment, not what we have set.
void moved()
{
    ChangesWorld c;
    c.cubase.modulated.push_back({ 1, host::FakeCubase::Moves::kVolume, c.cubase.channelOf(c.bass), 0, 0.2, true, true });
    c.round(c.volume("Bass", "-6 dB"));
    c.pass(20);
    c.cubase.fader(c.bass, -3);
    c.is("Volume Bass -9.00 dB>-6.00 dB | ");
}

// What one of Cubase's own commands does for a client.
void commandsForAClient()
{
    ChangesWorld c;
    const auto round = [&](std::function<int()> does) {
        c.cubase.addCommand({ "Edit", "It", "", "", "", std::move(does) });
        c.round("[{'kind':'command.run','command':'Edit/It'}]");
        c.cubase.commands.pop_back();
    };
    round([&] { return c.cubase.fader(c.bass, -3), 1; });
    c.is("");
    c.is("Volume Bass 0.00 dB>-3.00 dB * | ", "open");
    c.pass(3);
    c.cubase.fader(c.bass, -5);             // he goes on from there
    c.is("Volume Bass -3.00 dB>-5.00 dB | ");
    c.pass(3);
    round([&] { return c.cubase.edit("Quantize", [](C& x) { x.track("Bass")->name = "Bass 2"; }), 1; });
    c.is("");
    c.pass(20);
    c.cubase.edit("His", [](C& x) { x.track("Bass 2")->name = "Bass"; });
    c.is("track renamed Bass | ");
    round([&] { return c.cubase.undo(), c.cubase.undoMix(), 1; });      // the row of his that the client has undone
    c.is("");
    c.is("track renamed Bass undone | Volume Bass -3.00 dB>-5.00 dB undone | ", "r1");
}

void editRows()
{
    ChangesWorld c;
    c.round("[{'kind':'part.create','track':'" + c.track("Keys") + "','name':'Fill','bar':9,'bars':4}]");
    c.is("");
    c.pass(5);
    c.cubase.edit("Delete Events", [](C& x) { x.track("Keys")->parts.erase(x.track("Keys")->parts.begin()); });
    c.pass(1);
    c.cubase.edit("Add Notes", [](C& x) { x.addNote(x.track("Keys")->parts.begin()->first, { 32, 1, 60, 100, 0 }); });
    c.pass(1);
    c.cubase.edit("Remove Tracks", [](C& x) { std::erase_if(x.tracks, [](const C::Track& t) { return t.name == "Bass"; }); });
    c.is("track deleted Bass | part deleted Keys Verse | note added Keys Fill bar 9-12 | ");       // what is gone comes first
    CHECK(c.tell("open")["changes"].items().size() == 3 && c.tell("open")["since"].str() == "open");
    c.cubase.undo();                        // his own change
    c.is("part deleted Keys Verse | track deleted Bass undone | note added Keys Fill bar 9-12 | ");
    c.cubase.undo();
    c.cubase.undo();
    c.cubase.undo();                        // and then ours, as cunductor_history tells
    c.is("track deleted Bass undone | note added Keys Fill undone | part deleted Keys Verse undone | ");
}

void rounds()
{
    ChangesWorld c;
    c.cubase.addInsert(c.bass, 0, "Echo");
    c.pass(40);
    c.round("[{'kind':'mix.set','track':'" + c.track("Bass") + "','volume':'-6 dB'},{'kind':'part.create','track':'" + c.track("Keys") + "','name':'Fill','bar':9,'bars':4},"
            "{'kind':'mix.set','track':'" + c.track("Bass") + "','mute':true},{'kind':'track.rename','track':'" + c.track("Lead") + "','name':'Solo'}]");
    c.is("");
    c.pass(20);
    c.putBack();                            // by Cubase's Undo and by writing the old values
    c.heard();
    CHECK(!c.cubase.channel(c.bass).mute && c.cubase.channel(c.bass).volume == 0 && c.cubase.undone.size() >= 1);
    c.is("Volume Bass -6.00 dB>0.00 dB * | ");
    // His Undo of our fader.
    c.pass(20);
    c.round(c.volume("Bass", "-6 dB"));
    c.pass(20);
    c.cubase.undoMix();
    c.is("Volume Bass 0.00 dB>-6.00 dB undone * | ");
}

// It makes no row and writes nothing, whoever asks and how often.
void reading()
{
    ChangesWorld c;
    c.round(c.volume("Bass", "-6 dB"));
    c.pass(20);
    c.cubase.fader(c.bass, -3);
    c.cubase.edit("Delete Events", [](C& x) { x.track("Keys")->parts.clear(); });
    const size_t rows = c.cubase.rows.size(), mixRows = c.cubase.mixRows.size();
    const int writes = c.cubase.writes;
    CHECK(c.tell()["changes"].items().size() == 2 && c.tell()["changes"].items().size() == 2 && c.tell({}, 2)["changes"].items().size() == 2);
    const Json one = c.tell({}, 1, 1);
    CHECK(one["changes"].items().size() == 1 && one["more"].intOr(0) == 1);
    c.tell("open");
    CHECK(rows == c.cubase.rows.size() && mixRows == c.cubase.mixRows.size() && writes == c.cubase.writes);
}

// His evening of 12-24: Musical Mode switched to and fro, and one event made very loud before it.
void equalOnes()
{
    ChangesWorld c;
    const uint64_t vox = c.cubase.addTrack(C::kAudio, "Vox");
    for (int i = 0; i < 8; ++i) c.cubase.addAudio(vox, i * 4, i * 4 + 4, "loop");
    c.cubase.addPart(c.keys, 16, 32, "Chorus");
    c.cubase.addPart(c.keys, 32, 48, "Bridge");
    c.pass(20);
    c.cubase.edit("Set Volume", [](C& x) { std::next(x.track("Vox")->audio.begin(), 6)->second.volume = 24; });
    for (int i = 0; i < 7; ++i) {
        c.pass(3);
        c.cubase.edit("Toggle Follow Tempo Mode", [](C& x) { for (auto& [id, a] : x.track("Vox")->audio) a.end += a.end - a.start > 3.9 ? -0.5 : 0.5; });
    }
    c.is("audio event volume changed Vox loop bar 7-7 now +24.0 dB | audio event resized 8x7 Vox loop bar 1-8 | ");
    const Json many = c.tell()["changes"].items()[1];
    CHECK(many["title"].str() == "Toggle Follow Tempo Mode" && many["from"].str() < many["at"].str() && many["track_id"].str() == c.track("Vox") && !c.tell().has("more"));

    c.pass(100);
    c.cubase.edit("Mute Events", [](C& x) { x.track("Keys")->parts.begin()->second.muted = true; });
    c.pass(2);
    c.cubase.edit("Mute Events", [](C& x) { std::next(x.track("Keys")->parts.begin())->second.muted = true; });
    c.pass(2);
    c.cubase.edit("Unmute Events", [](C& x) { x.track("Keys")->parts.begin()->second.muted = false; });
    c.pass(2);
    c.cubase.edit("Delete", [](C& x) { x.track("Keys")->parts.erase(std::prev(x.track("Keys")->parts.end())); });
    c.pass(2);
    c.cubase.fader(c.bass, -9);
    c.pass(20);
    c.cubase.fader(vox, 3);
    c.is("Volume Vox 0.00 dB>+3.00 dB | audio event volume changed Vox loop bar 7-7 now +24.0 dB | part deleted Keys Bridge | part unmuted Keys Verse bar 1-4 | part muted 2 Keys Verse,Chorus bar 1-8 | "
         "Volume Bass 0.00 dB>-9.00 dB | audio event resized 8x7 Vox loop bar 1-8 | ");

    // What finds no room is counted: the changes, not the lines.
    const Json few = c.tell({}, 1, 6);
    CHECK(few["changes"].items().size() == 6 && few["more"].intOr(0) == 1 && few["not_shown"].dump() == "{\"audio event resized\":8}");
    c.pass(20);
    c.cubase.undo();                        // the part is there again: nothing that is gone
    c.is("Volume Vox 0.00 dB>+3.00 dB | audio event volume changed Vox loop bar 7-7 now +24.0 dB | part unmuted Keys Verse bar 1-4 | part muted 2 Keys Verse,Chorus bar 1-8 | "
         "Volume Bass 0.00 dB>-9.00 dB | part deleted Keys Bridge undone | audio event resized 8x7 Vox loop bar 1-8 | ");
}

// Two moments are two lines while there is room for them; the knobs of a plug-in are one line when there is not.
void theMomentGrows()
{
    ChangesWorld c;
    for (int i = 0; i < 3; ++i) {
        c.cubase.edit("Mute Events", [](C& x) { x.track("Keys")->parts.begin()->second.muted ^= true; });
        c.pass(300);
        c.cubase.moved({ { 77, c.bass, (unsigned)i + 1, "Serum", "Knob " + std::to_string(i), 0.1, 0.5, "10 %", "50 %", true, true } });
    }
    CHECK(c.tell({}, 1, 25)["changes"].items().size() == 6);
    const Json few = c.tell({}, 1, 2)["changes"];
    CHECK(few.items().size() == 2 && few.items()[0]["what"].str() == "part muted" && few.items()[0]["times"].intOr(0) == 3);
    const Json& knobs = few.items()[1];
    CHECK(knobs["what"].str() == "parameters moved" && knobs["plugin"].str() == "Serum" && knobs["names"].dump() == "[\"Knob 0\",\"Knob 1\",\"Knob 2\"]" && knobs["track"].str() == "Bass" && !knobs.has("old"));
}

void otherProject()
{
    ChangesWorld c;
    const uint64_t first = c.cubase.key;
    c.round("[{'kind':'track.rename','track':'" + c.track("Lead") + "','name':'Solo'}]");
    c.cubase.fader(c.bass, -3);
    const auto asked = c.watch.tell(c.w.desk->rounds(), 1, "", 100);
    c.cubase.openProject("Other");
    c.watch.projectChanged();
    CHECK(c.watch.turn(*asked)->str().empty() && (*c.watch.turn(*asked))["state"].str() == "other_project");
    CHECK(c.tell()["changes"].items().empty() && c.tell()["since"].str() == "open");
    c.cubase.switchTo(first);
    c.cubase.turn();
    c.watch.projectChanged();
    c.pass(5);
    c.is("Volume Bass 0.00 dB>-3.00 dB | ");        // our row is still known, though Cubays does not say so any more
}

void large()
{
    ChangesWorld long_;
    for (int i = 0; i < 300; ++i) long_.cubase.edit("Add Part", [](C& x) { x.addPart(x.track("Keys")->handle, 100, 4, "P"); });
    const Json j = long_.tell("open", 1, 500);
    const auto& all = j["changes"].items();
    CHECK(all.size() == 2 && all.front()["what"].str() == "part added" && all.front()["times"].intOr(0) == 100 && all.back()["what"].str() == "Add Part" && all.back()["times"].intOr(0) == 200);      // the oldest by their title
}

void oldCore()
{
    ChangesWorld c;
    c.cubase.noHistory = true;
    host::stop();
    host::start(host::table());
    c.heard();
    CHECK(!host::changesMissing().empty());
    const auto reply = changes(Request{})();
    CHECK(reply && reply->ok && reply->result["state"].str() == "cannot_tell" && !reply->result["why"].str().empty());
}

void loadedAnew()
{
    ChangesWorld c;
    c.round(c.volume("Bass", "-6 dB"));
    HisChanges second{ host::project, true };
    const Rounds none([](const std::string&) {});
    const auto open = [&] {
        const auto t = second.tell(none, 1, "open", 100);
        std::optional<Json> j;
        while (!(j = second.turn(*t))) {}
        return *j;
    };
    second.projectChanged();                // as at the start of the mod
    c.pass(20);
    c.cubase.fader(c.bass, -3);             // no client has been heard yet
    const Json j = open();
    CHECK(j["changes"].items().size() == 1 && j["not_told"].dump().find("everything before 01:00:0") != std::string::npos);
    c.cubase.openProject("Fresh");          // nothing of ours can be in there
    second.projectChanged();
    c.cubase.edit("Add Track", [](C& x) { x.addTrack(C::kAudio, "New"); });
    CHECK(open()["changes"].items().size() == 1 && open()["not_told"].dump().find("everything") == std::string::npos);
}

void unreadable()
{
    ChangesWorld c;
    c.round(c.volume("Bass", "-6 dB"));
    c.cubase.historyFails = true;
    CHECK(c.tell()["not_told"].items().size() == 2);
}

} // namespace
} // namespace cunductor::requests

void changesTests()
{
    using namespace cunductor::requests;
    faders();
    moved();
    commandsForAClient();
    editRows();
    rounds();
    reading();
    equalOnes();
    theMomentGrows();
    otherProject();
    large();
    oldCore();
    loadedAnew();
    unreadable();
}
