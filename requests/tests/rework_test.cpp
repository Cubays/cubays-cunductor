// What changes parts and tracks that are there already.
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using Fake = host::FakeCubase;

// "Bass" with two parts of 4 bars, "Drums" and "Vox".
struct Song : SongWorld {
    uint64_t bass, drums, vox, verse, chorus;
    Song()
    {
        bass = cubase.addTrack(Fake::kMidi, "Bass");
        drums = cubase.addTrack(Fake::kInstrument, "Drums");
        vox = cubase.addTrack(Fake::kAudio, "Vox");
        verse = cubase.addPart(bass, 0, 16, "Verse");
        chorus = cubase.addPart(bass, 16, 32, "Chorus");
        cubase.addNote(verse, { 0, 1, 36, 100, 0 });
        cubase.addNote(verse, { 15, 1, 38, 90, 0 });
    }
    std::string on(uint64_t t) const { return "'track':'" + host::trackId(t) + "'"; }
    std::string of(uint64_t p) const { return "'part':'" + host::partId(p) + "'"; }
};

void deletions()
{
    Song s;
    s.run("[{'kind':'part.delete'," + s.of(s.verse) + "},{'kind':'track.delete'," + s.on(s.drums) + "}]");
    CHECK(!s.cubase.part(s.verse) && !s.cubase.track("Drums") && s.cubase.tracks.size() == 2 && s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 1);
    const std::vector<Change>& shown = s.w.shown.steps;
    CHECK(shown[0].title == "Delete part Verse on Bass" && shown[0].rows[0].oldValue->text == "bars 1 to 4, 2 notes" && !shown[0].rows[0].newValue && shown[0].effect == Effect::Delete);
    CHECK(shown[1].title == "Delete track Drums" && shown[1].rows[0].oldValue->text == "instrument track, 0 parts");
    CHECK(s.w.totals() == "1 part deleted, 1 track deleted");
    s.later();
    CHECK(s.w.windowState() == TaskState::Done);
    s.putBack();
    CHECK(s.cubase.part(s.verse) && s.cubase.part(s.verse)->notes.size() == 2 && s.cubase.track("Drums") && s.w.windowState() == TaskState::PutBack && s.cubase.rows.empty());

    // Something came after it: what can come back does, and what cannot is said.
    Song l;
    l.run("[{'kind':'track.delete'," + l.on(l.drums) + "},{'kind':'track.rename'," + l.on(l.bass) + ",'name':'Low'}]");
    CHECK(l.cubase.track("Low"));
    l.cubase.edit("his", [](Fake& c) { c.addTrack(Fake::kMidi, "New"); });
    l.putBack();
    CHECK(l.cubase.track("Bass") && !l.cubase.track("Drums") && l.w.windowState() == TaskState::PutBackPart && l.stepState(1) == "put_back" && l.stepState(0) == "kept");
    CHECK(l.step(0)["why"].str().starts_with("Only Cubase's own Undo brings it back"));

    Song u;                                 // his own Undo and Redo
    u.run("[{'kind':'track.delete'," + u.on(u.bass) + "}]");
    u.cubase.undo();
    u.later();
    CHECK(u.w.windowState() == TaskState::PutBack && u.step(0)["why"].str() == "it was undone or changed again since" && u.w.stepMessage(0) == "Undone or changed since.");
    CHECK(u.w.message() == "Undone or deleted in Cubase.");
    u.cubase.redo();
    u.later();
    CHECK(u.w.windowState() == TaskState::Done && u.w.offers("Put back"));
    u.cubase.typing = true;                 // waits for his text field
    u.putBack();
    CHECK(!u.cubase.track("Bass"));
}

