// What has a frame in the project window: what the last round has written, until something ends that.
#include <algorithm>
#include <cmath>
#include <set>

#include "chain_world.h"
#include "cunductor/audio_event.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

// "Keys" with a synth, a verse (bars 1 to 4) and a chorus (5 to 8), "Bass" with a line and a synth, "Vox" with an insert, a take (bars 3 to 6)
// and a clap that touches it.
struct Song : ChainWorld {
    uint64_t keys, bass, vox, hall, pad, verse, chorus, line, take, clap;
    Song()
    {
        kind("Echo").sideChain = true;
        keys = instrument("Keys", "Vital", vital("Init", 60));
        bass = cubase.addTrack(C::kMidi, "Bass");
        vox = cubase.addTrack(C::kAudio, "Vox");
        hall = cubase.addTrack(C::kFx, "Hall");
        pad = cubase.addTrack(C::kAudio, "Pad");
        cubase.addInsert(vox, 0, "Echo");
        verse = cubase.addPart(keys, 0, 16, "Verse");
        chorus = cubase.addPart(keys, 16, 32, "Chorus");
        line = cubase.addPart(bass, 0, 16, "Line");
        for (const uint64_t p : { verse, chorus, line })
            for (int i = 0; i < 4; ++i) cubase.addNote(p, { cubase.part(p)->start + i, 1, 60 + i, 100, 0 });
        take = cubase.addAudio(vox, 8, 24, "Take");
        clap = cubase.addAudio(vox, 24, 32, "Clap");
        cubase.audio(clap)->clip = cubase.audio(take)->clip = 30;
        cubase.audio(clap)->offset = 2;
    }
    std::string on(const char* name) { return "'track':'" + track(name) + "'"; }
    static std::string p(uint64_t part) { return "'part':'" + host::partId(part) + "'"; }
    static std::string e(uint64_t event) { return "'event':'" + host::eventId(event) + "'"; }
    std::string echo() { return "'plugin':'" + pluginIdOf(vox, 0) + "'"; }

    // "Keys | Vox / Verse 0-16": the rows from the top, and what lies on the tracks with its place.
    std::string framed()
    {
        const auto has = [](const std::vector<uint64_t>& all, uint64_t id) { return std::find(all.begin(), all.end(), id) != all.end(); };
        const auto put = [](std::string& all, const std::string& one) { all += (all.empty() ? "" : " | ") + one; };
        std::string rows, on;
        for (const C::Track& t : cubase.tracks) {
            if (has(cubase.framedTracks, t.handle)) put(rows, t.name);
            const auto place = [](double a, double b) { return ' ' + std::to_string(std::lround(a)) + '-' + std::to_string(std::lround(b)); };
            for (const auto& [id, part] : t.parts)
                if (has(cubase.framedEvents, id)) put(on, part.name + place(part.start, part.end));
            for (const auto& [id, a] : t.audio)
                if (has(cubase.framedEvents, id)) put(on, host::readEvent(id)->name + place(a.start, a.end));
        }
        return rows + " / " + on;
    }
    bool nothing() { return cubase.framedTracks.empty() && cubase.framedEvents.empty(); }

    // One task has these framed, and with Put back none of it.
    void is(const std::string& steps, const std::string& then)
    {
        run("[" + steps + "]");
        settle();
        CHECK(framed() == then && w.windowState() == TaskState::Done);
        if (framed() != then || w.windowState() != TaskState::Done) told(steps, "is");
        putBack();
        CHECK(nothing() && w.windowState() == TaskState::PutBack);
        if (!nothing() || w.windowState() != TaskState::PutBack) told(steps, "back");
        settle();
        w.finish();
        cubase.rows.clear(), cubase.undone.clear();
    }
    void told(const std::string& steps, const char* what)
    {
        if (!marksOnly) printf("  %s\n  %s \"%s\"\n  %s\n", steps.c_str(), what, framed().c_str(), result().dump().c_str());
    }
    void volume(const char* name, const char* to) { run("[{'kind':'mix.set'," + on(name) + ",'volume':'" + to + "'}]"); }
};

