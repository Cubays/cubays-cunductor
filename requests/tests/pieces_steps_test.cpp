// part.split, part.glue, audio.glue, shared copies, and the bars.* steps on the made-up Cubase. What cannot be written again goes back
// by Cubase's Undo only.
#include <algorithm>
#include <cmath>

#include "cunductor/audio_event.h"
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using Fake = host::FakeCubase;

// "Keys" with a verse (bars 1 to 4) and a chorus (5 to 8), "Vox" with a take (bars 3 to 6).
struct Song : SongWorld {
    uint64_t keys, bass, vox, verse, chorus, take;
    Song()
    {
        keys = cubase.addTrack(Fake::kMidi, "Keys");
        bass = cubase.addTrack(Fake::kMidi, "Bass");
        vox = cubase.addTrack(Fake::kAudio, "Vox");
        verse = cubase.addPart(keys, 0, 16, "Verse");
        chorus = cubase.addPart(keys, 16, 32, "Chorus");
        cubase.addNote(verse, { 0, 1, 60, 100, 0 });
        cubase.addNote(verse, { 6, 4, 62, 100, 0 });            // across bar 3
        cubase.addNote(chorus, { 16, 1, 64, 100, 0 });
        take = cubase.addAudio(vox, 8, 24, "Take");
    }
    static std::string part(uint64_t p) { return "'" + host::partId(p) + "'"; }
    static std::string event(uint64_t e) { return "'" + host::eventId(e) + "'"; }
    static std::string track(uint64_t t) { return "'" + host::trackId(t) + "'"; }
    std::string split(uint64_t p, int bar, const char* as) { return "{'kind':'part.split','part':" + part(p) + ",'bar':" + std::to_string(bar) + ",'as':'" + as + "'}"; }

    // "Verse 0-16:2" with the number of its notes, from the left.
    std::string on(const char* name)
    {
        std::string all;
        const uint64_t t = cubase.track(name)->handle;
        const auto place = [](double a, double b) { return ' ' + std::to_string(std::lround(a)) + '-' + std::to_string(std::lround(b)); };
        for (uint64_t id : host::partsOf(t)) all += (all.empty() ? "" : " | ") + host::readPart(id)->name + place(host::readPart(id)->start, host::readPart(id)->end) + ':' + std::to_string(host::notesOf(id).size());
        for (const host::AudioEvent& e : host::eventsOf(t)) all += (all.empty() ? "" : " | ") + e.name + place(e.start, e.end) + (e.isPart ? "p" : "");
        return all;
    }
    std::string all() { return on("Keys") + " / " + on("Bass") + " / " + on("Vox"); }

    // It comes to `then` in one row; his Undo and Redo, and Put back as the newest change. Then with something newer above it.
    void goes(const std::string& steps, const std::string& then)
    {
        const std::string was = all();
        run(steps);
        CHECK(all() == then && w.windowState() == TaskState::Done && cubase.rows.size() == 1);
        if (all() != then || w.windowState() != TaskState::Done) told(steps, "is");
        later();
        CHECK(w.windowState() == TaskState::Done);
        cubase.undo();
        later();
        CHECK(all() == was && w.windowState() == TaskState::PutBack);
        if (w.windowState() != TaskState::PutBack) told(steps, "undone");
        cubase.redo();
        later();
        CHECK(all() == then && w.windowState() == TaskState::Done);
        if (w.windowState() != TaskState::Done) told(steps, "redone");
        putBack();
        CHECK(all() == was && w.windowState() == TaskState::PutBack);
        if (all() != was) told(steps, "back");
        w.finish();
        cubase.rows.clear(), cubase.undone.clear();
    }
    void told(const std::string& steps, const char* what)
    {
        if (!marksOnly) printf("  %s\n  %s %s\n  %s\n", steps.c_str(), what, all().c_str(), result().dump().c_str());
    }
    bool says(const std::string& steps, const std::string& reason, const std::string& part)
    {
        const std::string why = refused(steps);
        const bool good = why.starts_with(reason + ": ") && why.find(part) != std::string::npos;
        if (!good && !marksOnly) printf("  %s\n  %s\n", steps.c_str(), why.c_str());
        return good;
    }
};

const char kStart[] = "Verse 0-16:2 | Chorus 16-32:1 /  / Take 8-24";

