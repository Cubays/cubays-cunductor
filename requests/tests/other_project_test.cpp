// The user goes to another project and comes back: a round stays with its own project, and is written nowhere else.
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

constexpr char kLine[] = "[{'kind':'track.create','type':'midi','name':'Keys','as':'$k'},{'kind':'part.create','track':'$k','bar':1,'bars':2,'name':'Line','as':'$p'},"
                         "{'kind':'notes.write','part':'$p','notes':[[60,1,1,1,100],[62,1,2,1,100]]}]";

// The track list and the panel are there again some turns later.
void settle(SongWorld& s)
{
    s.w.due = std::max(s.w.due, 0);
    s.w.run();
    s.w.now += 1000;
}
void go(SongWorld& s, uint64_t key)
{
    s.cubase.switchTo(key);
    settle(s);
}

void putBackAfterwards()
{
    SongWorld s;
    const uint64_t song = s.cubase.key;
    s.cubase.addTrack(C::kAudio, "Vox");
    s.run(kLine);
    s.w.finish("Keys.");
    CHECK(s.step(0)["id"].str() == s.track("Keys") && !s.result().has("belongs_to"));

    const uint64_t other = s.cubase.openProject("Other");
    CHECK(!s.w.isUp);
    settle(s);
    CHECK(s.w.isUp && s.w.view.rounds.empty() && !s.w.view.opened);
    s.w.desk->putBack(1);               // a click that was under way
    s.w.run();
    CHECK(s.cubase.tracks.empty() && s.cubase.rows.empty());
    CHECK(s.result()["can_put_back"].boolOr(false) && s.result()["belongs_to"].str() == "Song" && s.step(0)["id"].isNull());

    // The track stays: what else is on it Cubase no longer tells.
    go(s, song);
    CHECK(s.w.lines() == "Add a bass: Done | " && s.w.view.rounds[0].id == 1 && s.step(0)["id"].str() == s.track("Keys") && !s.result().has("belongs_to"));
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBackPart && s.cubase.track("Keys")->parts.empty() && s.stepState(0) == "kept" && s.stepState(1) == "put_back" && s.stepState(2) == "put_back");
    CHECK(s.step(0)["why"].str() == "It cannot be read whether there is more on the track, because another project was active since it was made.");
    go(s, other);
    CHECK(s.cubase.tracks.empty() && s.cubase.rows.empty());
}

// Between two projects none is active for a moment. That alone ends nothing.
void pause()
{
    SongWorld s;
    const uint64_t song = s.cubase.key;
    s.run(kLine);
    s.cubase.leaveProject();
    for (int i = 0; i < 6; ++i) { s.w.now += 100; s.w.desk->tick(); }
    go(s, song);
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBackPart && s.cubase.track("Keys")->parts.empty());

    s.cubase.tracks.clear();
    s.cubase.turn();
    s.propose(kLine);                       // it still waits for a dialog
    s.cubase.leaveProject();
    s.w.going.clear();
    for (int i = 0; i < 6; ++i) { s.w.now += 100; s.w.desk->tick(); }
    CHECK(s.result()["state"].str() == "running" && s.result()["waiting_for"].str() == "no project is active");
    s.cubase.switchTo(song);
    settle(s);
    s.w.run();
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.track("Keys"));
}

// It waited for a dialog, and he went on to another project.
void leftWhileItWaited()
{
    SongWorld s;
    s.propose(kLine);
    const uint64_t song = s.cubase.key;
    s.cubase.openProject("Other");
    s.w.going.clear();
    settle(s);
    CHECK(s.w.state(s.key) == "refused project_switched" && s.cubase.tracks.empty() && s.cubase.rows.empty());
    go(s, song);
    CHECK(s.cubase.tracks.empty() && s.w.view.rounds[0].state == "Nothing changed");
}

// Closed and opened again it is another project to Cubase, whatever its name is.
void reopened()
{
    SongWorld s;
    const uint64_t song = s.cubase.key;
    s.cubase.addTrack(C::kAudio, "Vox");
    s.propose(kLine);
    CHECK(s.cubase.reopen(song) != song);
    s.w.going.clear();
    settle(s);
    CHECK(s.cubase.tracks.size() == 1 && s.result()["reason"].str() == "project_switched" && s.w.view.rounds.empty());
}

void savedUnderAnotherName()
{
    SongWorld s;
    const uint64_t untitled = s.cubase.openProject("Untitled1");        // never saved, no track in it
    s.run(kLine);
    CHECK(s.cubase.track("Keys") && s.w.windowState() == TaskState::Done);
    s.cubase.name = "Kawaii";
    s.later();
    s.cubase.openProject("Other");
    settle(s);
    CHECK(s.w.view.rounds.empty() && s.cubase.tracks.empty());
    go(s, untitled);
    CHECK(s.w.lines() == "Add a bass: Done | ");
}

