// What is his stays his, also where the notes and parts do not show it; and a click counts only for what he has read.
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;
using host::Answer;

constexpr char kLine[] = "[{'kind':'track.create','type':'midi','name':'Keys','as':'$k'},{'kind':'part.create','track':'$k','bar':1,'bars':2,'name':'Line','as':'$p'},"
                         "{'kind':'notes.write','part':'$p','notes':[[60,1,1,1,100],[62,1,2,1,100]]}]";

C::Part& line(SongWorld& s) { return s.cubase.track("Keys")->parts.begin()->second; }

void moreInThePart()
{
    const struct { Answer answer; const char* state; const char* why; } kHis[] = {
        { Answer::Yes, "changed_since", "There is more in the part than notes now, for example controllers." },
        { Answer::Unknown, "kept", "It cannot be read whether there is more in the part than notes now, for example controllers." },
    };
    for (const auto& his : kHis) {
        SongWorld s;
        s.run(kLine);
        line(s).more = his.answer;
        s.his();
        s.putBack();
        CHECK(s.cubase.track("Keys") && s.cubase.track("Keys")->parts.size() == 1 && line(s).notes.empty() && s.w.windowState() == TaskState::PutBackPart);
        CHECK(s.stepState(2) == "put_back" && s.stepState(1) == his.state && s.step(1)["why"].str() == his.why && s.w.stepMessage(1) == his.why && s.stepState(0) == "kept");
    }
}

void moreOnTheTrack()
{
    const struct { Answer answer; const char* state; const char* why; } kHis[] = {
        { Answer::Yes, "changed_since", "There is more on the track now, for example automation, a send or EQ." },
        { Answer::Unknown, "kept", "It cannot be read whether there is more on the track now, for example automation, a send or EQ." },
    };
    for (const auto& his : kHis) {
        SongWorld s;
        s.run(kLine);
        s.cubase.track("Keys")->more = his.answer;
        s.his();
        s.putBack();
        CHECK(s.cubase.track("Keys") && s.cubase.track("Keys")->parts.empty() && s.w.windowState() == TaskState::PutBackPart && s.stepState(1) == "put_back" && s.stepState(2) == "put_back");
        CHECK(s.stepState(0) == his.state && s.step(0)["why"].str() == his.why && s.w.stepMessage(0) == his.why);
    }
}

void sharedPartOfHis()
{
    const struct { host::Copies copies; const char* warning; } kParts[] = {
        { { Answer::No, 1 }, "" },
        { { Answer::Yes, 3 }, "The part has shared copies: the notes will be heard in 3 places." },
        { { Answer::Yes, 0 }, "The part has shared copies: the notes will be heard in all of them." },
        { { Answer::Unknown, 0 }, "It cannot be read whether the part has shared copies. If it has, the notes will be heard in all of them." },
    };
    for (const auto& p : kParts) {
        SongWorld s;
        const uint64_t part = s.cubase.addPart(s.cubase.addTrack(C::kMidi, "Keys"), 0, 8, "Line");
        line(s).copies = p.copies;
        const std::string task = "[{'kind':'notes.write','part':'" + host::partId(part) + "','notes':[[60,1,1,1,100]]}]";
        s.propose(task);
        CHECK(s.w.shown.steps[0].warning == p.warning);
        s.w.click();
        CHECK(line(s).notes.size() == 1 && s.w.windowState() == TaskState::Done);
        s.putBack();
        CHECK(line(s).notes.empty() && s.w.windowState() == TaskState::PutBack);
        s.propose(task);                    // one more copy between the window and the click
        line(s).copies = { Answer::Yes, 7 };
        s.w.click();
        CHECK(line(s).notes.empty() && s.w.windowState() == TaskState::Refused);
        CHECK(s.w.stepMessage(0) == "The project has changed since the step was checked: shared copies of the part were made or removed.");
    }
    SongWorld s;                            // a copy he has made since would lose the notes too
    const uint64_t part = s.cubase.addPart(s.cubase.addTrack(C::kMidi, "Keys"), 0, 8, "Line");
    s.run("[{'kind':'notes.write','part':'" + host::partId(part) + "','notes':[[60,1,1,1,100]]}]");
    line(s).copies = { Answer::Yes, 2 };
    s.his();
    s.putBack();
    CHECK(line(s).notes.size() == 1 && s.stepState(0) == "changed_since" && s.step(0)["why"].str() == "The part has shared copies now, and they would lose the notes too.");
}