void parts()
{
    Song s;
    CHECK(s.all() == kStart);
    s.goes("[" + s.split(s.verse, 3, "$tail") + "]", "Verse 0-8:2 | Verse 8-16:1 | Chorus 16-32:1 /  / Take 8-24");
    // "part" goes on as the first half.
    s.goes("[" + s.split(s.verse, 3, "$tail") + ",{'kind':'part.rename','part':'$tail','name':'Tail'},{'kind':'part.move','part':" + s.part(s.verse) + ",'bar':9},{'kind':'part.mute','part':'$tail','mute':true}]",
           "Tail 8-16:1 | Chorus 16-32:1 | Verse 32-40:2 /  / Take 8-24");
    // Bar 2 goes and the gap is closed.
    s.goes("[" + s.split(s.verse, 2, "$mid") + ",{'kind':'part.split','part':'$mid','bar':3,'as':'$rest'},{'kind':'part.delete','part':'$mid'},{'kind':'part.move','part':'$rest','bar':2},"
           "{'kind':'part.glue','parts':['$rest'," + s.part(s.verse) + "],'as':'$whole'},{'kind':'part.rename','part':'$whole','name':'Short'}]",
           "Short 0-12:2 | Chorus 16-32:1 /  / Take 8-24");
    s.goes("[{'kind':'part.glue','parts':[" + s.part(s.chorus) + "," + s.part(s.verse) + "]}]", "Verse 0-32:3 /  / Take 8-24");
    s.goes("[{'kind':'part.move','part':" + s.part(s.chorus) + ",'bar':9},{'kind':'part.glue','parts':[" + s.part(s.verse) + "," + s.part(s.chorus) + "],'as':'$w'},{'kind':'notes.change','part':'$w','transpose':12}]",
           "Verse 0-48:3 /  / Take 8-24");
    s.goes("[{'kind':'part.copy','part':" + s.part(s.verse) + ",'bar':9,'as':'$c'},{'kind':'part.split','part':'$c','bar':11,'as':'$t'},{'kind':'part.copy','part':'$t','track':" + s.track(s.bass) + ",'bar':1}]",
           "Verse 0-16:2 | Chorus 16-32:1 | Verse 32-40:2 | Verse 40-48:1 / Verse 0-8:1 / Take 8-24");
    s.goes("[" + s.split(s.verse, 3, "$tail") + ",{'kind':'notes.write','part':'$tail','notes':[[60,4,1,1,90]]},{'kind':'notes.delete','part':" + s.part(s.verse) + "}]", "Verse 0-8:0 | Verse 8-16:2 | Chorus 16-32:1 /  / Take 8-24");
}

void partsAnswer()
{
    Song s;
    s.run("[" + s.split(s.verse, 3, "$tail") + ",{'kind':'part.mute','part':" + s.part(s.chorus) + ",'mute':true}]");
    const Change& shown = s.w.shown.steps[0];
    CHECK(shown.title == "Split part Verse on Keys" && shown.rows[0].oldValue->text == "bars 1 to 4" && shown.rows[0].newValue->text == "bars 1 to 2, bars 3 to 4");
    uint64_t first = 0, second = 0;
    CHECK(host::findPart(s.step(0)["first"].str(), first) == host::Found::Yes && host::readPart(first)->end == 8 && s.step(0)["first_notes"].intOr(0) == 2);
    CHECK(host::findPart(s.step(0)["id"].str(), second) == host::Found::Yes && host::readPart(second)->start == 8 && s.step(0)["notes"].intOr(0) == 1);
    CHECK(!host::readPart(s.verse));

    s.his();                                    // the row is not the newest any more: only the mute goes back by itself
    s.later();
    s.putBack();
    CHECK(s.all().starts_with("Verse 0-8:2 | Verse 8-16:1") && !s.cubase.part(s.chorus)->muted && s.w.windowState() == TaskState::PutBackPart);
    CHECK(s.stepState(0) == "kept" && s.step(0)["why"].str().starts_with("Only Cubase's own Undo brings it back") && s.stepState(1) == "put_back");
    s.cubase.undo(), s.cubase.undo(), s.cubase.undo();
    s.later();
    CHECK(s.step(0)["parts"].items().size() == 1 && s.step(0)["parts"].items()[0].str() == host::partId(s.verse) && host::readPart(s.verse) && s.step(0)["first"].isNull());

    Song g;                                     // what a glue rests on stays with it
    g.run("[{'kind':'part.move','part':" + g.part(g.chorus) + ",'bar':6},{'kind':'part.glue','parts':[" + g.part(g.verse) + "," + g.part(g.chorus) + "]}]");
    CHECK(g.w.shown.steps[1].title == "Glue 2 parts on Keys" && g.w.shown.steps[1].rows[0].oldValue->text == "bars 1 to 4 and bars 6 to 9" && g.w.shown.steps[1].rows[0].newValue->text == "bars 1 to 9");
    CHECK(g.step(1)["notes"].intOr(0) == 3);
    g.his();
    g.later();
    g.putBack();
    if (g.stepState(0) != "kept" || g.stepState(1) != "kept") g.told("glue rests on move", "is");
    CHECK(g.all().starts_with("Verse 0-36:3 /") && g.stepState(0) == "kept" && g.stepState(1) == "kept");

    Song d;                                     // a half he deletes: the cut is there still
    d.run("[" + d.split(d.verse, 3, "$tail") + "]");
    d.cubase.edit("his", [](Fake& c) { c.track("Keys")->parts.erase(std::prev(c.track("Keys")->parts.end())); });
    d.later();
    CHECK(d.w.windowState() == TaskState::Done);
}

