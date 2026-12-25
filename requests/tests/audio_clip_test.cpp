// audio_clip.set: what belongs to the file changes for every event that shows it, and Cubase's Undo takes it back.
#include <cmath>

#include "audio_song.h"

using namespace cunductor;
using namespace cunductor::requests;
using namespace cunductor::requests::audio_song;

namespace {

// 120 BPM. "Loop" is 9.6 s at 100 BPM, 4 bars: twice on Vox, the second one half of it and trimmed, and once in an audio part.
struct Loops : Song {
    uint64_t whole, piece;
    Loops()
    {
        whole = cubase.addAudio(vox, 40, 59.2, "Loop");
        piece = cubase.addAudio(vox, 60, 69.6, "Loop");
        cubase.audio(piece)->offset = 2.4;
        each([](Fake::Audio& a) { a.clip = 9.6, a.bpm = 100, a.beatsInBar = a.unit = 4; });
    }
    template <class Do>
    void each(Do what)
    {
        for (const uint64_t e : { whole, piece }) what(*cubase.audio(e));
    }
    void follow()
    {
        each([](Fake::Audio& a) { a.musical = true; });
        cubase.audio(whole)->end = 56, cubase.audio(piece)->end = 68, cubase.audio(piece)->offset = 2;
    }
    std::string set(const std::string& what) const { return "{'kind':'audio_clip.set'," + of(whole) + ',' + what + '}'; }
    // It comes to `then`, in one row; Undo and Redo go there and back.
    void there(const std::string& steps, const std::string& then)
    {
        const std::string was = on("Vox");
        run(steps);
        const std::string now = on("Vox");
        CHECK(now == "Verse 4-20 o1 | Clap 32-36 | " + then && w.windowState() == TaskState::Done && cubase.rows.size() == 1);
        if (now.find(then) == std::string::npos) told("  %s\n  is %s\n  %s\n", steps.c_str(), now.c_str(), result().dump().c_str());
        cubase.undo();
        later();
        CHECK(on("Vox") == was && w.windowState() == TaskState::PutBack);
        if (on("Vox") != was || w.windowState() != TaskState::PutBack) told("  %s\n  undone: %s\n  %s\n", steps.c_str(), on("Vox").c_str(), result().dump().c_str());
        cubase.redo();
        later();
        CHECK(on("Vox") == now && w.windowState() == TaskState::Done);
        w.finish();
        cubase.rows.clear(), cubase.undone.clear();
    }
};

void onAndOff()
{
    Loops s;
    s.cubase.audio(s.piece)->stretch = 2, s.cubase.audio(s.piece)->end = 79.2, s.cubase.audio(s.piece)->offset = 4.8;
    s.run("[" + s.set("'musical_mode':true") + "]");
    const Json step = s.result()["steps"].items()[0];
    CHECK(s.on("Vox") == "Verse 4-20 o1 | Clap 32-36 | Loop 40-56 | Loop 60-68 o2" && s.w.windowState() == TaskState::Done);
    CHECK(step["musical_mode"].boolOr(false) && step["bpm"].numberOr(0) == 100 && step["signature"].str() == "4/4" && step["bars"].intOr(0) == 4 && step["counts_for"].intOr(0) == 2);
    const std::vector<Json>& events = step["events"].items();
    CHECK(events.size() == 2 && events[0]["event"].str() == host::eventId(s.whole) && events[0]["end"].dump() == "[15,1]" && events[0]["seconds"].numberOr(0) == 8 && events[1]["end"].dump() == "[18,1]");
    CHECK(step["about"].str().find("Follow Tempo") != std::string::npos);
    const Change& shown = s.w.shown.steps[0];
    CHECK(shown.title == "Change the audio file Loop" && shown.rows[0].oldValue->text == "no Follow Tempo" && shown.rows[0].newValue->text == "Follow Tempo");
    // Only Undo brings the stretch back.
    s.putBack();
    CHECK(s.on("Vox").ends_with("Loop 40-59.2 | Loop 60-79.2 o4.8 s2") && s.w.windowState() == TaskState::PutBack);
    s.w.finish();
    s.cubase.rows.clear(), s.cubase.undone.clear();

    s.there("[" + s.set("'musical_mode':true") + "]", "Loop 40-56 | Loop 60-68 o2");
    s.there("[" + s.set("'musical_mode':false") + "]", "Loop 40-59.2 | Loop 60-69.6 o2.4");
    CHECK(s.refused("[" + s.set("'musical_mode':false") + "]").starts_with("no_change"));
}

void tempoAndLength()
{
    Loops s;
    s.there("[" + s.set("'bpm':120") + "]", "Loop 40-59.2 | Loop 60-69.6 o2.4");       // it plays as before
    CHECK(s.cubase.audio(s.piece)->bpm == 120);
    s.there("[" + s.set("'bars':4,'musical_mode':true") + "]", "Loop 40-56 | Loop 60-68 o2");
    s.there("[" + s.set("'bars':8") + "]", "Loop 40-72 | Loop 60-76 o4");
    s.there("[" + s.set("'bars':5,'beats':1,'signature':'3/4'") + "]", "Loop 40-56 | Loop 60-68 o2");
    CHECK(s.cubase.audio(s.whole)->beatsInBar == 3 && std::fabs(s.cubase.audio(s.whole)->bpm - 100) < 1e-6);
    s.run("[" + s.set("'bars':2,'beats':2") + "]");
    const Change& shown = s.w.shown.steps[0];
    CHECK(shown.rows[0].oldValue->text == "100 BPM, 16 beats long" && shown.rows[0].newValue->text == "50 BPM, 8 beats long");
}

// The steps behind it count with the events as they are then, also with one they are the first to name.
void withLaterSteps()
{
    Loops s;
    s.follow();
    CHECK(s.says("[{'kind':'audio.stretch'," + s.of(s.whole) + ",'factor':2}]", "musical_mode", "audio_clip.set") && s.says("[{'kind':'audio.change'," + s.of(s.whole) + ",'end':[12,1]}]", "musical_mode", "Follow Tempo in the Info Line"));
    CHECK(s.says("[" + s.set("'musical_mode':false") + ",{'kind':'audio.change'," + s.of(s.whole) + ",'end':[17,1]}]", "out_of_range", "Its sound goes from [11, 1] to [15, 4.2]"));
    s.there("[{'kind':'audio.copy'," + s.of(s.whole) + ",'bar':21,'as':'$c'},{'kind':'audio_clip.set','event':'$c','musical_mode':false}]", "Loop 40-59.2 | Loop 60-69.6 o2.4 | Loop 80-99.2");
    Loops two;
    two.follow();
    two.there("[" + two.set("'musical_mode':false") + ",{'kind':'audio.stretch'," + two.of(two.piece) + ",'factor':0.5},{'kind':'audio.change'," + two.of(two.whole) + ",'end':[12,1]}]", "Loop 40-44 | Loop 60-64.8 o1.2 s0.5");
}

void inAPart()
{
    Loops s;
    const uint64_t part = s.cubase.addAudioPart(s.dub, 0, 19.2, "Takes");
    Fake::Audio& in = s.cubase.audio(part)->inside.begin()->second;
    const std::string file = s.cubase.audio(s.whole)->file;
    in.file = file, in.clip = 9.6, in.bpm = 100, in.beatsInBar = in.unit = 4;
    s.run("[" + s.set("'musical_mode':true") + "]");
    const Json step = s.result()["steps"].items()[0];
    CHECK(s.cubase.audio(part)->inside.begin()->second.musical && step["counts_for"].intOr(0) == 3 && step["in_audio_parts"].intOr(0) == 1 && step["events"].items().size() == 2);
    CHECK(s.w.shown.steps[0].note == "For 3 audio events");
    s.w.finish();
    s.cubase.audio(s.whole)->locked = true;         // the file is not
    s.run("[" + s.set("'musical_mode':false") + "]");
    CHECK(!s.cubase.audio(s.whole)->musical && s.w.windowState() == TaskState::Done);
    CHECK(s.says("[{'kind':'audio_clip.set'," + s.of(part) + ",'musical_mode':false}]", "wrong_kind", "audio part"));
}

void notPossible()
{
    Loops s;
    const auto why = [&](const char* what, const char* reason, const char* part) { return s.says("[" + s.set(what) + "]", reason, part); };
    CHECK(why("'musical_mode':'yes'", "bad_step", "true or false") && why("'name':'x'", "bad_step", "at least one"));
    CHECK(why("'bpm':120,'bars':4", "bad_step", "say the same") && why("'bpm':10", "out_of_range", "20 to 500") && why("'bars':100", "out_of_range", "2500 BPM"));
    CHECK(why("'signature':'3/5'", "bad_step", "3/4") && why("'signature':'x'", "bad_step", "3/4") && why("'bars':2,'beats':4", "bad_step", "4 beats in a bar") && why("'bars':0", "bad_step", "whole file"));
    CHECK(why("'bpm':100,'signature':'4/4'", "no_change", "already") && why("'bars':4", "no_change", "already"));
    s.each([](Fake::Audio& a) { a.sliced = true; });
    CHECK(why("'musical_mode':true", "sliced", "slices"));
    s.each([](Fake::Audio& a) { a.sliced = false, a.bpm = 0; });
    CHECK(why("'musical_mode':true", "no_tempo", "\"bpm\""));
    s.run("[" + s.set("'musical_mode':true,'bpm':100") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.audio(s.piece)->musical);
}

} // namespace

void audioClipTests()
{
    onAndOff();
    tempoAndLength();
    withLaterSteps();
    inAPart();
    notPossible();
}