void rename()
{
    Song s;
    const uint64_t second = s.cubase.addTrack(Fake::kInstrument, "Bass");
    s.run("[{'kind':'track.rename'," + s.on(second) + ",'name':'Lead'},{'kind':'part.create'," + s.on(second) + ",'bar':1,'bars':4,'name':'Hook'}]");
    CHECK(s.cubase.track(second)->name == "Lead" && s.cubase.track(second)->parts.size() == 1 && s.w.windowState() == TaskState::Done);
    CHECK(s.w.shown.steps[0].title == "Rename track Bass (2nd of 2, row 4)" && s.w.shown.steps[0].rows[0].oldValue->text == "Bass" && s.w.shown.steps[0].rows[0].newValue->text == "Lead");
    s.cubase.edit("his", [](Fake& c) { c.track("Lead")->name = "Mine"; });
    s.later();
    s.putBack();
    CHECK(s.cubase.track(second)->name == "Mine" && s.stepState(0) == "changed_since" && s.step(0)["why"].str() == "The track was renamed." && s.cubase.track(second)->parts.empty());

    Song u;                                 // undone by him, and then he goes on with the same things
    u.run("[{'kind':'part.rename'," + u.of(u.verse) + ",'name':'Intro'},{'kind':'notes.change'," + u.of(u.verse) + ",'transpose':12}]");
    u.cubase.undo();
    u.later();
    u.cubase.edit("his", [](Fake& c) {
        Fake::Part& p = c.track("Bass")->parts.begin()->second;
        p.name = "Mine";
        for (auto& [id, n] : p.notes) n.pitch = 55;     // neither what it was nor what the task made it
    });
    u.later();
    CHECK(u.stepState(0) == "put_back" && u.stepState(1) == "put_back" && u.w.windowState() == TaskState::PutBack);
    u.cubase.undo();
    u.cubase.redo();
    u.later();
    CHECK(u.w.windowState() == TaskState::PutBack);
}

void refusals()
{
    Song s;
    CHECK(s.refused("[{'kind':'track.rename'," + s.on(s.bass) + ",'name':'Bass'}]").starts_with("no_change") && s.refused("[{'kind':'track.rename'," + s.on(s.bass) + ",'name':''}]").starts_with("bad_name"));
    CHECK(s.refused("[{'kind':'track.create','type':'midi','name':'A','as':'$a'},{'kind':'track.delete','track':'$a'}]").starts_with("made_here"));
    const std::string gone = "[{'kind':'track.delete'," + s.on(s.bass) + "},";
    CHECK(s.refused(gone + "{'kind':'part.delete'," + s.of(s.verse) + "}]").starts_with("deleted_before") && s.refused(gone + "{'kind':'mix.set'," + s.on(s.bass) + ",'mute':true}]").starts_with("deleted_before"));
}

// "Make verse and chorus from my 8 bars, the second chorus an octave higher, throw out the old bass track."
void songTask()
{
    Song s;
    const uint64_t old = s.cubase.addTrack(Fake::kMidi, "Old bass");
    s.cubase.part(s.chorus)->more = host::Answer::Yes;      // controllers
    s.cubase.addNote(s.chorus, { 16, 1, 40, 100, 0 });
    s.run("[{'kind':'part.copy'," + s.of(s.verse) + ",'bar':9,'as':'$verse2'},"
          "{'kind':'part.copy'," + s.of(s.chorus) + ",'bar':13,'name':'Chorus 2','as':'$chorus2'},"
          "{'kind':'notes.change','part':'$chorus2','transpose':12},"
          "{'kind':'track.delete'," + s.on(old) + "}]");
    CHECK(s.w.windowState() == TaskState::Done && !s.cubase.track("Old bass") && s.cubase.rows.size() == 1);
    const auto& parts = s.cubase.track("Bass")->parts;
    CHECK(parts.size() == 4);
    const Fake::Part *two = nullptr, *again = nullptr;
    for (const auto& [id, p] : parts) {
        if (p.name == "Chorus 2") two = &p;
        if (p.name == "Verse" && id != s.verse) again = &p;
    }
    CHECK(again && again->start == 32 && again->end == 48 && again->notes.size() == 2);
    CHECK(two && two->start == 48 && two->notes.size() == 1 && two->notes.begin()->second.pitch == 52 && two->more == host::Answer::Yes);
    CHECK(s.cubase.part(s.chorus)->notes.begin()->second.pitch == 40);          // its own notes, not shared ones
    const std::vector<Change>& shown = s.w.shown.steps;
    CHECK(shown[0].title == "Copy part Verse on Bass" && shown[0].rows[0].newValue->text == "bars 9 to 12" && shown[0].effect == Effect::Create);
    CHECK(s.step(0)["id"].str().starts_with("m-"));
    s.later();
    s.putBack();
    CHECK(s.cubase.track("Bass")->parts.size() == 2 && s.cubase.track("Old bass") && s.w.windowState() == TaskState::PutBack);

    Song m;                                 // the same without Cubase's Undo
    m.cubase.part(m.chorus)->more = host::Answer::Yes;
    m.run("[{'kind':'part.copy'," + m.of(m.chorus) + ",'times':3,'track':'" + host::trackId(m.drums) + "','bar':1,'as':'$c'},{'kind':'part.mute','part':'$c-2','mute':true}]");
    CHECK(m.cubase.track("Drums")->parts.size() == 3 && m.w.totals().find("3 new MIDI parts") != std::string::npos && m.w.shown.steps[0].title == "Copy part Chorus from Bass to Drums");
    int muted = 0;
    for (const auto& [id, p] : m.cubase.track("Drums")->parts) muted += p.muted && p.start == 16;
    CHECK(muted == 1);
    m.later();
    m.cubase.edit("his", [](Fake& c) { c.addTrack(Fake::kMidi, "New"); });
    m.putBack();
    CHECK(m.cubase.track("Drums")->parts.empty() && m.w.windowState() == TaskState::PutBack);
}