void partsRefused()
{
    Song s;
    const std::string verse = "'part':" + s.part(s.verse), both = "'parts':[" + s.part(s.verse) + "," + s.part(s.chorus) + "]";
    CHECK(s.says("[{'kind':'part.split'," + verse + ",'bar':5}]", "out_of_range", "it goes from [1, 1] to [5, 1]") && s.says("[{'kind':'part.split'," + verse + ",'bar':1}]", "out_of_range", "inside"));
    CHECK(s.says("[{'kind':'part.split'," + verse + ",'bar':3,'beat':9}]", "out_of_range", "beat"));
    CHECK(s.says("[{'kind':'notes.change'," + verse + ",'transpose':1},{'kind':'part.split'," + verse + ",'bar':3}]", "wrong_order", "before that one") &&
          s.says("[{'kind':'notes.delete'," + verse + "},{'kind':'part.glue'," + both + "}]", "wrong_order", "second task") &&
          s.says("[{'kind':'notes.write'," + verse + ",'notes':[[60,1,1,1,90]]},{'kind':'part.split'," + verse + ",'bar':3}]", "wrong_order", "notes"));
    CHECK(s.says("[{'kind':'part.glue','parts':[" + s.part(s.verse) + "]}]", "bad_step", "2 to 64") && s.says("[{'kind':'part.glue','parts':[" + s.part(s.verse) + "," + s.part(s.verse) + "]}]", "bad_step", "twice"));
    const uint64_t line = s.cubase.addPart(s.bass, 0, 16, "Line");
    CHECK(s.says("[{'kind':'part.glue','parts':[" + s.part(s.verse) + "," + s.part(line) + "]}]", "wrong_kind", "one track"));
    CHECK(s.says("[{'kind':'part.glue'," + both + "},{'kind':'part.mute','part':" + s.part(s.chorus) + ",'mute':true}]", "deleted_before", "part"));
    CHECK(s.says("[" + s.split(s.verse, 3, "$t") + ",{'kind':'part.glue','parts':[" + s.part(s.verse) + ",'$t']},{'kind':'part.mute','part':'$t','mute':true}]", "deleted_before", "glues this part"));
    CHECK(s.says("[" + s.split(s.verse, 3, "$t") + ",{'kind':'part.delete','part':'$t'},{'kind':'part.mute','part':'$t','mute':true}]", "deleted_before", "deletes this part"));
    CHECK(s.says("[{'kind':'part.glue','parts':[" + s.part(s.verse) + "," + s.event(s.take) + "]}]", "unknown_id", "no part"));

    // Cubase counts parts and tracks apart, so a part may have the number of a track: deleting the one says nothing about the other.
    const uint64_t twin = s.cubase.addPart(s.keys, 32, 48, "Twin");
    s.cubase.next = twin;
    const uint64_t synth = s.cubase.addTrack(Fake::kMidi, "Synth"), other = s.cubase.addPart(synth, 32, 48, "Other");
    CHECK(twin == synth && s.refused("[{'kind':'part.delete','part':" + s.part(twin) + "},{'kind':'part.mute','part':" + s.part(other) + ",'mute':true}]") == "taken");
    CHECK(s.refused("[{'kind':'track.delete','track':" + s.track(synth) + "},{'kind':'part.mute','part':" + s.part(twin) + ",'mute':true}]") == "taken");

    s.cubase.part(s.verse)->locked = true;
    CHECK(s.says("[{'kind':'part.split'," + verse + ",'bar':3}]", "step_refused", "locked in Cubase") && s.cubase.rows.empty() && s.all().starts_with("Verse 0-16"));
}

