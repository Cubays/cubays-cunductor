// A whole task: tracks, parts, notes and volumes, one click; then put back, or his own Undo.
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

std::string typical()
{
    std::string line, keys;
    for (int i = 0; i < 30; ++i) {
        const std::string at = std::to_string(1 + i / 4) + ',' + std::to_string(1 + i % 4) + ",0.5,100]";
        line += std::string(i ? "," : "") + "[36," + at;
        keys += std::string(i ? "," : "") + "[60," + at;
    }
    return "[{'kind':'track.create','type':'instrument','name':'Bass','as':'$bass'},{'kind':'part.create','track':'$bass','bar':1,'bars':8,'name':'Bass line','as':'$line'},"
           "{'kind':'notes.write','part':'$line','notes':[" + line + "]},{'kind':'mix.set','track':'$bass','volume':'-8 dB'},"
           "{'kind':'track.create','type':'instrument','name':'Keys','as':'$keys'},{'kind':'part.create','track':'$keys','bar':1,'bars':8,'name':'Chords','as':'$chords'},"
           "{'kind':'notes.write','part':'$chords','notes':[" + keys + "]},{'kind':'mix.set','track':'$keys','volume':'-10 dB'}]";
}

bool all(SongWorld& s, const char* state)
{
    for (size_t i = 0; i < 8; ++i)
        if (s.stepState(i) != state) return printf("  step %zu is %s: %s\n", i + 1, s.stepState(i).c_str(), s.step(i)["why"].str().c_str()), false;
    return true;
}

void putBackAll()
{
    SongWorld s;
    s.cubase.addTrack(host::FakeCubase::kAudio, "Vox");
    s.run(typical());
    CHECK(s.w.windowState() == TaskState::Done && all(s, "done") && s.cubase.rows.size() == 1 && s.cubase.writes == 2);
    CHECK(s.w.totals() == "2 new instrument tracks, 2 new MIDI parts, 60 new notes, 2 volumes changed");
    CHECK(s.cubase.track("Bass")->parts.begin()->second.notes.size() == 30 && s.cubase.channel(s.cubase.track("Keys")->handle).volume == -10);
    s.putBack();
    CHECK(s.cubase.tracks.size() == 1 && s.w.windowState() == TaskState::PutBack && all(s, "put_back"));
    CHECK(s.cubase.rows.empty());           // nothing came after it: its own row is undone, no new one
}

// His Ctrl+Z in Cubase takes all of it back; the window does not claim otherwise, and follows a redo.
void hisUndo()
{
    SongWorld s;
    s.run(typical());
    s.cubase.undo();
    s.later();
    CHECK(s.w.windowState() == TaskState::PutBack && all(s, "put_back") && s.result()["reason"].str() == "undone_in_cubase" && !s.w.offers("Put back"));
    CHECK(s.w.message().find("Undone or deleted in Cubase.") != std::string::npos);
    s.cubase.redo();
    s.later();
    CHECK(s.w.windowState() == TaskState::Done && all(s, "done") && s.w.offers("Put back") && s.result()["reason"].isNull());
    s.putBack();
    CHECK(s.cubase.tracks.empty() && s.w.windowState() == TaskState::PutBack);
    s.cubase.redo();                        // of what we took back
    s.later();
    CHECK(s.w.windowState() == TaskState::PutBackPart && s.stepState(0) == "kept" && s.step(0)["why"].str() == "It is in the project again, redone in Cubase.");
}

void inPart()
{
    SongWorld s;                            // his note in one part: that part and its track stay, the rest goes
    s.run(typical());
    s.cubase.edit("his", [](host::FakeCubase& c) { c.addNote(c.track("Bass")->parts.begin()->first, { 3.5, 0.5, 40, 90, 0 }); });
    s.putBack();
    CHECK(s.cubase.tracks.size() == 1 && s.cubase.track("Bass") && s.cubase.track("Bass")->parts.begin()->second.notes.size() == 1);
    CHECK(s.w.windowState() == TaskState::PutBackPart && s.stepState(1) == "changed_since" && s.stepState(0) == "kept" && s.stepState(2) == "put_back" && s.stepState(4) == "put_back");
    CHECK(s.cubase.rows.size() == 3);
    s.cubase.edit("his", [](host::FakeCubase& c) { c.track("Bass")->parts.begin()->second.notes.clear(); });
    s.putBack();
    CHECK(s.cubase.tracks.empty() && s.w.windowState() == TaskState::PutBack);

    SongWorld d;                            // he has deleted one of the tracks
    d.run(typical());
    d.cubase.edit("his", [](host::FakeCubase& c) { c.tracks.pop_back(); });
    d.later();
    CHECK(d.w.windowState() == TaskState::PutBackPart && d.stepState(4) == "put_back" && d.stepState(7) == "put_back" && d.stepState(0) == "done" && d.w.offers("Put back"));
    d.putBack();
    CHECK(d.cubase.tracks.empty() && d.w.windowState() == TaskState::PutBack);
}

// Cubase refuses in the middle of the edit: nothing of the song is there, the volumes are not tried, and the answer is plain.
void refusedInTheMiddle()
{
    SongWorld s;
    s.propose(typical());
    s.cubase.refuse = -1;
    s.w.click();
    CHECK(s.cubase.tracks.empty() && s.cubase.rows.empty() && s.cubase.writes == 0 && s.w.windowState() != TaskState::Done && !s.w.offers("Put back"));
    for (size_t i = 0; i < 8; ++i) CHECK(s.stepState(i) == "refused" || s.stepState(i) == "not_started");
}

// The client's words go into Cubase's Edit History as clean as into the window.
void titleInTheHistory()
{
    SongWorld s;
    const auto one = [&](const std::string& title) {
        const auto batch = std::make_shared<SongEdit>(host::readSong()->id);
        uint64_t id = 0;
        CHECK(batch->open().verdict == edit::Check::Verdict::Go && batch->close(title, id).verdict == edit::Check::Verdict::Go);
        return s.cubase.rows.back().title;
    };
    CHECK(one("Add\n a\x07 bass\xe2\x80\xae") == "Add a bass" && one("\xe2\x80\xae") == "Cunductor" && one(std::string(300, 'a')).size() <= 130);
}

} // namespace

void songTaskTests()
{
    putBackAll();
    hisUndo();
    inPart();
    refusedInTheMiddle();
    titleInTheHistory();
}