// What the task's own earlier step did is no copy of his.
void twoStepsInOnePart()
{
    for (const bool hisOnTop : { false, true }) {
        SongWorld s;
        s.cubase.versions = true;
        const uint64_t part = s.cubase.addPart(s.cubase.addTrack(C::kMidi, "Keys"), 0, 8, "Line");
        for (const double at : { 0.0, 1.0 }) s.cubase.addNote(part, { at, 0.5, 60, 100, 0 });
        const std::string id = host::partId(part);
        s.run("[{'kind':'notes.change','part':'" + id + "','velocity':50},{'kind':'notes.delete','part':'" + id + "','lowest':60},"
              "{'kind':'notes.write','part':'" + id + "','notes':[[62,1,1,1,100]]},{'kind':'controllers.write','part':'" + id + "','controller':1,'points':[[1,1,5]]},"
              "{'kind':'controllers.write','part':'" + id + "','controller':64,'points':[[1,1,127]]}]");
        CHECK(s.w.windowState() == TaskState::Done && line(s).notes.size() == 1 && line(s).controllers.size() == 2);
        if (hisOnTop) s.his();                  // then Cubase's own Undo cannot do it
        s.putBack();
        int back = 0;
        for (const auto& [n, note] : line(s).notes) back += note.pitch == 60 && note.velocity == 100;
        CHECK(s.w.windowState() == TaskState::PutBack && back == 2 && line(s).notes.size() == 2 && line(s).controllers.empty());
        if (s.w.windowState() != TaskState::PutBack || back != 2) printf("  %d: %s\n", (int)hisOnTop, s.result().dump().c_str());
    }
}

void sharedSince()
{
    const struct { Answer answer; const char* state; const char* part; const char* notes; } kHis[] = {
        { Answer::Yes, "changed_since", "The part has shared copies now.", "The part has shared copies now, and they would lose the notes too." },
        { Answer::Unknown, "kept", "It cannot be read whether the part has shared copies now.", "It cannot be read whether the part has shared copies now, which would lose the notes too." },
    };
    for (const auto& his : kHis) {
        SongWorld s;
        s.run(kLine);
        line(s).copies = { his.answer, 0 };
        s.his();
        s.putBack();
        CHECK(s.cubase.track("Keys") && line(s).notes.size() == 2 && s.cubase.rows.size() == 2);
        CHECK(s.stepState(2) == his.state && s.step(2)["why"].str() == his.notes && s.stepState(0) == "kept");
        SongWorld alone;                    // without notes of ours in it
        const uint64_t keys = alone.cubase.addTrack(C::kMidi, "Keys");
        alone.run("[{'kind':'part.create','track':'" + host::trackId(keys) + "','bar':1,'bars':2}]");
        line(alone).copies = { his.answer, 0 };
        alone.his();
        alone.putBack();
        CHECK(alone.cubase.track("Keys")->parts.size() == 1 && alone.stepState(0) == his.state && alone.step(0)["why"].str() == his.part);
    }
}

// Between the window and the click.
void notWhatHeRead()
{
    const std::string notes = "{'kind':'notes.write','part':'%p','notes':[[60,3,1,1,100]]}", part = "{'kind':'part.create','track':'%t','bar':3,'bars':1}",
                      volume = "{'kind':'mix.set','track':'%t','volume':'90'}";
    const struct { std::string step; void (*change)(C&); const char* why; } kHis[] = {
        { notes, [](C& c) { auto p = c.track("Bass")->parts.extract(c.track("Bass")->parts.begin()); c.track("Strings")->parts.insert(std::move(p)); }, "the part is on another track now" },
        { notes, [](C& c) { c.track("Bass")->parts.begin()->second.name = "Solo"; }, "the part \"Line\" is called \"Solo\" now" },
        { notes, [](C& c) { c.track("Bass")->name = "Lead"; }, "the track \"Bass\" is called \"Lead\" now" },
        { notes, [](C& c) { c.track("Bass")->parts.begin()->second.end = 20; }, "the part was moved or resized" },
        { notes, [](C& c) { c.signatures[2] = { 3, 4 }; }, "the bars are not where they were: the time signature has changed" },
        { part, [](C& c) { c.track("Bass")->name = "Lead"; }, "the track \"Bass\" is called \"Lead\" now" },
        { part, [](C& c) { c.signatures[2] = { 3, 4 }; }, "the bars are not where they were: the time signature has changed" },
        { volume, [](C& c) { c.track("Bass")->name = "Lead"; c.track("Strings")->name = "Bass"; }, "the track \"Bass\" is called \"Lead\" now" },
        { volume, [](C& c) { c.tracks.erase(c.tracks.begin()); }, nullptr },       // rows alone are not a name
    };
    for (const auto& his : kHis) {
        SongWorld s;
        s.cubase.addTrack(C::kAudio, "Vox");
        const uint64_t bass = s.cubase.addTrack(C::kMidi, "Bass"), id = s.cubase.addPart(bass, 0, 16, "Line");
        s.cubase.addTrack(C::kMidi, "Strings");
        s.cubase.channel(bass).volume = -1;
        std::string step = his.step;
        if (const size_t at = step.find("%p"); at != std::string::npos) step.replace(at, 2, host::partId(id));
        if (const size_t at = step.find("%t"); at != std::string::npos) step.replace(at, 2, host::trackId(bass));
        s.propose("[" + step + "]");
        his.change(s.cubase);
        s.cubase.turn();
        s.w.click();
        if (!his.why) { CHECK(s.w.windowState() == TaskState::Done); continue; }
        const std::string said = s.w.stepMessage(0);
        CHECK(s.w.windowState() == TaskState::Refused && s.cubase.rows.empty() && s.cubase.writes == 0);
        CHECK(said == std::string("The project has changed since the step was checked: ") + his.why + '.');
        if (said.find(his.why) == std::string::npos) printf("  wanted \"%s\", said \"%s\"\n", his.why, said.c_str());
        CHECK(s.result()["reason"].str() == "changed_after_shown");
    }
    SongWorld s;                            // of two with one name he has read the row
    const uint64_t first = s.cubase.addTrack(C::kAudio, "Vox");
    s.cubase.addTrack(C::kAudio, "Vox");
    s.propose("[{'kind':'mix.set','track':'" + host::trackId(first) + "','volume':'-6'}]");
    std::swap(s.cubase.tracks[0], s.cubase.tracks[1]);
    s.cubase.turn();
    s.w.click();
    CHECK(s.cubase.writes == 0 && s.w.stepMessage(0) == "The project has changed since the step was checked: the track \"Vox\" is at another place in the track list now.");
    s.run("[{'kind':'track.create','type':'midi','name':'Bass'},{'kind':'mix.set','track':'" + host::trackId(first) + "','volume':'-6'}]");    // our own new track is no change of his
    CHECK(s.cubase.channel(first).volume == -6 && s.w.windowState() == TaskState::Done);
}