void shared()
{
    Song s;
    s.goes("[{'kind':'part.copy','part':" + s.part(s.verse) + ",'bar':9,'times':2,'shared':true}]", "Verse 0-16:2 | Chorus 16-32:1 | Verse 32-48:2 | Verse 48-64:2 /  / Take 8-24");
    s.run("[{'kind':'part.copy','part':" + s.part(s.verse) + ",'bar':9,'shared':true}]");
    CHECK(s.w.shown.steps[0].rows[0].newValue->text == "bars 9 to 12, shared" && s.cubase.part(s.verse)->same);
    s.cubase.edit("his", [](Fake& c) {          // in both, and it stays in the verse
        for (auto& [id, p] : c.track("Keys")->parts)
            if (p.name == "Verse") p.inside = "his";
    });
    s.later();
    s.putBack();
    CHECK(s.all() == kStart && s.w.windowState() == TaskState::PutBack);

    const std::string verse = "[{'kind':'part.copy','part':" + s.part(s.verse) + ",'shared':true";
    CHECK(s.says(verse + ",'track':" + s.track(s.bass) + ",'tracks':[" + s.track(s.bass) + "]}]", "bad_step", "not both") &&
          s.says(verse + ",'tracks':[" + s.track(s.bass) + "," + s.track(s.bass) + "]}]", "bad_step", "twice") && s.says(verse + ",'tracks':[" + s.track(s.vox) + "]}]", "wrong_kind", "Vox"));

    Song l;                                     // the verse is gone: the copies are the last places with what he did
    l.run("[{'kind':'part.copy','part':" + l.part(l.verse) + ",'bar':9,'times':2,'shared':true}]");
    l.cubase.edit("his", [](Fake& c) {
        c.track("Keys")->parts.erase(c.track("Keys")->parts.begin());
        std::prev(c.track("Keys")->parts.end())->second.inside = "his";
    });
    l.later();
    l.putBack();
    CHECK(l.on("Keys") == "Chorus 16-32:1 | Verse 32-48:2 | Verse 48-64:2" && l.stepState(0) == "changed_since");
}