void tracks()
{
    Song s;
    s.is("{'kind':'mix.set'," + s.on("Vox") + ",'volume':'-6'}", "Vox / ");
    s.is("{'kind':'mix.set'," + s.on("Vox") + ",'mute':true},{'kind':'mix.set'," + s.on("Keys") + ",'pan':'L20'}", "Keys | Vox / ");
    s.is("{'kind':'track.rename'," + s.on("Bass") + ",'name':'Low'}", "Low / ");
    s.is("{'kind':'track.colour'," + s.on("Bass") + ",'colour':'#4060C0'}", "Bass / ");
    s.is("{'kind':'track.move'," + s.on("Pad") + ",'above':'" + s.track("Keys") + "'}", "Pad / ");
    s.is("{'kind':'send.set'," + s.on("Vox") + ",'to':'Hall','level':'-12 dB'}", "Vox / ");            // not where it goes to
    s.is("{'kind':'eq.set'," + s.on("Pad") + ",'band':2,'on':true,'gain':'-3'}", "Pad / ");
    s.is("{'kind':'pre.set'," + s.on("Pad") + ",'low_cut':'90'}", "Pad / ");
    s.is("{'kind':'insert.add'," + s.on("Pad") + ",'effect':'Echo'}", "Pad / ");
    s.is("{'kind':'insert.bypass'," + s.echo() + ",'bypass':true}", "Vox / ");
    s.is("{'kind':'insert.switch'," + s.echo() + ",'on':false}", "Vox / ");
    s.is("{'kind':'insert.move'," + s.echo() + ",'slot':3}", "Vox / ");
    s.is("{'kind':'insert.replace'," + s.echo() + ",'effect':'Plain EQ'}", "Vox / ");
    s.is("{'kind':'insert.remove'," + s.echo() + "}", "Vox / ");
    s.is("{'kind':'side_chain.set'," + s.echo() + ",'from':['" + s.track("Pad") + "']}", "Vox | Pad / ");
    s.is("{'kind':'parameter.set'," + s.echo() + ",'parameter':7,'to':'60'}", "Vox / ");
    s.is("{'kind':'sound.set'," + s.on("Keys") + ",'sound':'" + s.soundIdOf("Glass") + "'}", "Keys / ");
    s.is("{'kind':'midi_out.set'," + s.on("Bass") + ",'to':'Keyboard DAW'}", "Bass / ");
    s.is("{'kind':'automation.write'," + s.on("Vox") + ",'value':'volume','points':[[1,1,-6],[3,1,0]]}", "Vox / ");
    s.is("{'kind':'automation.write'," + s.echo() + ",'parameter':7,'points':[[1,1,0.2],[3,1,0.8]]}", "Vox / ");
    s.is("{'kind':'version.create'," + s.on("Bass") + ",'copy':true}", "Bass / ");
    s.run("[{'kind':'version.create'," + s.on("Bass") + ",'copy':true}]");
    s.w.finish();
    s.cubase.rows.clear();
    s.is("{'kind':'version.rename'," + s.on("Bass") + ",'name':'Second'}", "Bass / ");
    s.cubase.channel(s.vox).volume = -3;
    const std::string copy = "{'kind':'channel.copy','from':'" + s.track("Vox") + "','to':['" + s.track("Pad") + "'";
    s.is(copy + "],'what':['inserts']}", "Pad / ");
    s.is(copy + "],'what':['volume','inserts']}", "Pad / ");
    s.is(copy + ",'" + s.track("Hall") + "'],'what':['inserts']}", "Hall | Pad / ");
    s.run("[{'kind':'eq.set'," + s.on("Vox") + ",'band':2,'on':true,'gain':'-3'},{'kind':'pre.set'," + s.on("Vox") + ",'low_cut':'90'}]");
    s.w.finish();
    s.cubase.rows.clear();
    s.is(copy + "],'what':['eq']}", "Pad / ");
    s.is(copy + "],'what':['pre']}", "Pad / ");
}