void parts()
{
    Song s;
    s.run("[{'kind':'part.move'," + s.of(s.chorus) + ",'bar':9,'bars':2},{'kind':'part.rename'," + s.of(s.chorus) + ",'name':'Bridge'},{'kind':'part.mute'," + s.of(s.chorus) + ",'mute':true},"
          "{'kind':'part.copy'," + s.of(s.chorus) + "}]");
    Fake::Part p = *s.cubase.part(s.chorus);
    CHECK(p.start == 32 && p.end == 40 && p.name == "Bridge" && p.muted && s.w.windowState() == TaskState::Done);
    const std::vector<Change>& shown = s.w.shown.steps;
    CHECK(shown[0].title == "Move part Chorus on Bass" && shown[0].rows[0].oldValue->text == "bars 5 to 8" && shown[0].rows[0].newValue->text == "bars 9 to 10");
    CHECK(shown[2].rows[0].oldValue->text == "not muted" && shown[3].rows[0].newValue->text == "bars 11 to 12");       // behind where it is then
    s.later();
    s.cubase.edit("his", [](Fake& c) { c.addTrack(Fake::kMidi, "New"); });
    s.putBack();
    p = *s.cubase.part(s.chorus);
    CHECK(p.start == 16 && p.end == 32 && p.name == "Chorus" && !p.muted && s.cubase.track("Bass")->parts.size() == 2 && s.w.windowState() == TaskState::PutBack);

    Song c;                                 // he moves it himself between the question and the click
    c.propose("[{'kind':'part.move'," + c.of(c.verse) + ",'bar':20}]");
    c.cubase.part(c.verse)->start = 1;
    c.w.click();
    CHECK(c.cubase.part(c.verse)->start == 1 && c.stepState(0) != "applied");
    CHECK(c.refused("[{'kind':'part.move'," + c.of(c.chorus) + ",'bar':99}]").starts_with("out_of_range") && c.refused("[{'kind':'part.copy'," + c.of(c.chorus) + ",'times':64}]").starts_with("out_of_range"));
    CHECK(c.refused("[{'kind':'part.copy'," + c.of(c.chorus) + ",'track':'" + host::trackId(c.vox) + "'}]").starts_with("wrong_kind"));
}

