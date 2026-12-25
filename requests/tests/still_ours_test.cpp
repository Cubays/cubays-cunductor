// Put back takes away only what is still exactly as the task has left it. What nobody can tell counts as his.
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using Fake = host::FakeCubase;
using host::Answer;

struct Song : SongWorld {
    uint64_t bass, drums, vox, verse;
    Song()
    {
        bass = cubase.addTrack(Fake::kMidi, "Bass");
        drums = cubase.addTrack(Fake::kInstrument, "Drums");
        vox = cubase.addTrack(Fake::kAudio, "Vox");
        verse = cubase.addPart(bass, 0, 16, "Verse");
        for (int i = 0; i < 3; ++i) cubase.addNote(verse, { (double)i, 1, 36 + i, 100, 0 });
    }
    std::string on(uint64_t t) const { return "'track':'" + host::trackId(t) + "'"; }
    std::string part() const { return "'part':'" + host::partId(verse) + "'"; }
    std::string why(size_t i) { return step(i)["why"].str(); }
};
void elsewhere(Fake& c) { c.addTrack(Fake::kMidi, "New"); }

void aVersion()
{
    const struct { bool audio, copy; void (*his)(Fake&); } kHis[] = {
        { true, false, [](Fake& c) { c.track("Vox")->events = "a recording"; } },
        { true, true, [](Fake& c) { c.track("Vox")->events += ", cut"; } },
        { false, true, [](Fake& c) { c.track("Bass")->parts.begin()->second.inside = "a CC curve"; } },
        { false, true, [](Fake& c) { c.track("Bass")->parts.begin()->second.expression = 1; } },
        { false, false, [](Fake& c) { c.track("Bass")->events = "a pattern"; } },
    };
    for (const auto& his : kHis) {
        Song s;
        s.cubase.track(s.vox)->events = "a take";
        s.run("[{'kind':'version.create'," + s.on(his.audio ? s.vox : s.bass) + ",'copy':" + (his.copy ? "true" : "false") + "}]");
        s.cubase.edit("his", his.his);
        s.later();
        s.putBack();
        CHECK(s.cubase.track(his.audio ? "Vox" : "Bass")->versions.size() == 2 && s.stepState(0) == "changed_since" && s.why(0) == "The new version was changed.");
    }
    for (const bool copy : { true, false }) {       // as it was: his work was somewhere else
        Song s;
        s.cubase.track(s.vox)->events = "a take";
        s.run("[{'kind':'version.create'," + s.on(s.vox) + ",'copy':" + (copy ? "true" : "false") + "}]");
        s.cubase.edit("his", elsewhere);
        s.putBack();
        CHECK(s.cubase.track("Vox")->versions.size() == 1 && s.cubase.track("Vox")->events == "a take" && s.w.windowState() == TaskState::PutBack);
    }
    for (const bool newest : { true, false }) {     // it cannot be told: only as the newest change, which nothing came after
        Song s;
        s.cubase.contentFails = true;
        s.run("[{'kind':'version.create'," + s.on(s.bass) + ",'copy':true}]");
        if (!newest) s.cubase.edit("his", elsewhere);
        s.putBack();
        CHECK(s.cubase.track("Bass")->versions.empty() == newest && s.stepState(0) == (newest ? "put_back" : "kept"));
        if (!newest) CHECK(s.why(0) == "It cannot be read whether the new version was changed since.");
    }
}

void theWayBack()
{
    Song s;                                 // he has deleted another one before it: the numbers of the list are others now
    s.run("[{'kind':'version.create'," + s.on(s.bass) + ",'copy':true}]");
    s.run("[{'kind':'version.create'," + s.on(s.bass) + ",'copy':true}]");
    const int second = s.cubase.track("Bass")->versions[1].id;
    s.cubase.edit("his", [](Fake& c) {
        auto& t = *c.track("Bass");
        t.versions.erase(t.versions.begin());
        --t.version;
    });
    s.putBack();
    CHECK(s.cubase.track("Bass")->versions.size() == 1 && s.cubase.track("Bass")->versions[0].id == second && s.w.windowState() == TaskState::PutBack);

    Song n;                                 // or that very one
    n.run("[{'kind':'version.create'," + n.on(n.bass) + ",'copy':true}]");
    n.cubase.edit("his", [](Fake& c) {
        auto& t = *c.track("Bass");
        t.versions.erase(t.versions.begin());
        --t.version;
    });
    n.putBack();
    CHECK(n.cubase.track("Bass")->versions.size() == 1 && n.why(0) == "The version that was active before is not on the track any more.");
}

