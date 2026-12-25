// What he has changed, told to the client: his hands and ours on the made-up Cubase.
#include "changes_watch.h"
#include "chain_world.h"
#include "changes_lines.h"
#include "cunductor/render_folder.h"
#include "cunductor/song_jobs.h"
#include "cunductor/what_changed.h"
#include "list.h"

namespace cunductor::requests {
namespace {

using C = host::FakeCubase;

struct ChangesWorld : ChainWorld {
    uint64_t bass = cubase.addTrack(C::kAudio, "Bass"), keys = cubase.addTrack(C::kMidi, "Keys");
    uint64_t verse = cubase.addPart(keys, 0, 16, "Verse");
    uint64_t lead = instrument("Lead", "Vital", vital("Init", 60), "Init");
    int due = -1;
    bool may = true;
    ChangeWatch watch{ { [this] { return w.now; }, host::project, [this](int ms) { due = ms; }, [this] { return may; } } };
    int turns = 0;

    ChangesWorld() { idle(); }
    // Nobody waits: the pass of the background.
    void idle()
    {
        heard();
        for (int i = 0; i < 2000 && due >= 0; ++i) {
            w.now += std::exchange(due, -1);
            watch.tick();
        }
        w.now += 3000;
    }
    int heard(uint32_t process = 1, bool over = false) { return watch.heard(w.desk->rounds(), process, over); }
    // A round of ours, over when it returns; the timer of the watch runs too.
    void round(const std::string& steps)
    {
        run(steps);
        CHECK(result()["state"].str() == "done");
        w.finish();
        heard(1, true);
        pass(4);
        idle();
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
        turns = 0;
        for (std::optional<Json> j; t;) {
            ++turns;
            if ((j = watch.turn(*t))) return *j;
        }
        return {};
    }
    // "Volume Bass -6.00 dB>-3.00 dB | "
    std::string told(const std::string& since = {})
    {
        std::string s;
        const Json j = tell(since);
        for (const Json& c : j["changes"].items()) {
            s += c["what"].str();
            for (const char* member : { "track", "plugin", "name", "part" })
                if (c.has(member)) s += ' ' + c[member].str();
            for (const Json& t : c["tracks"].items()) s += ' ' + t.str();
            if (c.has("old") || c.has("new")) s += ' ' + c["old"].str() + '>' + c["new"].str();
            if (c["undone"].boolOr(false)) s += " undone";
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
    c.is("");                               // ours is not his
    CHECK(c.heard() == 0);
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
    c.round(c.volume("Bass", "-4 dB"));     // ours after his, and the client had not asked: his is counted and told, once
    CHECK(c.heard() == 1);
    c.is("Volume Bass -6.00 dB>-9.00 dB | ");
    CHECK(c.heard() == 0);
    c.is("");
    c.is("Volume Bass -6.00 dB>-9.00 dB | ", "r1");
    c.round("[{'kind':'mix.set','track':'" + c.track("Bass") + "','pan':'L20'}]");      // to Cubase a parameter of its panner
    // The panner of a send follows the channel's: a second value of the same write, ours too.
    c.cubase.moved({ { 901, c.cubase.channelOf(c.bass), 4, "Standard Panner", "Left-Right", 0.5, 0.4, "C", "L20", true, true } });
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
    c.is("");
    c.pass(20);
    c.cubase.fader(c.bass, -3);
    c.is("Volume Bass -9.00 dB>-6.00 dB | ");
}

// What one of Cubase's own commands does for a client is not his, wherever it leaves it.
void commandsForAClient()
{
    ChangesWorld c;
    const auto round = [&](std::function<int()> does) {
        c.cubase.addCommand({ "Edit", "It", "", "", "", std::move(does) });
        c.round("[{'kind':'command.run','command':'Edit/It'}]");
        c.cubase.commands.pop_back();
    };
    round([&] { return c.cubase.fader(c.bass, -3), c.cubase.channel(c.bass).mute = true, 1; });
    c.is("");
    c.pass(3);
    c.cubase.fader(c.bass, -5);             // he goes on from there
    c.is("Volume Bass -3.00 dB>-5.00 dB | ");
    round([&] { return c.cubase.edit("Quantize", [](C& x) { x.track("Bass")->name = "Bass 2"; }), 1; });
    c.is("");
    c.pass(20);
    c.cubase.edit("His", [](C& x) { x.track("Bass 2")->name = "Bass"; });
    c.is("track renamed Bass | ");
    round([&] { return c.cubase.undo(), c.cubase.undoMix(), 1; });      // the row of his that the client has undone
    c.is("");
    c.cubase.channel(c.bass).mute = false;
    c.is("mute Bass 2 On>Off | ");
}

void withoutARow()
{
    ChangesWorld c;
    c.round("[{'kind':'mix.set','track':'" + c.track("Bass") + "','mute':true}]");
    c.is("");
    c.cubase.channel(c.lead).mute = true;
    c.cubase.channel(c.keys).volume = 90;
    c.is("mute Lead Off>On | volume Keys 0>90 | ");
    c.cubase.channel(c.bass).mute = false;  // he takes ours back by hand
    c.cubase.channel(c.keys).solo = true;
    c.is("solo Keys Off>On | mute Bass On>Off | mute Lead Off>On | volume Keys 0>90 | ");
    c.cubase.channel(c.keys).solo = false;
    c.cubase.channel(c.lead).mute = false;
    c.is("mute Bass On>Off | volume Keys 0>90 | ");
    // A whole group at once.
    for (uint64_t t : { c.bass, c.keys, c.lead }) c.cubase.channel(t).mute = true;
    c.pass(3);
    c.is("mute Keys Lead Off>On | volume Keys 0>90 | ");
    c.cubase.channel(c.keys).mute = false;  // one of them again
    c.is("mute Lead Off>On | volume Keys 0>90 | ");
}

// A listening has solos of its own on while it renders, and the client asks after it all the time.
void whileListening()
{
    ChangesWorld c;
    c.round(c.volume("Bass", "-6 dB"));
    c.cubase.jobTurns = 1000;
    host::Outcome refused;
    const host::SongJobRef job = host::render(0, 16, { c.bass, c.lead }, host::newRenderPath(), refused);
    CHECK(job && c.cubase.channel(c.lead).solo);
    c.pass(5);
    CHECK(c.heard() == 0);
    c.is("");
    const uint64_t fresh = c.cubase.addTrack(C::kAudio, "Fresh");       // read for the first time meanwhile
    c.cubase.channel(fresh).solo = true;
    c.is("");
    c.cubase.channel(fresh).solo = false;
    c.cubase.channel(c.keys).mute = true;       // his, meanwhile
    c.cubase.jobLeft = 1;
    c.cubase.turn();
    CHECK(job->done && !c.cubase.channel(c.lead).solo);
    c.pass(5);
    c.is("mute Keys Off>On | ");
    c.cubase.channel(c.lead).solo = true;
    c.is("solo Lead Off>On | mute Keys Off>On | ");
}

// Cubase has no row for the map of a track: only a row of ours, and our own put back is none of his doing.
void expressionMaps()
{
    ChangesWorld c;
    c.cubase.maps = { { "Strings", {} }, { "Brass", {} } };
    c.round("[{'kind':'expression_map.set','track':'" + c.track("Keys") + "','map':'Strings'}]");
    c.is("");
    c.putBack();                            // by Cubase's Undo
    CHECK(c.cubase.track(c.keys)->map.empty());
    c.is("");
    c.round("[{'kind':'expression_map.set','track':'" + c.track("Keys") + "','map':'Strings'}]");
    c.cubase.undo();                        // his own
    c.pass(3);
    c.is("expression map Keys Strings>none | undid your change | ");
    c.cubase.track(c.keys)->map = "Brass";
    c.is("expression map Keys Strings>Brass | undid your change | ");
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
    c.is("track deleted Bass | note added Keys Fill | part deleted Keys Verse | ");
    CHECK(c.tell("open")["changes"].items().size() == 3 && c.tell("open")["since"].str() == "open");
    c.cubase.undo();                        // his own change
    c.is("track deleted Bass undone | note added Keys Fill | part deleted Keys Verse | ");
    c.cubase.undo();
    c.cubase.undo();
    c.cubase.undo();                        // and then ours
    const std::string all = c.told();
    CHECK(all.find("undid your change") != std::string::npos && all.find("part deleted Keys Verse undone") != std::string::npos);
    if (all.find("undid your change") == std::string::npos) printf("  %s\n", all.c_str());
}

void soundsAndInstruments()
{
    ChangesWorld c;
    c.cubase.installed.push_back({ "ID Clock", "Clock Synth", "Maker", "Synth", true });
    const uint64_t odd = c.instrument("Odd", "Clock Synth", "x");
    const uint64_t slow = c.instrument("Slow", "Retrologue", "x");
    c.cubase.device(slow)->readMs = 400;
    c.pass(60);
    c.round(c.volume("Bass", "-6 dB"));
    c.is("");
    C::Device& d = *c.cubase.device(c.lead);
    d.state = ChainWorld::vital("Warm Bass", 40);
    d.preset = "Warm Bass";
    c.is("sound Lead Vital Init>Warm Bass | ");
    d.state += " ";                         // it writes something else by itself, as after a playback or with another tempo
    c.is("sound Lead Vital Init>Warm Bass | ");
    const Json j = c.tell();
    const std::string untold = j["not_told"].dump();
    CHECK(untold.find("Clock Synth") == std::string::npos && untold.find("Retrologue: too slow to compare") != std::string::npos);
    const int read = c.cubase.device(slow)->prints;
    c.tell();
    CHECK(read == 1 && c.cubase.device(slow)->prints == read);
    c.cubase.playing = true;
    d.preset = "Glass";
    d.state += "x";
    c.is("sound Lead Vital Init>Warm Bass | ");
    CHECK(c.tell()["not_told"].dump().find("while Cubase plays") != std::string::npos);
    c.cubase.playing = false;
    c.is("sound Lead Vital Init>Glass | ");
    // Ours: a sound through a task, and what it makes of its settings afterwards.
    c.round("[{'kind':'sound.set','track':'" + c.track("Lead") + "','sound':'" + c.soundIdOf("Warm Bass") + "'}]");
    c.is("");
    d.state = ChainWorld::vital("Glass", 41);
    d.preset = "Glass";
    c.is("sound Lead Vital Warm Bass>Glass | ");
    // He puts another instrument there.
    c.cubase.device(odd)->name = "Retrologue";
    c.is("instrument Odd Clock Synth>Retrologue | sound Lead Vital Warm Bass>Glass | ");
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
    c.is("");
    c.is("", "open");
    // The same with something of his on top: then each goes back with a row of its own.
    c.pass(20);
    c.round("[{'kind':'part.create','track':'" + c.track("Keys") + "','name':'Fill','bar':9,'bars':4}]");
    c.pass(20);
    c.his();
    c.putBack();
    c.is("His | ");
    // His Undo of our fader.
    c.pass(20);
    c.round(c.volume("Bass", "-6 dB"));
    c.pass(20);
    c.cubase.undoMix();
    c.is("undid your change | ");
}

void counting()
{
    ChangesWorld c;
    c.round(c.volume("Bass", "-6 dB"));
    CHECK(c.heard() == 0);
    c.pass(20);
    c.cubase.fader(c.bass, -3);
    c.cubase.edit("Delete Events", [](C& x) { x.track("Keys")->parts.clear(); });
    CHECK(c.heard() == 2 && c.heard() == 2);
    c.pass(20);
    c.cubase.channel(c.lead).mute = true;   // no row, and yet in the first answer after it
    CHECK(c.heard() == 3 && c.heard(2) == 0);       // another conversation has not missed anything
    CHECK(c.tell()["changes"].items().size() == 3);
    CHECK(c.heard() == 0);
    CHECK(c.tell()["changes"].items().size() == 3);  // asked again, it is told again
    const Json two = c.tell({}, 1, 2);
    CHECK(two["changes"].items().size() == 2 && two["more"].intOr(0) == 1);
    // Reading it makes no row and writes nothing.
    const size_t rows = c.cubase.rows.size(), mixRows = c.cubase.mixRows.size();
    const int writes = c.cubase.writes;
    c.tell("open");
    CHECK(rows == c.cubase.rows.size() && mixRows == c.cubase.mixRows.size() && writes == c.cubase.writes);
    // A menu is open: the pass waits.
    c.pass(40);
    c.may = false;
    c.heard();
    const int asked = c.cubase.valuesAsked;
    c.due = -1;
    c.watch.tick();
    CHECK(c.due > 0 && c.cubase.valuesAsked == asked);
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
    CHECK(c.heard() == 0 && c.tell()["changes"].items().empty() && c.tell()["since"].str() == "open");
    c.cubase.switchTo(first);
    c.cubase.turn();
    c.watch.projectChanged();
    C::Device& d = *c.cubase.device(c.cubase.track("Solo")->handle);
    c.pass(5);
    c.is("Volume Bass 0.00 dB>-3.00 dB | ");        // our row is still known, though Cubays does not say so any more
    d.preset = "Glass";
    c.is("sound Solo Vital Init>Glass | Volume Bass 0.00 dB>-3.00 dB | ");
    // Away right after the write, before the client has heard anything.
    c.pass(20);
    c.run("[{'kind':'track.rename','track':'" + c.track("Solo") + "','name':'Lead'}]");
    c.cubase.openProject("Third");
    c.watch.projectChanged();
    c.cubase.switchTo(first);
    c.cubase.turn();
    c.watch.projectChanged();
    c.is("sound Solo Vital Init>Glass | Volume Bass 0.00 dB>-3.00 dB | ", "open");
}

void large()
{
    ChangesWorld c;
    for (int i = 0; i < 172; ++i) c.cubase.addTrack(C::kAudio, "Track " + std::to_string(i));
    c.pass(40);
    c.round(c.volume("Bass", "-6 dB"));
    c.cubase.channel(c.cubase.track("Track 100")->handle).mute = true;
    c.cubase.valueMs = 4;                   // as measured in a real project
    const auto t = c.watch.tell(c.w.desk->rounds(), 1, "", 100);
    int turns = 0, most = 0;
    for (std::optional<Json> j; !j; ++turns) {
        const int before = c.cubase.valuesAsked;
        j = c.watch.turn(*t);
        most = std::max(most, c.cubase.valuesAsked - before);
        if (j) CHECK((*j)["changes"].items().size() == 1 && (*j)["changes"].items()[0]["track"].str() == "Track 100");
    }
    CHECK(turns > 80 && most <= 2);
    if (turns <= 80 || most > 2) printf("  %d turns, %d values in one\n", turns, most);

    ChangesWorld long_;
    for (int i = 0; i < 300; ++i) long_.cubase.edit("Add Part", [](C& x) { x.addPart(x.track("Keys")->handle, 100, 4, "P"); });
    const Json j = long_.tell("open", 1, 500);
    const auto& all = j["changes"].items();
    CHECK(all.size() == 300 && all.front()["what"].str() == "part added" && all.back()["what"].str() == "Add Part");       // the oldest by their title
}

void oldCore()
{
    ChangesWorld c;
    c.cubase.noHistory = true;
    host::stop();
    host::start(host::table());
    CHECK(!host::changesMissing().empty() && c.heard() == 0);
    const auto reply = changes(Request{})();
    CHECK(reply && reply->ok && reply->result["state"].str() == "cannot_tell" && !reply->result["why"].str().empty());
}

void loadedAnew()
{
    ChangesWorld c;
    c.round(c.volume("Bass", "-6 dB"));
    ChangeWatch second{ { [&c] { return c.w.now; }, host::project, [](int) {}, [] { return true; }, true } };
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
    CHECK(j["changes"].items().size() == 1 && j["not_told"].dump().find("everything before 01:00:04") != std::string::npos);
    c.cubase.openProject("Fresh");          // nothing of ours can be in there
    second.projectChanged();
    c.cubase.edit("Add Track", [](C& x) { x.addTrack(C::kAudio, "New"); });
    CHECK(open()["changes"].items().size() == 1 && open()["not_told"].dump().find("everything") == std::string::npos);
}

// Switched off and on while a round of ours is open.
void switchedOff()
{
    ChangesWorld c;
    c.run(c.volume("Bass", "-6 dB"));
    CHECK(c.w.desk->rounds().all().front().open && c.heard() == 0);
    c.pass(5);
    c.cubase.fader(c.bass, -3);
    c.pass(5);
    CHECK(c.heard() == 1);
    c.watch.setOn(false);
    const int prints = c.cubase.device(c.lead)->prints;
    c.due = -1;
    c.pass(40);
    CHECK(c.heard() == 0 && c.heard(1, true) == 0 && c.due < 0);
    c.cubase.channel(c.bass).mute = true;
    c.watch.tick();
    c.is("Volume Bass -6.00 dB>-3.00 dB | ");       // asked, it says what the histories have
    CHECK(c.tell()["not_told"].dump().find("does not want them watched") != std::string::npos && c.cubase.device(c.lead)->prints == prints);
    c.w.finish();
    c.round("[{'kind':'mix.set','track':'" + c.track("Bass") + "','pan':'L20'}]");
    c.is("");                                       // ours is ours here too
    CHECK(c.heard() == 0 && c.due < 0);

    c.watch.setOn(true);
    c.idle();
    c.is("");                                       // the mute was before
    c.cubase.channel(c.keys).mute = true;
    c.pass(5);
    CHECK(c.heard() == 1);
    c.is("mute Keys Off>On | ");
}

void unreadable()
{
    ChangesWorld c;
    c.round(c.volume("Bass", "-6 dB"));
    c.cubase.historyFails = true;
    CHECK(c.tell()["not_told"].items().size() >= 2);
}

} // namespace
} // namespace cunductor::requests

void changesTests()
{
    using namespace cunductor::requests;
    faders();
    moved();
    commandsForAClient();
    withoutARow();
    whileListening();
    expressionMaps();
    editRows();
    soundsAndInstruments();
    rounds();
    counting();
    otherProject();
    large();
    oldCore();
    loadedAnew();
    switchedOff();
    unreadable();
}