// What he has made of it stays his after the round trip too.
void hisStaysHis()
{
    const struct { void (*change)(C&); size_t step; const char* why; } kHis[] = {
        { [](C& c) { c.addNote(c.track("Keys")->parts.begin()->first, { 4, 1, 70, 90, 0 }); }, 1, "There are notes in the part that are not from this task." },
        { [](C& c) { c.track("Keys")->parts.begin()->second.more = host::Answer::Yes; }, 1, "There is more in the part than notes now, for example controllers." },
        { [](C& c) { c.track("Keys")->parts.begin()->second.name = "Mine"; }, 2, "The part cannot be found again for certain since another project was active." },
        { [](C& c) { c.addPart(c.track("Keys")->handle, 0, 8, "Line"); }, 2, "The part cannot be found again for certain since another project was active." },
    };
    for (const auto& his : kHis) {
        SongWorld s;
        const uint64_t song = s.cubase.key;
        s.run(kLine);
        his.change(s.cubase);
        s.cubase.openProject("Other");
        settle(s);
        go(s, song);
        s.putBack();
        CHECK(s.cubase.track("Keys") && !s.cubase.track("Keys")->parts.empty() && s.w.windowState() == TaskState::PutBackPart && s.stepState(0) == "kept");
        CHECK(s.step(his.step)["why"].str() == his.why);
    }
    for (const bool renamed : { true, false }) {
        SongWorld s;
        const uint64_t song = s.cubase.key;
        s.run("[{'kind':'track.create','type':'midi','name':'Keys'}]");
        if (renamed) s.cubase.track("Keys")->name = "Lead";
        else s.cubase.addPart(s.cubase.track("Keys")->handle, 0, 4, "Mine");
        s.cubase.openProject("Other");
        settle(s);
        go(s, song);
        s.putBack();
        CHECK(s.cubase.tracks.size() == 1 && s.stepState(0) == "changed_since");
    }
}

// Notes in a part of his: found again by what they are, and only as many as we wrote.
void notesInHisPart()
{
    for (const bool twin : { false, true }) {
        SongWorld s;
        const uint64_t song = s.cubase.key, keys = s.cubase.addTrack(C::kMidi, "Keys"), part = s.cubase.addPart(keys, 0, 8, "Line");
        s.cubase.addNote(part, { 0, 1, 48, 90, 0 });
        if (twin) s.cubase.addNote(part, { 0, 1, 60, 100, 0 });
        const uint64_t channel = s.cubase.track("Keys")->channel;
        s.run("[{'kind':'notes.write','part':'" + host::partId(part) + "','notes':[[60,1,1,1,100],[62,1,2,1,100],[62,1,2,1,100]]}]");
        const auto notes = [&] { return s.cubase.track("Keys")->parts.begin()->second.notes.size(); };
        CHECK(s.w.windowState() == TaskState::Done && notes() == (twin ? 5u : 4u) && s.cubase.track("Keys")->channel == channel);
        s.cubase.openProject("Third");
        settle(s);
        go(s, song);
        s.putBack();
        CHECK(notes() == (twin ? 3u : 1u) && s.w.windowState() == (twin ? TaskState::PutBackPart : TaskState::PutBack));      // of two that are alike nobody can say which is his
        if (twin) CHECK(s.step(0)["why"].str() == "1 note cannot be found again for certain since another project was active.");
    }
    for (const char* what : { "{'kind':'notes.change','part':'%','transpose':12}", "{'kind':'notes.delete','part':'%'}" }) {      // his own are not looked for
        SongWorld s;
        const uint64_t song = s.cubase.key, part = s.cubase.addPart(s.cubase.addTrack(C::kMidi, "Keys"), 0, 8, "Line");
        s.cubase.addNote(part, { 0, 1, 48, 90, 0 });
        std::string step = what;
        step.replace(step.find('%'), 1, host::partId(part));
        s.run("[{'kind':'part.rename','part':'" + host::partId(part) + "','name':'Riff'}," + step + "]");
        s.cubase.openProject("Other");
        settle(s);
        go(s, song);
        s.putBack();
        CHECK(s.cubase.track("Keys")->parts.begin()->second.name == "Line" && s.stepState(1) == "kept" && s.step(1)["why"].str() == "The notes cannot be found again for certain since another project was active.");
    }
}

// Undone by him before he left, and redone after he is back.
void undoneMeanwhile()
{
    SongWorld s;
    const uint64_t song = s.cubase.key;
    s.run(kLine);
    s.cubase.undo();
    s.later();
    CHECK(s.result()["state"].str() == "put_back");
    s.cubase.openProject("Other");
    settle(s);
    go(s, song);
    CHECK(s.result()["state"].str() == "put_back" && s.stepState(0) == "put_back");
    s.cubase.redo();
    s.later();
    s.later();
    CHECK(s.cubase.track("Keys") && s.result()["state"].str() == "done" && s.stepState(2) == "done");
}