// Undo gives the number of the version back, and the next one he makes has it.
void hisOwnVersion()
{
    Song s;
    s.run("[{'kind':'version.create'," + s.on(s.bass) + ",'copy':true}]");
    const int number = s.cubase.track("Bass")->versions[1].id;
    s.cubase.undo();
    s.later();
    CHECK(s.w.windowState() == TaskState::PutBack);
    s.cubase.redo();                        // ours again
    s.later();
    CHECK(s.w.windowState() == TaskState::Done);
    s.cubase.undo();
    s.later();
    s.cubase.edit("his", [](Fake& c) {
        auto& t = *c.track("Bass");
        t.versions = { { "v1", 1, t.parts, {} }, { "v2", 2, {}, {} } };
        t.version = 1;
    });
    CHECK(s.cubase.track("Bass")->versions[1].id == number);
    s.later();
    CHECK(s.w.windowState() == TaskState::PutBack && s.stepState(0) == "put_back" && !s.w.offers("Put back"));
}

void aCopy()
{
    void (*const kHis[])(Fake&) = {
        [](Fake& c) { c.track("Drums")->parts.begin()->second.notes.begin()->second.pitch = 50; },
        [](Fake& c) { c.track("Drums")->parts.begin()->second.inside = "another CC curve"; },
        [](Fake& c) { c.track("Drums")->parts.begin()->second.notes.erase(c.track("Drums")->parts.begin()->second.notes.begin()); },
        [](Fake& c) { c.addNote(c.track("Drums")->parts.begin()->first, { 5, 1, 50, 90, 0 }); },
    };
    for (const auto his : kHis) {
        Song s;
        s.cubase.part(s.verse)->more = Answer::Yes;
        s.run("[{'kind':'part.copy'," + s.part() + "," + s.on(s.drums) + ",'bar':1,'as':'$c'},{'kind':'notes.change','part':'$c','transpose':12}]");
        s.cubase.edit("his", his);
        s.putBack();
        CHECK(s.cubase.track("Drums")->parts.size() == 1 && s.w.windowState() == TaskState::PutBackPart && s.stepState(0) != "put_back");
    }
    Song u;                                 // the whole part is what the task made, also where the notes are left alone
    u.run("[{'kind':'part.copy'," + u.part() + "," + u.on(u.drums) + ",'bar':1}]");
    u.cubase.edit("his", kHis[0]);
    u.putBack();
    CHECK(u.cubase.track("Drums")->parts.size() == 1 && u.stepState(0) == "changed_since" && u.why(0) == "What is in the part was changed.");

    Song s;                                 // as it was
    s.cubase.part(s.verse)->more = Answer::Yes;
    s.run("[{'kind':'part.copy'," + s.part() + "," + s.on(s.drums) + ",'bar':1,'as':'$c'},{'kind':'notes.change','part':'$c','transpose':12}]");
    s.cubase.edit("his", elsewhere);
    s.putBack();
    CHECK(s.cubase.track("Drums")->parts.empty() && s.w.windowState() == TaskState::PutBack);
}

void sharedCopies()
{
    const struct { const char* step; const char* warning; const char* since; } kSteps[] = {
        { "{'kind':'notes.change',%,'transpose':12}", "The part has shared copies: the change will be heard in 3 places.", "The part has shared copies now, and they would be changed too." },
        { "{'kind':'notes.delete',%,'lowest':38}", "The part has shared copies: the notes will be gone in 3 places.", "The part has shared copies now, and they would get the notes too." },
    };
    for (const auto& k : kSteps) {
        std::string task = std::string("[") + k.step + "]";
        Song s;
        task.replace(task.find('%'), 1, s.part());
        s.cubase.part(s.verse)->copies = { Answer::Yes, 3 };
        s.propose(task);
        CHECK(s.w.shown.steps[0].warning == k.warning);
        s.cubase.part(s.verse)->copies = { Answer::Yes, 4 };        // one more between the window and the click
        s.w.click();
        CHECK(s.w.windowState() == TaskState::Refused && s.cubase.rows.empty());

        Song p;
        task = std::string("[") + k.step + "]";
        task.replace(task.find('%'), 1, p.part());
        p.run(task);
        CHECK(p.w.shown.steps[0].warning.empty() && p.w.windowState() == TaskState::Done);
        p.cubase.edit("his", [](Fake& c) { c.track("Bass")->parts.begin()->second.copies = { Answer::Yes, 2 }; });
        const size_t rows = p.cubase.rows.size();
        p.putBack();
        CHECK(p.cubase.rows.size() == rows && p.stepState(0) == "changed_since" && p.why(0) == k.since);
    }
}

