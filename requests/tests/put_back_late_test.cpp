// A deletion that is put back when it is no longer the newest change: what was deleted is written anew.
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using Fake = host::FakeCubase;

// "Bass" with "Verse" of three notes, and "Drums".
struct Song : SongWorld {
    uint64_t bass, drums, verse;
    Song()
    {
        bass = cubase.addTrack(Fake::kMidi, "Bass");
        drums = cubase.addTrack(Fake::kInstrument, "Drums");
        verse = cubase.addPart(bass, 0, 16, "Verse");
        for (int i = 0; i < 3; ++i) cubase.addNote(verse, { (double)i, 1, 36 + i, 100, 0 });
    }
    std::string part() const { return "'part':'" + host::partId(verse) + "'"; }
    std::string deletes() const { return "{'kind':'part.delete'," + part() + "}"; }
    void hisWork() { cubase.edit("his", [](Fake& c) { c.addTrack(Fake::kMidi, "New"); }); }
    std::map<uint64_t, Fake::Part>& parts() { return cubase.track("Bass")->parts; }
    std::string pitches()
    {
        std::vector<int> all;
        for (const auto& [id, n] : parts().begin()->second.notes) all.push_back(n.pitch);
        std::sort(all.begin(), all.end());
        std::string out;
        for (int p : all) out += std::to_string(p) + ' ';
        return out;
    }
};

void aPart()
{
    Song s;
    Fake::Part& was = *s.cubase.part(s.verse);
    was.more = host::Answer::Yes;
    was.muted = was.selected = true;
    s.run("[" + s.deletes() + "]");
    CHECK(s.parts().empty() && s.cubase.kept.size() == 1 && s.w.windowState() == TaskState::Done);
    CHECK(s.w.shown.steps[0].note == "Put back is exact only as the newest change");
    s.hisWork();
    s.putBack();
    CHECK(s.parts().size() == 1 && s.w.windowState() == TaskState::PutBack && s.step(0)["why"].str() == "it came back as a copy");
    const auto& [id, p] = *s.parts().begin();
    CHECK(id != s.verse && p.name == "Verse" && p.start == 0 && p.notes.size() == 3 && p.muted && !p.selected && p.more == host::Answer::Yes);

    Song e;                                 // the exact way first, where it still goes
    e.run("[" + e.deletes() + "]");
    e.putBack();
    CHECK(e.cubase.part(e.verse) && e.cubase.rows.empty() && e.w.windowState() == TaskState::PutBack && e.step(0)["why"].isNull());
}

// An older round knows it as the copy, and as the part itself once that is there again.
void olderRound()
{
    Song s;
    s.run("[{'kind':'part.rename'," + s.part() + ",'name':'Hook'},{'kind':'notes.change'," + s.part() + ",'transpose':12},{'kind':'notes.delete'," + s.part() + ",'lowest':50}]");
    s.w.finish();
    s.run("[" + s.deletes() + "]");
    s.hisWork();
    s.later();
    s.putBack();
    s.w.finish();
    CHECK(s.parts().size() == 1 && s.parts().begin()->first != s.verse && s.parts().begin()->second.name == "Hook" && s.pitches() == "48 49 ");
    s.later();
    s.w.desk->goBack(kStudio, "r1", { false, { 1, 2, 3 } });
    s.w.run();
    CHECK(s.parts().begin()->second.name == "Verse" && s.pitches() == "36 37 38 ");
    for (int i = 0; i < 3; ++i) s.cubase.undo();                // both, and what he did: the round is as it was before the deletion ...
    s.cubase.undo();                                            // ... which goes as well
    s.later();
    CHECK(s.parts().begin()->first == s.verse && s.parts().begin()->second.name == "Hook" && s.pitches() == "48 49 ");
    s.w.desk->goBack(kStudio, "r1", { false, { 1, 2, 3 } });
    s.w.run();
    CHECK(s.parts().begin()->second.name == "Verse" && s.pitches() == "36 37 38 ");
}