void mixerAndPlugin()
{
    SongWorld s;
    const uint64_t song = s.cubase.key, synth = s.cubase.addTrack(C::kInstrument, "Synth");
    s.cubase.addInstrument(synth, "Vital", 0.25);
    s.cubase.devices[0].generation = 5;
    const std::string steps = "[{'kind':'mix.set','track':'" + s.track("Synth") + "','volume':'-6'},{'kind':'parameter.set','plugin':'" + host::pluginsOf(synth).instrument->id + "','parameter':7,'to':'60'}]";
    s.run(steps);
    CHECK(s.w.shown.steps.size() == 2 && s.w.shown.steps[1].summary == "25 % to 60 %");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.channel(s.cubase.track("Synth")->handle).volume == -6 && s.cubase.devices[0].value == 0.6);
    s.cubase.openProject("Third");
    settle(s);
    go(s, song);
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.cubase.channel(s.cubase.track("Synth")->handle).volume == 0 && s.cubase.devices[0].value == 0.25);

    s.run("[{'kind':'parameter.set','plugin':'" + host::pluginsOf(s.cubase.track("Synth")->handle).instrument->id + "','parameter':7,'to':'60'}]");
    s.cubase.devices[0].param = "Resonance";        // another parameter goes by this number since
    s.cubase.openProject("Fourth");
    settle(s);
    go(s, song);
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBackPart && s.stepState(0) == "unknown" && s.cubase.devices[0].value == 0.6);
}

// He leaves in the middle of it: it stops, and what is there can be looked after when he is back.
void inTheMiddle()
{
    SongWorld s;
    const uint64_t song = s.cubase.key;
    s.propose("[{'kind':'track.create','type':'midi','name':'Keys','as':'$k'},{'kind':'mix.set','track':'$k','volume':'90'}]");
    CHECK(s.w.press("Apply") && s.cubase.track("Keys"));        // written, and to be read in a moment
    s.cubase.openProject("Other");
    settle(s);
    CHECK(s.w.state(s.key) == "stopped project_switched" && s.cubase.tracks.empty() && s.cubase.writes == 0 && s.w.view.rounds.empty());
    go(s, song);
    CHECK(s.w.offers("Put back") && s.cubase.writes == 0);
    s.putBack();
    CHECK(s.cubase.track("Keys") && s.stepState(0) != "put_back" && s.step(0)["why"].str() == "The track cannot be found again for certain since another project was active.");
}

// A core that cannot tell the projects apart: coming back does not bring the round back.
void withoutTheService()
{
    SongWorld s;
    const uint64_t song = s.cubase.key;
    s.cubase.projectAnswer = C::kUnavailable;
    s.run(kLine);
    CHECK(s.w.lines() == "Add a bass: Working | " && !s.result().has("belongs_to"));
    s.cubase.openProject("Other");
    settle(s);
    CHECK(s.w.state(s.key) == "done " && !s.result()["can_put_back"].boolOr(false) && s.w.view.rounds.empty());
    go(s, song);
    CHECK(s.cubase.tracks.size() == 1 && s.w.view.rounds.empty() && !s.w.desk->occupied());
}


// A project that is being activated has its tracks some time before it has their values: that is not his undo.
void valuesComeLate()
{
    SongWorld s;
    const uint64_t song = s.cubase.key, vox = s.cubase.addTrack(C::kAudio, "Vox");
    s.run("[{'kind':'mix.set','track':'" + s.track("Vox") + "','volume':'-8 dB'}]");
    s.cubase.openProject("Other");
    settle(s);
    s.w.going = say("a dialog is open in Cubase");
    s.cubase.switchTo(song);
    s.cubase.channel(vox).volume = 0;
    for (int i = 0; i < 40; ++i) { s.w.now += 100; s.w.desk->tick(); }
    CHECK(s.result()["state"].str() == "done" && s.result()["can_put_back"].boolOr(false) && !s.w.isUp);
    s.cubase.channel(vox).volume = -8;
    s.w.going.clear();
    settle(s);
    CHECK(s.w.isUp && s.w.lines() == "Add a bass: Done | ");
    s.putBack();
    CHECK(s.cubase.channel(vox).volume == 0 && s.w.windowState() == TaskState::PutBack);
}

} // namespace

void otherProjectTests()
{
    putBackAfterwards();
    pause();
    leftWhileItWaited();
    reopened();
    savedUnderAnotherName();
    hisStaysHis();
    notesInHisPart();
    undoneMeanwhile();
    mixerAndPlugin();
    inTheMiddle();
    withoutTheService();
    valuesComeLate();
}