// A note does not show it.
void noteExpression()
{
    Song s;
    s.cubase.part(s.verse)->expression = 2;
    const std::string task = "[{'kind':'notes.write'," + s.part() + ",'notes':[[60,2,1,1,100]]}]";
    s.run(task);
    s.cubase.edit("his", [](Fake& c) { c.track("Bass")->parts.begin()->second.expression = 3; });
    s.putBack();
    CHECK(s.cubase.part(s.verse)->notes.size() == 4 && s.stepState(0) == "changed_since" && s.why(0) == "There is more note expression in the part than before, and the notes would take theirs along.");

    Song o;
    o.cubase.part(o.verse)->expression = 2;
    o.run("[{'kind':'notes.write'," + o.part() + ",'notes':[[60,2,1,1,100]]}]");
    o.cubase.edit("his", elsewhere);
    o.putBack();
    CHECK(o.cubase.part(o.verse)->notes.size() == 3 && o.w.windowState() == TaskState::PutBack);
}

void aMovedTrack()
{
    const auto rows = [](Song& s) {
        std::string all;
        for (const auto& t : s.cubase.tracks) all += t.name + ' ';
        return all;
    };
    Song s;                                 // to the end by the task, then to the middle by him
    s.cubase.addTrack(Fake::kMidi, "Keys");
    s.later();
    s.run("[{'kind':'track.move'," + s.on(s.bass) + "}]");
    CHECK(rows(s) == "Drums Vox Keys Bass ");
    s.cubase.edit("his", [](Fake& c) { std::rotate(c.tracks.begin() + 1, c.tracks.end() - 1, c.tracks.end()); });
    s.putBack();
    CHECK(rows(s) == "Drums Bass Vox Keys " && s.stepState(0) == "changed_since" && s.why(0) == "The track was moved.");

    Song o;                                 // he moves another one away from it
    o.cubase.addTrack(Fake::kMidi, "Keys");
    o.later();
    o.run("[{'kind':'track.move'," + o.on(o.vox) + ",'above':'" + host::trackId(o.bass) + "'}]");
    CHECK(rows(o) == "Vox Bass Drums Keys ");
    o.cubase.edit("his", [](Fake& c) { std::rotate(c.tracks.begin(), c.tracks.end() - 1, c.tracks.end()); });
    CHECK(rows(o) == "Keys Vox Bass Drums ");
    o.putBack();
    CHECK(rows(o).find("Vox Bass") == std::string::npos && o.w.windowState() == TaskState::PutBack);

    for (int visits = 0; visits < 2; ++visits) {        // to the top by the task, then into the folder there by him
        Song f;
        f.cubase.tracks.clear();
        const uint64_t folder = f.cubase.addTrack(Fake::kFolder, "F"), in = f.cubase.addTrack(Fake::kMidi, "f1");
        f.cubase.track(in)->folder = folder;
        f.cubase.addTrack(Fake::kMidi, "X");
        const uint64_t t = f.cubase.addTrack(Fake::kMidi, "T");
        f.later();
        f.run("[{'kind':'track.move'," + f.on(t) + ",'above':'" + host::trackId(folder) + "'}]");
        CHECK(rows(f) == "T F f1 X " && f.w.windowState() == TaskState::Done);
        f.cubase.edit("his", [](Fake& c) {
            std::rotate(c.tracks.begin(), c.tracks.begin() + 1, c.tracks.begin() + 2);
            c.track("T")->folder = c.track("F")->handle;
        });
        if (const uint64_t key = f.cubase.key; visits) {
            f.cubase.leaveProject();
            f.later();
            f.cubase.switchTo(key);
            f.later();
        }
        f.putBack();
        CHECK(rows(f) == "F T f1 X " && f.cubase.track("T")->folder == f.cubase.track("F")->handle);
        CHECK(f.stepState(0) == "changed_since" && f.why(0) == "The track was moved.");
    }
    Song r;                                 // moved in a folder and put back; then out of the folder by him
    r.cubase.tracks.clear();
    const uint64_t folder = r.cubase.addTrack(Fake::kFolder, "F"), one = r.cubase.addTrack(Fake::kMidi, "f1"), two = r.cubase.addTrack(Fake::kMidi, "f2");
    r.cubase.track(one)->folder = r.cubase.track(two)->folder = folder;
    r.cubase.addTrack(Fake::kMidi, "X");
    r.later();
    const std::string up = "[{'kind':'track.move'," + r.on(two) + ",'above':'" + host::trackId(one) + "'}]";
    r.run(up);
    CHECK(rows(r) == "F f2 f1 X ");
    r.his();
    r.putBack();
    CHECK(rows(r) == "F f1 f2 X " && r.w.windowState() == TaskState::PutBack);
    r.later();
    r.run(up);
    r.cubase.edit("his", [](Fake& c) { c.track("f2")->folder = 0; std::rotate(c.tracks.begin(), c.tracks.begin() + 1, c.tracks.begin() + 2); });
    r.putBack();
    CHECK(rows(r) == "f2 F f1 X " && r.stepState(0) == "changed_since");
}

} // namespace

void stillOursTests()
{
    aVersion();
    theWayBack();
    hisOwnVersion();
    aCopy();
    sharedCopies();
    noteExpression();
    aMovedTrack();
}