void tracks()
{
    Song s;
    s.cubase.track("Drums")->color = 1;
    s.cubase.turn();
    s.run("[{'kind':'track.create','type':'midi','name':'Lead','as':'$lead'},{'kind':'track.colour','track':'$lead','colour':'red'},{'kind':'track.move','track':'$lead','above':'" + host::trackId(s.bass) + "'},"
          "{'kind':'track.colour'," + s.on(s.drums) + ",'colour':'#1010F0'},{'kind':'track.move'," + s.on(s.vox) + ",'above':'" + host::trackId(s.bass) + "'}]");
    const auto names = [&] {
        std::string all;
        for (const auto& t : s.cubase.tracks) all += t.name + ' ';
        return all;
    };
    CHECK(names() == "Lead Vox Bass Drums " && s.cubase.track("Lead")->color == 0 && s.cubase.track("Drums")->color == 2 && s.w.windowState() == TaskState::Done);
    const std::vector<Change>& shown = s.w.shown.steps;
    CHECK(shown[3].rows[0].oldValue->text == "Green, #00FF00" && shown[3].rows[0].newValue->text == "Blue, #0000FF" && shown[4].title == "Move track Vox above Bass" && shown[4].rows[0].oldValue->text == "at the end");
    s.later();
    s.cubase.edit("his", [](Fake& c) { c.track("Bass")->name = "Low"; });
    s.putBack();
    CHECK(s.cubase.track("Drums")->color == 1 && !s.cubase.track("Lead") && names() == "Low Drums Vox ");
    CHECK(s.refused("[{'kind':'track.colour'," + s.on(s.drums) + ",'colour':'mauve'}]").find("Red, Green, Blue") != std::string::npos);
    CHECK(s.refused("[{'kind':'track.move'," + s.on(s.vox) + "}]").starts_with("no_change"));

    // A core that knows only the list sees names and order later than the edit; and Drums is above Vox before the task and after it.
    Song l;
    l.cubase.noTree = true;
    l.cubase.listLate = 10;
    const auto rows = [&] {
        std::string all;
        for (const auto& t : l.cubase.tracks) all += t.name + ' ';
        return all;
    };
    l.run("[{'kind':'track.rename'," + l.on(l.vox) + ",'name':'Voice'},{'kind':'track.move'," + l.on(l.vox) + ",'above':'" + host::trackId(l.bass) + "'},"
          "{'kind':'track.move'," + l.on(l.drums) + ",'above':'" + host::trackId(l.vox) + "'}]");
    CHECK(rows() == "Drums Voice Bass " && l.w.windowState() == TaskState::Done);
    l.his();
    l.putBack();
    CHECK(rows() == "Bass Drums Vox " && l.w.windowState() == TaskState::PutBack);
    l.cubase.listLate = 100000;             // one that never shows is still said
    l.run("[{'kind':'track.rename'," + l.on(l.vox) + ",'name':'Voice'}]");
    CHECK(l.result()["state"].str() == "done" && l.result()["reason"].str() == "not_all" && l.stepState(0) == "not_confirmed" && l.w.heading() == "Not all as asked");
}

// Hidden, or in a closed folder: they can be changed like the others, and moved.
void outOfSight()
{
    Song s;
    const uint64_t folder = s.cubase.addTrack(Fake::kFolder, "Drums bus"), stack = s.cubase.addTrack(Fake::kFolder, "Stack");
    const uint64_t kick = s.cubase.addTrack(Fake::kAudio, "Kick"), snare = s.cubase.addTrack(Fake::kAudio, "Snare"), serum = s.cubase.addTrack(Fake::kInstrument, "Serum 2");
    s.cubase.track(folder)->closed = s.cubase.track(stack)->closed = s.cubase.track(stack)->stack = true;
    s.cubase.track(kick)->folder = s.cubase.track(snare)->folder = folder;
    s.cubase.track(serum)->folder = stack;
    s.cubase.track(s.vox)->hidden = true;
    // Cubase's order: a folder before what is in it
    std::stable_partition(s.cubase.tracks.begin(), s.cubase.tracks.end(), [&](const auto& t) { return t.handle != stack && t.handle != serum; });
    s.cubase.turn();
    const auto names = [&] {
        std::string all;
        for (const auto& t : s.cubase.tracks) all += t.name + ' ';
        return all;
    };
    CHECK(names() == "Bass Drums Vox Drums bus Kick Snare Stack Serum 2 ");
    s.run("[{'kind':'track.rename'," + s.on(snare) + ",'name':'Clap'},{'kind':'track.move'," + s.on(snare) + ",'above':'" + host::trackId(kick) + "'},{'kind':'track.colour'," + s.on(s.vox) + ",'colour':'red'},"
          "{'kind':'mix.set'," + s.on(s.vox) + ",'volume':'-3 dB'},{'kind':'part.create'," + s.on(stack) + ",'bar':1,'bars':4,'as':'$chords'},{'kind':'notes.write','part':'$chords','notes':[[60,1,1,4,100]]}]");
    CHECK(names() == "Bass Drums Vox Drums bus Clap Kick Stack Serum 2 " && s.w.windowState() == TaskState::Done && s.cubase.track("Vox")->color == 0);
    CHECK(s.cubase.track(stack)->parts.size() == 1 && s.cubase.track(serum)->parts.empty());
    s.later();
    s.his();
    s.putBack();
    CHECK(names() == "Bass Drums Vox Drums bus Kick Snare Stack Serum 2 " && s.w.windowState() == TaskState::PutBack && s.cubase.track(stack)->parts.empty());

    CHECK(s.refused("[{'kind':'track.move'," + s.on(snare) + "}]").starts_with("no_change"));
    CHECK(s.refused("[{'kind':'track.move'," + s.on(stack) + "}]").starts_with("wrong_kind") && s.refused("[{'kind':'track.move'," + s.on(serum) + ",'folder':'none'}]").starts_with("wrong_kind"));
    CHECK(s.refused("[{'kind':'track.delete'," + s.on(folder) + "}]").starts_with("not_empty") && s.refused("[{'kind':'track.delete'," + s.on(stack) + "}]").starts_with("wrong_kind"));
    for (uint64_t f : { folder, stack }) {
        CHECK(s.refused("[{'kind':'track.rename'," + s.on(f) + ",'name':'x'}]").starts_with("wrong_kind"));
        CHECK(s.refused("[{'kind':'mix.set'," + s.on(f) + ",'volume':'-3 dB'}]").find("take the tracks in it") != std::string::npos);
    }
    CHECK(s.refused("[{'kind':'part.create'," + s.on(folder) + ",'bar':1,'bars':4}]").starts_with("wrong_kind"));
}