void whatLiesOnThem()
{
    Song s;
    const std::string note = "'notes':[[60,1,1,1,100]]";
    s.is("{'kind':'notes.write'," + s.p(s.verse) + "," + note + "}", " / Verse 0-16");
    s.is("{'kind':'notes.change'," + s.p(s.line) + ",'transpose':12}", " / Line 0-16");
    s.is("{'kind':'notes.delete'," + s.p(s.line) + ",'lowest':63}", " / Line 0-16");
    s.is("{'kind':'controllers.write'," + s.p(s.line) + ",'controller':1,'points':[[1,1,0],[3,1,90]]}", " / Line 0-16");
    s.is("{'kind':'part.create'," + s.on("Bass") + ",'bar':9,'bars':2,'name':'New'}", " / New 32-40");
    s.is("{'kind':'part.copy'," + s.p(s.verse) + ",'bar':9,'times':2}", " / Verse 32-48 | Verse 48-64");           // not the one that is copied
    s.is("{'kind':'part.move'," + s.p(s.line) + ",'bar':5}", " / Line 16-32");
    s.is("{'kind':'part.rename'," + s.p(s.line) + ",'name':'Low'}", " / Low 0-16");
    s.is("{'kind':'part.mute'," + s.p(s.line) + ",'mute':true}", " / Line 0-16");
    s.is("{'kind':'part.split'," + s.p(s.line) + ",'bar':3}", " / Line 0-8 | Line 8-16");
    s.is("{'kind':'part.glue','parts':['" + host::partId(s.verse) + "','" + host::partId(s.chorus) + "']}", " / Verse 0-32");
    s.is("{'kind':'audio.change'," + s.e(s.take) + ",'volume':'-3'}", " / Take 8-24");
    s.is("{'kind':'audio.move'," + s.e(s.clap) + ",'bar':10}", " / Clap 36-44");
    s.is("{'kind':'audio.cut'," + s.e(s.take) + ",'bar':5}", " / Take 8-16 | Take 16-24");
    s.is("{'kind':'audio.copy'," + s.e(s.take) + ",'bar':10}", " / Take 36-52");
    s.is("{'kind':'audio.glue','events':['" + host::eventId(s.take) + "','" + host::eventId(s.clap) + "']}", " / Take 8-32");
}

// A new track is a row, and what is put on it is framed too. What goes has nothing to frame, nor has what is on no track.
void newAndGone()
{
    Song s;
    s.is("{'kind':'track.create','type':'midi','name':'Lead','as':'$l'},{'kind':'part.create','track':'$l','bar':1,'bars':2,'name':'Hook','as':'$h'},{'kind':'notes.write','part':'$h','notes':[[60,1,1,1,100]]}",
         "Lead / Hook 0-8");
    s.is("{'kind':'part.delete'," + s.p(s.line) + "}", " / ");
    s.is("{'kind':'audio.delete'," + s.e(s.take) + "}", " / ");
    s.is("{'kind':'tempo.set','bpm':90}", " / ");
    s.is("{'kind':'marker.create','bar':3,'name':'Here'}", " / ");
    s.is("{'kind':'notes.write'," + s.p(s.line) + ",'notes':[[60,1,1,1,100]]},{'kind':'part.delete'," + s.p(s.verse) + "}", " / Line 0-16");
}

// All that lies behind only moves along: every track framed would say nothing.
void bars()
{
    Song s;
    s.is("{'kind':'bars.insert','bar':3,'bars':2}", " / ");
    s.is("{'kind':'bars.remove','from_bar':2,'to_bar':2}", " / ");
    s.is("{'kind':'bars.insert','bar':3,'bars':2,'tracks':['" + s.track("Bass") + "']}", "Bass / ");
    s.is("{'kind':'bars.copy','from_bar':1,'to_bar':4,'bar':9}", " / Verse 32-48 | Line 32-48 | Take 40-48");
    s.is("{'kind':'bars.copy','from_bar':1,'to_bar':4,'bar':2,'over':true,'tracks':['" + s.track("Bass") + "']}", " / Line 4-20");
}