void whereItCannot()
{
    Song t;                                 // his track is gone
    t.run("[" + t.deletes() + "]");
    t.cubase.edit("his", [](Fake& c) { c.tracks.erase(c.tracks.begin()); });
    t.putBack();
    CHECK(t.stepState(0) == "kept" && t.step(0)["why"].str() == "Its track is not in the project any more.");

    Song v;                                 // his new version of the track is active: not into that one
    v.run("[" + v.deletes() + "]");
    v.cubase.edit("his", [](Fake& c) {
        Fake::Track& t = c.tracks.front();
        t.versions = { { "v1", 1, t.parts }, { "v2", 2, {} } };
        t.version = 1;
        t.parts.clear();
    });
    v.later();
    v.putBack();
    CHECK(v.parts().empty() && v.stepState(0) == "kept" && v.step(0)["why"].str() == "It was in a version of its track that is not active now.");
    v.cubase.edit("his", [](Fake& c) { c.tracks.front().version = 0; });
    v.later();
    v.putBack();
    CHECK(v.parts().size() == 1 && v.w.windowState() == TaskState::PutBack);

    Song p;                                 // another project: what was kept is dropped
    const uint64_t song = p.cubase.key;
    p.run("[" + p.deletes() + "]");
    p.cubase.openProject("Other");
    p.later();
    CHECK(p.cubase.kept.empty());
    p.cubase.switchTo(song);
    p.later();
    p.later();
    p.putBack();
    CHECK(p.parts().empty() && p.stepState(0) == "kept" && p.step(0)["why"].str() == "The part cannot be brought back since another project was active.");

    Song q;                                 // a track says it before
    q.run("[{'kind':'track.delete','track':'" + host::trackId(q.drums) + "'}]");
    CHECK(q.w.shown.steps[0].note == "Put back only as the newest change" && q.cubase.kept.empty());
}

// It takes up memory: it ends with the task, when 200 others came after it.
void itsEnd()
{
    Song s;
    s.run("[" + s.deletes() + "]");
    for (int i = 0; i < 200; ++i) s.run("[{'kind':'track.rename','track':'" + host::trackId(s.bass) + "','name':'Bass " + std::to_string(i) + "'}]");
    CHECK(s.cubase.kept.empty());
}

void notes()
{
    Song s;
    s.run("[{'kind':'notes.delete'," + s.part() + ",'lowest':37}]");
    CHECK(s.pitches() == "36 " && s.w.shown.steps[0].note == "Put back is exact only as the newest change");
    s.hisWork();
    s.putBack();
    CHECK(s.pitches() == "36 37 38 " && s.w.windowState() == TaskState::PutBack && s.step(0)["why"].str() == "written anew, without mute and selection");

    Song c;                                 // changed first: they come back as they were before the task
    c.run("[{'kind':'notes.change'," + c.part() + ",'transpose':12},{'kind':'notes.delete'," + c.part() + ",'lowest':50}]");
    CHECK(c.pitches() == "48 49 ");
    c.hisWork();
    c.putBack();
    CHECK(c.pitches() == "36 37 38 " && c.w.windowState() == TaskState::PutBack);

    {                                               // he has made the part shorter since: a note behind its end comes back too
        Song o;
        o.run("[{'kind':'notes.delete'," + o.part() + ",'lowest':38}]");
        o.cubase.part(o.verse)->end = 2;
        o.hisWork();
        o.putBack();
        CHECK(o.pitches() == "36 37 38 " && o.w.windowState() == TaskState::PutBack);
    }
    for (const bool all : { false, true }) {        // a note before its part, and the part is at the start of the project now: no room
        Song o;
        o.cubase.part(o.verse)->start = 4;          // the three lie before it
        o.cubase.addNote(o.verse, { 5, 1, 60, 100, 0 });
        o.run("[{'kind':'notes.delete'," + o.part() + ",'notes':[[36,1,1]" + (all ? "" : ",[60,2,2]") + "]}]");
        host::FakeCubase::Part& p = *o.cubase.part(o.verse);
        p.start -= 4, p.end -= 4;                   // he moves it
        for (auto& [id, n] : p.notes) n.start -= 4;
        o.hisWork();
        o.putBack();
        CHECK(o.stepState(0) == "kept" && o.pitches() == "37 38 60 ");
        CHECK(o.step(0)["why"].str() == (all ? "The notes would lie before the start of the project now, and only Cubase's own Undo brings them back."
                                             : "1 note would lie before the start of the project and cannot be written again."));
    }

    for (const bool newest : { true, false }) {     // what the task had written itself does not come back
        Song w;
        w.run("[{'kind':'notes.write'," + w.part() + ",'notes':[[90,1,1,1,100],[91,1,2,1,100]]},{'kind':'notes.delete'," + w.part() + ",'lowest':91},{'kind':'notes.delete'," + w.part() + ",'highest':36}]");
        CHECK(w.pitches() == "37 38 90 ");
        if (!newest) w.hisWork();
        w.putBack();
        CHECK(w.pitches() == "36 37 38 " && w.w.windowState() == TaskState::PutBack);
    }
}

} // namespace

void putBackLateTests()
{
    aPart();
    olderRound();
    whereItCannot();
    itsEnd();
    notes();
}