// What he has selected, and only that is changed.
void selection()
{
    Song s;
    s.cubase.part(s.verse)->selected = true;
    s.cubase.part(s.verse)->notes.begin()->second.selected = true;
    const host::Context c = host::readContext();
    CHECK(c.selectedParts == 1 && c.parts.size() == 1 && c.parts[0].id == host::partId(s.verse) && c.parts[0].name == "Verse" && c.parts[0].track == host::trackId(s.bass));
    s.run("[{'kind':'notes.change'," + s.of(s.verse) + ",'selected':true,'velocity':20}]");
    int soft = 0;
    for (const auto& [id, n] : s.cubase.part(s.verse)->notes) soft += n.velocity == 20;
    CHECK(soft == 1);
}

// Their names: given with the version, and changed later, the active one or not.
void versionNames()
{
    Song s;
    const auto name = [&](size_t i) { return s.cubase.track("Bass")->versions[i].name; };
    CHECK(s.refused("[{'kind':'version.rename'," + s.on(s.bass) + ",'name':'First'}]").starts_with("one_version: "));
    s.run("[{'kind':'version.create'," + s.on(s.bass) + ",'copy':true,'name':'Thirds'}]");
    CHECK(s.w.windowState() == TaskState::Done && name(0) == "v1" && name(1) == "Thirds" && s.w.shown.steps[0].rows[0].newValue->text == "\"Thirds\", a copy of \"v1\"");
    s.later();
    s.run("[{'kind':'version.rename'," + s.on(s.bass) + ",'version':1,'name':'First'},{'kind':'version.rename'," + s.on(s.bass) + ",'name':'Sixths'}]");
    CHECK(name(0) == "First" && name(1) == "Sixths" && s.cubase.track("Bass")->version == 1 && s.w.shown.steps[0].title == "Rename track version v1 of Bass");
    s.later();
    s.cubase.edit("his", [](Fake& c) { c.track("Bass")->versions[1].name = "Fifths"; });
    s.later();
    s.putBack();                            // without Cubase's Undo; what he has called it stays
    CHECK(name(0) == "v1" && name(1) == "Fifths" && s.stepState(1) == "changed_since" && s.w.windowState() == TaskState::PutBackPart);
    s.later();
    s.run("[{'kind':'version.rename'," + s.on(s.bass) + ",'version':1,'name':'Again'}]");
    s.later();
    s.putBack();
    CHECK(name(0) == "v1" && s.w.windowState() == TaskState::PutBack);

    const auto rename = [&](const std::string& what) { return s.refused("[{'kind':'version.rename'," + s.on(s.bass) + what + "}]"); };
    CHECK(rename(",'name':'Fifths'").starts_with("no_change: ") && rename(",'name':' '").starts_with("bad_name: ") && rename(",'version':3,'name':'x'").starts_with("out_of_range: "));
    CHECK(s.refused("[{'kind':'version.create'," + s.on(s.bass) + ",'copy':true,'name':''}]").starts_with("bad_name: "));
}