// One line on three tracks: a note is corrected once, and the client hears where else.
void sharedOnTracks()
{
    Song s;
    const uint64_t high = s.cubase.addTrack(Fake::kInstrument, "High");
    const std::string copy = "{'kind':'part.copy','part':" + s.part(s.verse) + ",'shared':true,'tracks':[" + s.track(s.bass) + "," + s.track(high) + "],'as':'$c'}";
    s.goes("[" + copy + "]", "Verse 0-16:2 | Chorus 16-32:1 / Verse 0-16:2 / Take 8-24");
    s.goes("[{'kind':'part.copy','part':" + s.part(s.verse) + ",'bar':9}," + copy + ",{'kind':'part.rename','part':" + s.part(s.verse) + ",'name':'Line'}]",
           "Line 0-16:2 | Chorus 16-32:1 | Verse 32-48:2 / Line 0-16:2 / Take 8-24");
    s.run("[" + copy + ",{'kind':'part.rename','part':" + s.part(s.verse) + ",'name':'Line'},{'kind':'part.mute','part':'$c-2','mute':true}]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 1 && s.w.shown.steps.size() == 4 && s.w.shown.steps[1].title == "Copy part Verse from Keys to High");
    const uint64_t low = host::partsOf(s.bass).at(0), top = host::partsOf(high).at(0);
    CHECK(s.step(0)["id"].str() == host::partId(low) && s.step(1)["id"].str() == host::partId(top) && s.cubase.part(top)->muted && !s.cubase.part(low)->muted);
    CHECK(s.cubase.part(low)->name == "Line" && s.cubase.part(top)->name == "Line" && s.cubase.part(s.verse)->name == "Line");
    s.w.finish();

    s.run("[{'kind':'part.rename','part':" + s.part(low) + ",'name':'Bridge'}]");
    CHECK(s.step(0)["shared_with"].items().size() == 2 && s.w.shown.steps[0].warning.find("in 3 places") != std::string::npos);
    CHECK(s.cubase.part(s.verse)->name == "Bridge" && s.cubase.part(top)->name == "Bridge");
    s.putBack();
    CHECK(s.cubase.part(s.verse)->name == "Line" && s.cubase.part(top)->name == "Line");
    s.w.finish();

    s.run("[{'kind':'notes.change','part':" + s.part(low) + ",'lowest':62,'transpose':2}]");
    const auto pitch = [](uint64_t part) { return host::notesOf(part).back().pitch; };
    CHECK(pitch(s.verse) == 64 && pitch(low) == 64 && pitch(top) == 64);
    CHECK(s.w.shown.steps[0].warning.find("in 3 places") != std::string::npos);
    CHECK(s.step(0)["shared_with"].dump() == "[{\"track\":\"" + host::trackId(s.keys) + "\",\"name\":\"Keys\",\"parts\":[\"" + host::partId(s.verse) + "\"]},{\"track\":\"" + host::trackId(high) + "\",\"name\":\"High\",\"parts\":[\"" + host::partId(top) + "\"]}]");
    if (!marksOnly && s.step(0)["shared_with"].isNull()) printf("  %s\n", s.result().dump().c_str());
    s.putBack();
    CHECK(pitch(s.verse) == 62 && pitch(top) == 62);
    s.w.finish();

    s.run("[{'kind':'notes.change','part':" + s.part(s.chorus) + ",'transpose':2}]");        // one that is not shared
    CHECK(!s.step(0).has("shared_with") && !s.step(0).has("warning"));
    s.w.finish();

    Song e;                                     // without a note nobody can say which ones they are
    const uint64_t empty = e.cubase.addPart(e.bass, 0, 16, "Empty");
    e.run("[{'kind':'part.copy','part':" + e.part(empty) + ",'shared':true,'track':" + e.track(e.keys) + ",'bar':9}]");
    e.w.finish();
    e.run("[{'kind':'notes.write','part':" + e.part(empty) + ",'notes':[[60,1,1,1,90]]}]");
    CHECK(!e.step(0).has("shared_with") && e.step(0)["warning"].str().find("in 2 places") != std::string::npos);

    Song t;                                     // bars against seconds
    t.cubase.track(t.bass)->linear = true;
    for (const char* shared : { "true", "false" }) {
        t.run("[{'kind':'part.copy','part':" + t.part(t.verse) + ",'track':" + t.track(t.bass) + ",'bar':1,'shared':" + shared + "}]");
        CHECK(t.all() == kStart && t.cubase.rows.empty() && t.step(0)["why"].str().find("Make an empty part there with part.create") != std::string::npos);
        if (!marksOnly && t.step(0)["why"].str().find("part.create") == std::string::npos) printf("  %s\n", t.result().dump().c_str());
        t.w.finish();
    }
}

void audio()
{
    Song s;
    const std::string take = "'event':" + s.event(s.take);
    const uint64_t clap = s.cubase.addAudio(s.vox, 32, 36, "Clap");
    const std::string keys = "Verse 0-16:2 | Chorus 16-32:1 /  / ";
    s.goes("[{'kind':'audio.cut'," + take + ",'bar':4,'as':'$b'},{'kind':'audio.glue','events':['$b'," + s.event(s.take) + "],'as':'$w'},{'kind':'audio.change','event':'$w','volume':'-3 dB'}]", keys + "Take 8-24 | Clap 32-36");
    s.goes("[{'kind':'audio.glue','events':[" + s.event(s.take) + "," + s.event(clap) + "],'as':'$w'},{'kind':'audio.copy','event':'$w','shared':true,'times':2}]", keys + "Take 8-36p | Take 36-64p | Take 64-92p");
    // The bar in the middle goes, and what is left becomes one part.
    s.goes("[{'kind':'audio.cut'," + take + ",'bar':4,'as':'$b'},{'kind':'audio.cut','event':'$b','bar':5,'as':'$c'},{'kind':'audio.delete','event':'$b'},{'kind':'audio.move','event':'$c','bar':4},{'kind':'audio.glue','events':[" + s.event(s.take) + ",'$c']}]",
           keys + "Take 8-20p | Clap 32-36");

    s.run("[{'kind':'audio.glue','events':[" + s.event(s.take) + "," + s.event(clap) + "]}]");
    CHECK(s.w.shown.steps[0].title == "Glue audio Take on Vox" && s.step(0)["audio_part"].boolOr(false) && s.step(0)["id"].str().starts_with("a-"));
    s.his();
    s.later();
    s.putBack();
    CHECK(s.on("Vox") == "Take 8-36p" && s.stepState(0) == "kept");
    s.cubase.undo(), s.cubase.undo();
    s.later();
    CHECK(s.step(0)["events"].items().size() == 2);
    s.w.finish();

    CHECK(s.says("[{'kind':'audio.glue','events':[" + s.event(s.take) + "]}]", "bad_step", "2 to 64") && s.says("[{'kind':'audio.glue','events':[" + s.event(s.take) + "," + s.event(s.take) + "]}]", "bad_step", "twice"));
    const uint64_t dub = s.cubase.addTrack(Fake::kAudio, "Dub"), other = s.cubase.addAudio(dub, 0, 4, "Other"), takes = s.cubase.addAudioPart(s.vox, 40, 48, "Takes");
    CHECK(s.says("[{'kind':'audio.glue','events':[" + s.event(s.take) + "," + s.event(other) + "]}]", "wrong_kind", "one track"));
    CHECK(s.says("[{'kind':'audio.glue','events':[" + s.event(s.take) + "," + s.event(clap) + "]},{'kind':'audio.move','event':" + s.event(clap) + ",'bar':1}]", "deleted_before", "audio event"));
    CHECK(s.says("[{'kind':'audio.copy'," + take + ",'shared':true}]", "wrong_kind", "single audio event"));
    const std::string part = "[{'kind':'audio.copy','event':" + s.event(takes) + ",'shared':true";
    CHECK(s.says(part + ",'track':" + s.track(dub) + "}]", "bad_step", "track of the audio part") && s.says(part + ",'to':[20,1]}]", "bad_step", "without \"to\"") && s.says(part + ",'bar':1}]", "out_of_range", "[11, 1]"));
    s.cubase.audio(clap)->locked = true;
    CHECK(s.says("[{'kind':'audio.glue','events':[" + s.event(s.take) + "," + s.event(clap) + "]}]", "locked", "Unlock"));

    Song slow;                                  // where the tempo is another one an audio part keeps its beats, a single event its seconds
    slow.cubase.fixedTempo = false, slow.cubase.tempo = { { 0, 120 }, { 48, 60 } };
    const uint64_t loop = slow.cubase.addAudioPart(slow.vox, 40, 48, "Loop");
    slow.goes("[{'kind':'audio.copy','event':" + slow.event(loop) + ",'shared':true},{'kind':'audio.copy','event':" + slow.event(loop) + ",'bar':16},{'kind':'audio.copy','event':" + slow.event(slow.take) + ",'bar':21}]",
              keys + "Take 8-24 | Loop 40-48p | Loop 48-56p | Loop 60-68p | Take 80-88");
}

// After a visit to another project the rows have other numbers: what was done stays done, and only Undo in Cubase takes it back.
void otherProject()
{
    for (const char* steps : { "[{'kind':'part.split','part':'$v','bar':3}]", "[{'kind':'bars.insert','bar':5,'bars':2}]", "[{'kind':'audio.glue','events':['$t','$c']}]" }) {
        Song s;
        std::string all = steps;
        const auto fill = [&](const std::string& name, const std::string& id) {
            if (const size_t at = all.find(name); at != std::string::npos) all.replace(at, name.size(), id);
        };
        fill("'$v'", s.part(s.verse)), fill("'$t'", s.event(s.take)), fill("'$c'", s.event(s.cubase.addAudio(s.vox, 32, 36, "Clap")));
        s.run(all);
        const std::string then = s.all();
        const uint64_t song = s.cubase.key;
        s.cubase.openProject("Other");
        s.later();
        s.cubase.switchTo(song);
        s.later();
        CHECK(s.w.windowState() == TaskState::Done && s.all() == then);
        if (s.w.windowState() != TaskState::Done) s.told(all, "after another project");
    }
}

void bars()
{
    Song s;
    s.goes("[{'kind':'bars.insert','bar':5,'bars':2}]", "Verse 0-16:2 | Chorus 24-40:1 /  / Take 8-16 | Take 24-32");
    s.goes("[{'kind':'bars.insert','bar':5,'bars':2,'tracks':[" + s.track(s.keys) + "]}]", "Verse 0-16:2 | Chorus 24-40:1 /  / Take 8-24");
    s.goes("[{'kind':'bars.remove','from_bar':3,'to_bar':4}]", "Verse 0-8:2 | Chorus 8-24:1 /  / Take 8-16");
    s.goes("[{'kind':'bars.remove','from_bar':1}]", "Verse 0-12:1 | Chorus 12-28:1 /  / Take 4-20");
    s.goes("[{'kind':'bars.copy','from_bar':1,'to_bar':4,'bar':5}]", "Verse 0-16:2 | Verse 16-32:2 | Chorus 32-48:1 /  / Take 8-16 | Take 24-32 | Take 32-40");
    s.goes("[{'kind':'bars.copy','from_bar':1,'to_bar':4,'bar':9,'over':true}]", "Verse 0-16:2 | Chorus 16-32:1 | Verse 32-48:2 /  / Take 8-24 | Take 40-48");

    // Empty bars are as long as the ones before the place, not as the one that stands there.
    s.cubase.signatures[5] = { 3, 4 };
    s.goes("[{'kind':'bars.insert','bar':5,'bars':1,'tracks':[" + s.track(s.keys) + "]}]", "Verse 0-16:2 | Chorus 20-36:1 /  / Take 8-24");
    s.goes("[{'kind':'bars.remove','from_bar':4,'to_bar':5,'tracks':[" + s.track(s.vox) + "]}]", "Verse 0-16:2 | Chorus 16-32:1 /  / Take 8-12 | Take 12-17");
}

void barsAnswer()
{
    Song s;
    s.cubase.track(s.keys)->locked = true;
    s.run("[{'kind':'bars.insert','bar':3,'bars':4}]");
    CHECK(s.all() == "Verse 0-16:2 | Chorus 16-32:1 /  / Take 24-40");
    const Change& shown = s.w.shown.steps[0];
    CHECK(shown.title == "Insert 4 bars at bar 3" && shown.rows[0].newValue->text == "bars 3 to 6" && shown.effect == Effect::Create && s.w.totals() == "4 new bars");
    CHECK(s.step(0)["tracks_changed"].intOr(0) == 1 && s.step(0)["locked_and_left_alone"].dump() == "[\"Keys\"]" && s.step(0)["last_bar"].intOr(0) == 100 && s.step(0)["read_again"].str().starts_with("Bars from 3 on"));
    CHECK(s.step(0)["changed_on"].dump() == "[\"Vox\"]" && s.step(0)["moved"].str() == "what was in bar 3 and behind it starts 4 bars later");
    s.his();
    s.later();
    s.putBack();
    CHECK(s.all().ends_with("Take 24-40") && s.stepState(0) == "kept" && s.step(0)["why"].str().starts_with("Only Cubase's own Undo brings it back"));
    s.cubase.undo(), s.cubase.undo();
    s.cubase.edit("his", [](Fake& c) { c.track("Vox")->name = "Lead"; });       // there is no row of ours any more
    s.later();
    CHECK(s.w.windowState() == TaskState::PutBack && s.step(0)["read_again"].isNull());

    Song r;
    r.run("[{'kind':'bars.remove','from_bar':3,'to_bar':6}]");
    CHECK(r.w.shown.steps[0].title == "Remove bars 3 to 6" && r.w.shown.steps[0].rows[0].oldValue->text == "bars 3 to 6, 3 parts" && r.w.shown.steps[0].effect == Effect::Delete && r.w.totals() == "4 bars deleted");
    Song c;
    c.run("[{'kind':'bars.copy','from_bar':1,'to_bar':4,'bar':9,'over':true,'tracks':[" + c.track(c.keys) + "," + c.track(c.vox) + "]}]");
    CHECK(c.w.shown.steps[0].title == "Copy bars 1 to 4 to bar 9 on Keys and Vox" && c.w.shown.steps[0].rows[0].newValue->text == "bars 9 to 12, on top of what is there" && c.step(0)["locked_and_left_alone"].isNull());
}

// A curve that jumps where bars meet now is in the answer, on both sides as it is there; the curve itself is as Cubase makes it.
void curvesAtSeams()
{
    const auto norm = [](double db) { return (db + 120) / 132; };
    struct Curves : Song {
        Curves(std::vector<Fake::Point> points, bool read = true)
        {
            cubase.track(vox)->curves.push_back({ 1, 0, 0, 0, std::move(points) });
            if (read) cubase.readOn.insert("channel " + std::to_string(cubase.channelOf(vox)));
        }
        std::string jumps(const std::string& steps)
        {
            run(steps);
            const std::string all = step(0)["curves_jump"].isNull() ? "" : step(0)["curves_jump"].dump();
            const std::string mine = "{\"track\":\"" + host::trackId(vox) + "\",\"curve\":\"volume\",";
            std::string out = all;
            for (size_t at = 0; (at = out.find(mine, at)) != std::string::npos;) out.erase(at, mine.size());
            return out;
        }
    };
    // Up in bar 4 and down again over the bar line: the copy starts with the value of bar 1.
    const std::vector<Fake::Point> tail = { { 0, norm(-2) }, { 12, norm(-2) }, { 14, norm(3) }, { 16, norm(3) }, { 18, norm(-2) } };
    const std::string copy = "[{'kind':'bars.copy','from_bar':1,'to_bar':4,'bar':5}]", over = "[{'kind':'bars.copy','from_bar':1,'to_bar':4,'bar':9,'over':true}]";
    CHECK(Curves(tail).jumps(copy) == "[\"at\":[5,1],\"before\":3,\"after\":-2}]");
    CHECK(Curves(tail).jumps(over) == "[\"at\":[13,1],\"before\":3,\"after\":-2}]");
    CHECK(Curves(tail, false).jumps(copy).empty());                                    // Read is off: nobody hears it
    CHECK(Curves(tail).jumps("[{'kind':'bars.insert','bar':5,'bars':2}]").empty());
    CHECK(Curves(tail).jumps("[{'kind':'bars.remove','from_bar':5}]") == "[\"at\":[5,1],\"before\":3,\"after\":-2}]");
    CHECK(Curves(tail).jumps("[{'kind':'bars.remove','from_bar':1}]").empty());        // nothing lies before it

    const double little = 0.009, more = 0.011;                                         // of the range
    CHECK(Curves({ { 0, 0.5 }, { 14, 0.5 }, { 15, 0.5 + little } }).jumps(copy).empty() && !Curves({ { 0, 0.5 }, { 14, 0.5 }, { 15, 0.5 + more } }).jumps(copy).empty());

    // Only the tracks that are named; a folder is all that is in it.
    Curves named(tail);
    CHECK(named.jumps("[{'kind':'bars.copy','from_bar':1,'to_bar':4,'bar':5,'tracks':[" + named.track(named.vox) + "]}]").starts_with("[\"at\":[5,1]"));
    Curves other({ { 0, norm(-2) }, { 16 - 1.0 / 480, norm(-2) }, { 16, norm(3) } });      // it jumps there, and did before
    CHECK(other.jumps("[{'kind':'bars.copy','from_bar':1,'to_bar':4,'bar':5,'tracks':[" + other.track(other.keys) + "]}]").empty());
    Curves folder(tail);
    folder.cubase.track(folder.vox)->folder = folder.cubase.addTrack(Fake::kFolder, "Voices");
    std::rotate(folder.cubase.tracks.begin(), folder.cubase.tracks.end() - 1, folder.cubase.tracks.end());       // a folder lies above what is in it
    folder.later();
    CHECK(folder.jumps("[{'kind':'bars.copy','from_bar':1,'to_bar':4,'bar':5,'tracks':[" + folder.track(folder.cubase.track("Voices")->handle) + "]}]").starts_with("[\"at\":[5,1]"));

    Curves back(tail);
    back.run(copy);
    back.cubase.undo();
    back.later();
    CHECK(back.w.windowState() == TaskState::PutBack && back.step(0)["curves_jump"].isNull());

    Song many;                                                                         // the answer stays short
    for (int i = 0; i < 45; ++i) {
        const uint64_t t = many.cubase.addTrack(Fake::kAudio, "More " + std::to_string(i));
        many.cubase.track(t)->curves.push_back({ 1, 0, 0, 0, tail });
        many.cubase.readOn.insert("channel " + std::to_string(many.cubase.channelOf(t)));
    }
    many.run(copy);
    CHECK(many.step(0)["curves_jump"].items().size() == 40 && many.step(0)["more_curves_jump"].intOr(0) == 5);
}

// Behind the last thing of the song the bars are empty as they are: Cubase does nothing and makes no row.
void emptyBars()
{
    for (const char* steps : { "[{'kind':'bars.insert','bar':9,'bars':1}]", "[{'kind':'bars.remove','from_bar':20,'to_bar':22}]", "[{'kind':'bars.copy','from_bar':20,'to_bar':22,'bar':30}]" }) {
        Song s;
        s.run(steps);
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.empty() && s.all() == kStart);
        CHECK(s.step(0)["nothing_moved"].str().starts_with("There was nothing") && s.step(0)["read_again"].isNull() && s.step(0)["tracks_changed"].intOr(-1) == 0);
        s.later();
        CHECK(s.w.windowState() == TaskState::Done);
        s.his();                                // nothing of ours lies under it
        s.later();
        s.putBack();
        CHECK(s.w.windowState() == TaskState::PutBack && s.stepState(0) == "put_back" && s.on("Keys") == "Verse 0-16:2 | Chorus 16-32:1");
        if (s.stepState(0) != "put_back") s.told(steps, "back");
        s.later();
        CHECK(s.w.windowState() == TaskState::PutBack);
    }
}