// Several tasks of one round together; the next round begins anew. What only reads marks nothing.
void rounds()
{
    Song s;
    s.w.goesOn = true;
    s.volume("Vox", "-6");
    s.run("[{'kind':'notes.write'," + s.p(s.line) + ",'notes':[[60,1,1,1,100]]}]");
    CHECK(s.framed() == "Vox / Line 0-16" && s.w.view.marks);
    const int framings = s.cubase.framings;
    s.volume("Vox", "-7");                      // it has its frame already
    CHECK(s.cubase.framings == framings);
    s.w.finish();
    s.later();
    CHECK(s.framed() == "Vox / Line 0-16");     // the round is over, and he looks at it

    s.propose("[{'kind':'mix.set'," + s.on("Keys") + ",'volume':'-6'}]");
    CHECK(s.framed() == "Vox / Line 0-16");     // it has not begun to write
    s.w.click();
    CHECK(s.framed() == "Keys / ");
    s.w.finish();
    CHECK(s.refused("[{'kind':'mix.set'," + s.on("Keys") + ",'volume':'-6'}]").starts_with("no_change") && s.framed() == "Keys / ");

    // An older round goes back: this one stays as it is. Then it goes back itself, and the older one has none again.
    const uint64_t newer = s.w.round;
    s.w.round = newer - 1;
    s.w.goesOn = false;
    s.settle();
    CHECK(s.w.press("Put back"));
    s.w.run();
    CHECK(s.framed() == "Keys / " || s.nothing());      // Cubase's Undo may take the newer one along
}

// What did not get into the project has no frame, and what of it did has one.
void halfDone()
{
    Song s;
    s.propose("[{'kind':'mix.set'," + s.on("Vox") + ",'volume':'-6'},{'kind':'mix.set'," + s.on("Pad") + ",'volume':'-6'}]");
    s.cubase.channel(s.pad).volume = -20;       // his, before it begins
    s.w.click();
    CHECK(s.w.windowState() != TaskState::Done && s.framed().find("Pad") == std::string::npos);
}

// His Undo and Redo, with the panel closed too; whatever else he does leaves the frames.
void his()
{
    Song s;
    s.run("[{'kind':'notes.write'," + s.p(s.line) + ",'notes':[[60,1,1,1,100]]}]");
    s.w.finish();
    s.w.isUp = false;
    CHECK(s.w.due > 0);
    s.cubase.edit("Name", [](C& c) { c.track("Vox")->name = "Lead"; });
    s.later();
    CHECK(s.framed() == " / Line 0-16");
    s.cubase.edit("Move", [](C& c) { for (auto& [id, p] : c.track("Bass")->parts) p.start += 16, p.end += 16; });
    s.later();
    CHECK(s.framed() == " / Line 16-32");
    s.cubase.undo(), s.cubase.undo(), s.cubase.undo();
    s.w.going = World::held();                  // Cubase is in the middle of something: a second later then
    s.later();
    CHECK(s.framed() == " / Line 0-16");
    s.w.going.clear();
    s.later();
    CHECK(s.nothing() && s.w.due > 0);
    s.cubase.redo();
    s.later();
    CHECK(s.framed() == " / Line 0-16");

    const int read = s.w.rowsRead;              // nothing new: the rows are not looked through
    s.later(), s.later();
    CHECK(s.w.rowsRead == read);
    s.cubase.historyFails = true;               // it cannot be asked in the cheap way
    s.later();
    s.cubase.undo();
    s.later();
    CHECK(s.w.rowsRead > read && s.nothing());
}

// "Clear highlights": they stay away, but the next task of the same round has its own.
void cleared()
{
    Song s;
    s.w.goesOn = true;
    s.volume("Vox", "-6");
    s.w.desk->clearMarks();
    CHECK(s.nothing() && !s.w.view.marks);
    s.later();
    CHECK(s.nothing());
    s.volume("Keys", "-6");
    CHECK(s.framed() == "Keys / " && s.w.view.marks);
    s.propose("[{'kind':'mix.set'," + s.on("Pad") + ",'volume':'-6'}]");
    s.w.desk->clearMarks();                     // while one waits: that has written nothing yet
    CHECK(s.nothing());
    s.w.click();
    CHECK(s.framed() == "Pad / ");
}