// An alternative that leaves what is there as it is.
void versions()
{
    Song s;
    s.run("[{'kind':'version.create'," + s.on(s.bass) + ",'copy':true},{'kind':'notes.change'," + s.of(s.verse) + ",'transpose':12},{'kind':'part.delete'," + s.of(s.chorus) + "},"
          "{'kind':'part.copy'," + s.of(s.verse) + ",'bar':5}]");
    const auto pitch = [](const Fake::Part& p) { return p.notes.begin()->second.pitch; };
    Fake::Track t = *s.cubase.track("Bass");
    CHECK(s.w.windowState() == TaskState::Done && t.versions.size() == 2 && t.version == 1 && t.parts.size() == 2 && !t.parts.count(s.verse));
    for (const auto& [id, p] : t.parts) CHECK(p.notes.size() == 2 && pitch(p) == 48);
    CHECK(t.versions[0].parts.size() == 2 && pitch(t.versions[0].parts[s.verse]) == 36);
    CHECK(s.w.shown.steps[0].title == "New version of track Bass" && s.w.shown.steps[0].rows[0].newValue->text == "a copy of \"v1\"");
    s.later();
    s.putBack();
    CHECK(s.cubase.track("Bass")->versions.empty() && s.cubase.part(s.verse) && s.w.windowState() == TaskState::PutBack);

    Song l;                                 // without Cubase's Undo
    l.run("[{'kind':'version.create'," + l.on(l.bass) + ",'copy':false},{'kind':'part.create'," + l.on(l.bass) + ",'bar':1,'bars':2}]");
    CHECK(l.cubase.track("Bass")->parts.size() == 1 && l.w.shown.steps[1].warning.empty());
    l.later();
    l.cubase.edit("his", [](Fake& c) { c.addTrack(Fake::kMidi, "New"); });
    l.putBack();
    CHECK(l.cubase.track("Bass")->versions.size() == 1 && l.cubase.track("Bass")->parts.size() == 2 && l.cubase.part(l.verse) && l.w.windowState() == TaskState::PutBack);
    CHECK(l.refused("[{'kind':'part.delete'," + l.of(l.verse) + "},{'kind':'version.create'," + l.on(l.bass) + ",'copy':true}]").starts_with("wrong_order"));
    CHECK(l.refused("[{'kind':'version.create'," + l.on(l.bass) + ",'copy':false},{'kind':'part.delete'," + l.of(l.verse) + "}]").starts_with("other_version"));

    Song w;                                 // back and forth
    w.run("[{'kind':'version.create'," + w.on(w.bass) + ",'copy':false}]");
    w.run("[{'kind':'version.switch'," + w.on(w.bass) + ",'version':1}]");
    CHECK(w.cubase.part(w.verse) && w.w.shown.steps[0].rows[0].oldValue->text == "v2" && w.w.shown.steps[0].rows[0].newValue->text == "v1");
    w.later();
    w.putBack();
    CHECK(!w.cubase.part(w.verse) && w.cubase.track("Bass")->version == 1);
    CHECK(w.refused("[{'kind':'version.switch'," + w.on(w.bass) + ",'version':3}]").starts_with("out_of_range"));

    Song a;                                 // his switch away from the alternative does not take it away
    a.run("[{'kind':'version.create'," + a.on(a.bass) + ",'copy':false},{'kind':'part.create'," + a.on(a.bass) + ",'bar':1,'bars':2,'name':'Alt','as':'$n'},{'kind':'notes.write','part':'$n','notes':[[36,1,1,1,100]]}]");
    a.later();
    a.cubase.edit("his", [](Fake& c) {
        Fake::Track& bass = *c.track("Bass");
        std::swap(bass.versions[1].parts, bass.parts);
        std::swap(bass.versions[0].parts, bass.parts);
        bass.version = 0;
    });
    a.later();
    CHECK(a.cubase.part(a.verse) && a.stepState(1) == "done" && a.stepState(2) == "done" && a.w.windowState() == TaskState::Done);
    a.putBack();
    CHECK(a.stepState(2) == "kept" && a.step(2)["why"].str() == "The part is in a version of its track that is not active now." && a.stepState(0) == "changed_since" && a.cubase.track("Bass")->versions.size() == 2);
}

} // namespace

void reworkTests()
{
    songTask();
    parts();
    tracks();
    outOfSight();
    selection();
    versionNames();
    versions();
    deletions();
    rename();
    refusals();
}