void barsRefused()
{
    Song s;
    const std::string mute = "{'kind':'part.mute','part':" + s.part(s.verse) + ",'mute':true}", in = "{'kind':'bars.insert','bar':5,'bars':2}";
    CHECK(s.says("[" + mute + "," + in + "]", "bad_step", "alone in its task") && s.says("[" + in + "," + mute + "]", "bad_step", "second task") && s.says("[" + in + "," + in + "]", "bad_step", "Read again"));
    CHECK(s.says("[{'kind':'bars.insert','bar':102,'bars':2}]", "out_of_range", "from 1 to 100") && s.says("[{'kind':'bars.insert','bar':0,'bars':2}]", "out_of_range", "from 1") && s.says("[{'kind':'bars.insert','bar':5,'bars':0}]", "bad_step", "1 to 999"));
    CHECK(s.says("[{'kind':'bars.remove','from_bar':5,'to_bar':4}]", "out_of_range", "before") && s.says("[{'kind':'bars.remove','from_bar':99,'to_bar':101}]", "out_of_range", "bar 100") && s.says("[{'kind':'bars.copy','from_bar':1,'bar':200}]", "out_of_range", "\"bar\""));
    CHECK(s.says("[{'kind':'bars.insert','bar':5,'bars':2,'tracks':[]}]", "bad_step", "at least one") && s.says("[{'kind':'bars.insert','bar':5,'bars':2,'tracks':['t-x']}]", "unknown_id", "track") &&
          s.says("[{'kind':'bars.insert','bar':5,'bars':2,'tracks':[" + s.track(s.keys) + "," + s.track(s.keys) + "]}]", "bad_step", "twice"));

    s.cubase.track(s.keys)->locked = true;      // one that is named: all of it stays as it was
    s.propose("[{'kind':'bars.insert','bar':5,'bars':2,'tracks':[" + s.track(s.vox) + "," + s.track(s.keys) + "]}]");
    s.w.click();
    CHECK(s.w.windowState() == TaskState::Refused && s.all() == kStart && s.cubase.rows.empty());
    CHECK(s.step(0)["why"].str().find("\"Keys\" is locked") != std::string::npos);
    if (s.step(0)["why"].str().find("\"Keys\" is locked") == std::string::npos) s.told("locked", "is");
    s.w.finish();
    s.cubase.noTime = true;
    host::stop();
    host::start(host::table());
    CHECK(s.says("[{'kind':'bars.remove','from_bar':5}]", "unavailable", "cannot put bars in"));
}

} // namespace

void piecesStepTests()
{
    parts();
    partsAnswer();
    partsRefused();
    shared();
    sharedOnTracks();
    audio();
    otherProject();
    bars();
    barsAnswer();
    curvesAtSeams();
    emptyBars();
    barsRefused();
}