// Cubase cannot take a half edit back: he and the client are told, and what is there can be put back.
void leftBehind()
{
    SongWorld s;
    s.cubase.addTrack(C::kMidi, "Keys");
    s.propose("[{'kind':'track.create','type':'midi','name':'Bass','as':'$b'},{'kind':'part.create','track':'" + s.track("Keys") + "','bar':1,'bars':1}]");
    s.cubase.stuck = true;
    s.cubase.track("Keys")->locked = true;
    s.w.click();
    const std::string said = s.w.said();
    CHECK(s.cubase.track("Bass") && s.w.windowState() == TaskState::Stopped && s.result()["reason"].str() == "left_behind");
    CHECK(said.find("Cubase could not take back what was done so far") != std::string::npos && said.find("locked or frozen") != std::string::npos);
    CHECK(s.stepState(0) == "unknown" && s.stepState(1) == "refused");
    s.cubase.stuck = false;
    s.cubase.turn();
    s.putBack();
    CHECK(!s.cubase.track("Bass"));
}

// Put back while a text field of Cubase is open: it waits until he is done with it, and then looks again.
void whileHeTypes()
{
    constexpr char kTask[] = "[{'kind':'track.create','type':'midi','name':'Keys','as':'$k'},{'kind':'part.create','track':'$k','bar':1,'bars':2,'name':'Line'}]";
    constexpr char kField[] = "a text field is open in Cubase, for example the name of a track, or a change in the MixConsole is not in its history yet";
    enum class He { Leaves, Renames, Stays };
    for (const bool alone : { true, false })            // the row is the newest one; or not, and the track is deleted by itself
        for (const He he : { He::Leaves, He::Renames, He::Stays }) {
            SongWorld s;
            s.run(kTask);
            if (!alone) s.cubase.edit("his", [](host::FakeCubase&) {});
            const size_t rows = s.cubase.rows.size();
            s.cubase.typing = true;
            s.w.now += 1000;
            CHECK(s.w.press("Put back"));
            for (int i = 0; i < 10; ++i) { s.w.now += 500; s.w.desk->tick(); }
            CHECK(s.cubase.track("Keys") && !s.cubase.track("Keys")->parts.empty() && s.cubase.rows.size() == rows);
            CHECK(s.w.windowState() == TaskState::PuttingBack && s.w.message() == std::string("Waiting: ") + kField + '.' && s.result()["waiting_for"].str() == kField);
            if (he != He::Stays) s.cubase.typing = false;
            if (he == He::Renames) s.cubase.edit("his", [](host::FakeCubase& c) { c.track("Keys")->name = "Lead"; });
            s.w.run();
            CHECK(s.result()["waiting_for"].isNull());
            if (he == He::Leaves) CHECK(s.cubase.tracks.empty() && s.w.windowState() == TaskState::PutBack);
            if (he == He::Renames) CHECK(s.cubase.track("Lead")->parts.empty() && s.step(0)["why"].str() == "The track was renamed.");
            if (he != He::Stays) continue;
            CHECK(s.cubase.track("Keys") && !s.cubase.track("Keys")->parts.empty() && s.w.windowState() == TaskState::PutBackPart && s.stepState(0) == "kept" && s.w.offers("Put back"));
            CHECK(s.step(0)["why"].str() == "A text field is open in Cubase, for example the name of a track, or a change in the MixConsole is not in its history yet." && s.cubase.rows.size() == rows);
            s.cubase.typing = false;
            s.w.now += 1000;
            CHECK(s.w.press("Put back"));
            s.w.run();
            CHECK(s.cubase.tracks.empty() && s.w.windowState() == TaskState::PutBack);
        }
}

} // namespace

void hisThingsTests()
{
    moreInThePart();
    moreOnTheTrack();
    whileHeTypes();
    sharedPartOfHis();
    twoStepsInOnePart();
    sharedSince();
    notWhatHeRead();
    leftBehind();
}