// The switch on the Settings page works on what is there at once.
void switchedOff()
{
    Song s;
    s.volume("Vox", "-6");
    host::onMarksWanted([] { g_song->w.desk->marksChanged(); });
    s.cubase.setMarksWanted(false);
    CHECK(s.nothing() && !s.w.view.marks);
    s.volume("Keys", "-6");
    CHECK(s.nothing());
    s.cubase.setMarksWanted(true);
    CHECK(s.framed() == "Keys / ");
}

void otherProject()
{
    Song s;
    const uint64_t song = s.cubase.key;
    s.volume("Vox", "-6");
    s.w.finish();
    s.cubase.openProject("Other");
    s.later();
    CHECK(s.nothing() && !s.w.view.marks);
    s.cubase.switchTo(song);
    s.later(), s.later();
    CHECK(s.nothing());
    s.volume("Pad", "-6");
    CHECK(s.framed() == "Pad / ");
    s.w.finish();
    s.cubase.closeProject();
    CHECK(s.nothing());
}

// An older core, or a Cubase it does not know: no frame, no button, no word about it, and nobody looks every second.
void withoutTheService()
{
    Song s;
    s.cubase.noMarks = true;
    s.volume("Vox", "-6");
    s.w.finish();
    s.w.isUp = false;
    for (int left = 5; left > 0; --left) {
        CHECK(s.w.view.graceSeconds == left && s.w.due == 1000 && !s.cubase.framings);
        s.later();
    }
    CHECK(s.w.view.graceSeconds == 0);
    CHECK(!s.cubase.framings && !s.w.view.marks && s.w.due < 0 && s.w.log.find("mark") == std::string::npos && s.w.log.find("frame") == std::string::npos);
    s.w.desk->clearMarks();
    CHECK(!s.cubase.framings);
}

// A click on a round selects its tracks and scrolls to the first from the top; it arms none of them.
void shown()
{
    Song s;
    s.w.goesOn = true;
    s.volume("Pad", "-6");
    s.run("[{'kind':'notes.write'," + s.p(s.line) + ",'notes':[[60,1,1,1,100]]}]");
    s.w.desk->clearMarks();                     // that is another matter
    s.w.desk->showTracks(s.w.round);
    CHECK((s.cubase.chosenTracks == std::vector<uint64_t>{ s.bass, s.pad }) && s.cubase.scrolledTo == s.bass && s.cubase.armedTracks.empty());

    s.cubase.chosenTracks.clear();
    s.propose("[{'kind':'mix.set'," + s.on("Keys") + ",'volume':'-6'}]");
    s.w.desk->showTracks(s.w.round);            // not while something is on
    CHECK(s.cubase.chosenTracks.empty());
    s.w.press("Stop");
    s.cubase.openProject("Other");
    s.later();
    s.w.desk->showTracks(s.w.round);
    CHECK(s.cubase.chosenTracks.empty());
}

} // namespace

// A new kind of step that does not say what it touches would have no frame, and nobody would notice. Those that are named here
// have nothing on a track that could have one: what they write goes, or it lies on no track.
void everyKindIsFramed()
{
    static const std::set<std::string> kNothing = { "part.delete", "track.delete", "audio.delete", "audio.render", "audio.keep", "audio.export", "tempo.set", "tempo.write", "signature.set",
                                                    "chords.write", "marker.create", "marker.change", "marker.delete", "arranger.create", "arranger.change",
                                                    "arranger.delete" };
    static const std::set<std::string> kSometimes = { "bars.insert", "bars.remove" };        // of the whole song: all that lies behind only moves along
    for (const std::string& kind : stepKinds()) {
        const Named n = g_named[kind];
        const bool right = kNothing.contains(kind) ? !n.things : n.things && (!n.nothing || kSometimes.contains(kind));
        CHECK(right);
        if (!right && !marksOnly) printf("  %s: %d steps say what they touch, %d do not\n", kind.c_str(), n.things, n.nothing);
    }
}

void framedTests()
{
    tracks();
    whatLiesOnThem();
    newAndGone();
    bars();
    rounds();
    halfDone();
    his();
    cleared();
    switchedOff();
    otherProject();
    withoutTheService();
    shown();
}
