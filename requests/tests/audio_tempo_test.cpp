// The audio.* steps in one task with a tempo step: they count with the tempo there is when they are written.
#include "audio_song.h"

using namespace cunductor;
using namespace cunductor::requests;
using namespace cunductor::requests::audio_song;

namespace {

const std::string kSlow = "{'kind':'tempo.set','bpm':60},";         // twice as slow as the song is

// There and back as Song::goes, and the tempo too.
struct Timed : Song {
    std::string first() const { return of(host::eventsOf(vox)[0].id); }
    std::string second() const { return of(host::eventsOf(vox)[1].id); }
    void there(const std::string& steps, const std::string& then)
    {
        const double before = cubase.secondsAt(40);
        goes("[" + steps + "]", then);
        CHECK(cubase.secondsAt(40) == before);
    }
};

// Verse is 8 seconds long and begins in bar 2, Clap 2 seconds in bar 9. At 60 bpm a quarter note is a second.
void behindATempo()
{
    Timed s;
    s.there(kSlow + "{'kind':'audio.stretch'," + s.second() + ",'bars':2}", "Verse 4-12 o1 | Clap 32-40 s4 / ");
    s.there(kSlow + "{'kind':'audio.stretch'," + s.second() + ",'end':[10,1]}", "Verse 4-12 o1 | Clap 32-36 s2 / ");
    s.there(kSlow + "{'kind':'audio.stretch'," + s.second() + ",'factor':2}", "Verse 4-12 o1 | Clap 32-36 s2 / ");
    s.there(kSlow + "{'kind':'audio.change'," + s.first() + ",'end':[3,1]}", "Verse 4-8 o1 | Clap 32-34 / ");
    s.there(kSlow + "{'kind':'audio.change'," + s.first() + ",'start':[2,3],'end':[4,3]}", "Verse 6-14 o3 | Clap 32-34 / ");
    s.there(kSlow + "{'kind':'audio.change'," + s.second() + ",'fade_in':0.5,'fade_out':1}", "Verse 4-12 o1 | Clap 32-34 in0.5 out1 / ");
    s.there(kSlow + "{'kind':'audio.cut'," + s.first() + ",'bar':3,'as':'$r'},{'kind':'audio.move','event':'$r','bar':5}", "Verse 4-8 o1 | Verse 16-20 o5 | Clap 32-34 / ");
    s.there(kSlow + "{'kind':'audio.move'," + s.second() + ",'bar':5}", "Verse 4-12 o1 | Clap 16-18 / ");        // at the second it was at before
    s.there(kSlow + "{'kind':'audio.copy'," + s.second() + ",'times':2}", "Verse 4-12 o1 | Clap 32-34 | Clap 34-36 | Clap 36-38 / ");
    s.there(kSlow + "{'kind':'audio.copy'," + s.second() + ",'bar':1,'to':[1,4]," + s.on(s.dub) + "}", "Verse 4-12 o1 | Clap 32-34 / Clap 0-2 | Clap 2-3");
    CHECK(s.says("[" + kSlow + "{'kind':'audio.change'," + s.first() + ",'end':[5,4]}]", "out_of_range", "Its sound goes from [1, 4] to [4, 4]"));
    CHECK(s.says("[" + kSlow + "{'kind':'audio.cut'," + s.first() + ",'bar':5}]", "out_of_range", "it goes from [2, 1] to [4, 1]"));
}

void aroundATempo()
{
    Timed s;                                            // before it the tempo is the old one, and the same event goes on behind it
    s.there("{'kind':'audio.change'," + s.second() + ",'end':[9,3]}," + kSlow + "{'kind':'audio.stretch'," + s.second() + ",'bars':1}", "Verse 4-12 o1 | Clap 32-36 s4 / ");
    s.there("{'kind':'audio.stretch'," + s.second() + ",'bars':2},{'kind':'tempo.set','bpm':60}", "Verse 4-12 o1 | Clap 32-36 s2 / ");
    s.there(kSlow + "{'kind':'audio.stretch'," + s.second() + ",'bars':1},{'kind':'tempo.set','bpm':240},{'kind':'audio.copy'," + s.second() + "}", "Verse 4-36 o1 | Clap 32-48 s2 | Clap 48-64 s2 / ");
    s.there("{'kind':'signature.set','signature':'3/4'}," + kSlow + "{'kind':'audio.stretch'," + s.second() + ",'bars':2}", "Verse 4-12 o1 | Clap 32-38 s3 / ");
    s.there("{'kind':'tempo.set','bpm':60,'bar':9},{'kind':'audio.stretch'," + s.second() + ",'bars':1}", "Verse 4-20 o1 | Clap 32-36 s2 / ");
    s.there("{'kind':'tempo.set','bpm':60,'bar':4,'bars':1},{'kind':'audio.change'," + s.first() + ",'end':[5,1]}", "Verse 4-16 o1 | Clap 32-36 / ");
    // Evenly from 120 to 60 over the two bars, which so last 8 * ln 2 seconds.
    s.there("{'kind':'tempo.set','bpm':60,'bar':9,'bars':2,'ramp':true},{'kind':'audio.stretch'," + s.second() + ",'bars':2}", "Verse 4-20 o1 | Clap 32-40 s2.77 / ");
}

void crossfaded()
{
    Timed s;
    const uint64_t two = s.cubase.addAudio(s.vox, 11, 19, "Two");       // from 5.5 to 9.5 s
    s.cubase.audio(two)->clip = 10;
    const std::string with = ",'with':" + Song::id(two);
    s.there(kSlow + "{'kind':'audio.crossfade'," + s.first() + with + "}", "Verse 4-12 o1 out1 x | Two 11-15 in1 | Clap 32-34 / ");
    s.there(kSlow + "{'kind':'audio.move','event':" + Song::id(two) + ",'bar':3,'beat':3},{'kind':'audio.crossfade'," + s.first() + with + "}", "Verse 4-12 o1 out2 x | Two 10-14 in2 | Clap 32-34 / ");
    // One that was there follows the overlap, and ends where nothing overlaps any more.
    Timed c;
    const uint64_t three = c.cubase.addAudio(c.vox, 10, 26, "Three");
    c.cubase.audio(three)->clip = 10;
    c.run("[{'kind':'audio.crossfade'," + c.first() + ",'with':" + Song::id(three) + "}]");
    c.w.finish();
    c.cubase.rows.clear();
    CHECK(c.on("Vox") == "Verse 4-20 o1 out5 x | Three 10-26 in5 | Clap 32-36");
    c.there("{'kind':'tempo.set','bpm':30},{'kind':'audio.change','event':" + Song::id(three) + ",'fade_out':1}", "Verse 4-8 o1 out5 | Three 10-14 in5 out2 | Clap 32-33 / ");
    c.there(kSlow + "{'kind':'audio.change','event':" + Song::id(three) + ",'fade_out':1}", "Verse 4-12 o1 out2 x | Three 10-18 in2 out1 | Clap 32-34 / ");
}

void musicalMode()
{
    Timed s;
    s.cubase.audio(s.clap)->musical = true;             // it keeps its beats
    s.there(kSlow + "{'kind':'audio.change'," + s.second() + ",'fade_in':1}", "Verse 4-12 o1 | Clap 32-36 in1 / ");
    s.there(kSlow + "{'kind':'audio.copy'," + s.second() + "},{'kind':'audio.cut'," + s.second() + ",'bar':9,'beat':3,'as':'$r'},{'kind':'audio.delete','event':'$r'}", "Verse 4-12 o1 | Clap 32-34 | Clap 36-40 / ");
}

// A part does so on a track with musical time base.
void audioParts()
{
    for (const bool linear : { false, true }) {
        Timed s;
        const uint64_t part = s.cubase.addAudioPart(s.dub, 40, 48, "Takes");
        s.cubase.track("Dub")->linear = linear;
        const std::string there = "Verse 4-12 o1 | Clap 32-34 / ";
        s.there(kSlow + "{'kind':'audio.move'," + s.of(part) + ",'bar':3}", there + (linear ? "Takes 8-12 part1" : "Takes 8-16 part1"));
        if (!linear) s.there(kSlow + "{'kind':'audio.change'," + s.of(part) + ",'end':[12,1],'mute':true},{'kind':'audio.copy'," + s.of(part) + "}", there + "Takes 40-44 m part1 | Takes 44-48 m part1");
    }
    Timed s;
    const uint64_t part = s.cubase.addAudioPart(s.dub, 0, 8, "Takes");
    s.cubase.track("Dub")->linear = true;
    s.run("[" + kSlow + "{'kind':'audio.copy'," + s.of(part) + "}]");
    CHECK(s.on("Dub") == "Takes 0-8 part1" && s.cubase.bpm == 120);
}

// On a track with linear time base the audio keeps its second, and nobody can see before that it has one.
void linearTracks()
{
    const auto linear = [](Song& s) { s.cubase.track("Vox")->linear = true; };
    Timed s;
    linear(s);
    s.there(kSlow + "{'kind':'audio.stretch'," + s.second() + ",'bars':2}", "Verse 2-10 o1 | Clap 16-24 s4 / ");      // as long wherever it is
    s.there(kSlow + "{'kind':'audio.change'," + s.second() + ",'fade_out':1,'mute':true}", "Verse 2-10 o1 | Clap 16-18 out1 m / ");
    s.there(kSlow + "{'kind':'audio.change'," + s.second() + ",'mute':true},{'kind':'audio.move'," + s.second() + ",'bar':4}", "Verse 2-10 o1 | Clap 12-14 m / ");
    s.there(kSlow + "{'kind':'audio.move'," + s.second() + ",'bar':4},{'kind':'audio.change'," + s.second() + ",'end':[4,2]}", "Verse 2-10 o1 | Clap 12-13 / ");
    s.there(kSlow + "{'kind':'audio.copy'," + s.second() + ",'bar':1,'times':2," + s.on(s.dub) + "}", "Verse 2-10 o1 | Clap 16-18 / Clap 0-2 | Clap 2-4");
    // What rests on where it is: nothing of the task stays, and it says what to do.
    for (const std::string& step : { ",'kind':'audio.change','end':[3,1]}", ",'kind':'audio.cut','bar':3}", ",'kind':'audio.copy'}", ",'kind':'audio.stretch','end':[3,1]}" }) {
        Timed l;
        linear(l);
        l.run("[" + kSlow + "{" + l.first() + step + "]");
        CHECK(l.on("Vox") == "Verse 4-20 o1 | Clap 32-36" && l.cubase.bpm == 120 && l.w.windowState() != TaskState::Done);
        const bool says = l.result().dump().find("Change the tempo in a task of its own first") != std::string::npos;
        CHECK(says);
        if (!says) told("  %s\n  %s\n", step.c_str(), l.result().dump().c_str());
    }
}

// An audio part brought over a tempo change that is in the project already: with linear time base it keeps its seconds there.
void partsToAnotherTempo()
{
    for (const bool linear : { false, true }) {
        Timed s;
        s.cubase.fixedTempo = false, s.cubase.tempo = { { 0, 120 }, { 80, 60 } };
        s.cubase.track("Dub")->linear = linear;
        s.cubase.addAudioPart(s.dub, 40, 48, "Takes");
        const auto part = [&] { return s.of(host::eventsOf(s.dub)[0].id); };
        const std::string vox = "Verse 4-20 o1 | Clap 32-36 / ", takes = "Takes 40-48 part1", there = linear ? "Takes 80-84 " : "Takes 80-88 ";
        s.there("{'kind':'audio.copy'," + part() + ",'bar':21}", vox + takes + " | " + there + "part1");
        s.there("{'kind':'audio.copy'," + part() + ",'bar':21,'as':'$c'},{'kind':'audio.change','event':'$c','mute':true}", vox + takes + " | " + there + "m part1");
        s.there("{'kind':'audio.move'," + part() + ",'bar':21}", vox + there + "part1");
        s.there("{'kind':'audio.copy'," + part() + ",'times':2}", vox + takes + " | Takes 48-56 part1 | Takes 56-64 part1");
        // What is counted from its end.
        for (const std::string& steps : { "{'kind':'audio.copy'," + part() + ",'bar':21,'times':2}", "{'kind':'audio.copy'," + part() + ",'bar':21,'to':[24,1]}", "{'kind':'audio.copy'," + part() + ",'bar':21,'to':[22,3]}", "{'kind':'audio.copy'," + part() + ",'bar':21,'times':2,'shared':true}",
                                          "{'kind':'audio.move'," + part() + ",'bar':21},{'kind':'audio.copy'," + part() + "}" }) {
            const std::string was = s.on("Dub");
            s.run("[" + steps + "]");
            const bool says = s.result().dump().find("Bring it there in a task of its own first") != std::string::npos;
            CHECK(linear ? s.on("Dub") == was && s.w.windowState() != TaskState::Done && says : s.w.windowState() == TaskState::Done && !says);
            if (says != linear) told("  %s\n  is %s\n  %s\n", steps.c_str(), s.on("Dub").c_str(), s.result().dump().c_str());
            if (!linear) s.cubase.undo(), s.later();
            CHECK(s.on("Dub") == was);
            s.w.finish();
            s.cubase.rows.clear(), s.cubase.undone.clear();
        }
    }
}

// What was glued or split: the same, and it goes back only with Undo.
void pieces()
{
    const auto goes = [](Song& s, const std::string& steps, const std::string& then) {
        const std::string was = s.on("Vox");
        s.run("[" + kSlow + steps + "]");
        CHECK(s.on("Vox") == then && s.w.windowState() == TaskState::Done);
        if (s.on("Vox") != then) told("  %s\n  is %s\n  %s\n", steps.c_str(), s.on("Vox").c_str(), s.result().dump().c_str());
        s.cubase.undo();
        s.later();
        CHECK(s.on("Vox") == was && s.w.windowState() == TaskState::PutBack);
    };
    const auto refused = [](Song& s, const std::string& steps) {
        const std::string was = s.on("Vox");
        s.run("[" + kSlow + steps + "]");
        const bool says = s.result().dump().find("Change the tempo in a task of its own first") != std::string::npos;
        CHECK(s.on("Vox") == was && s.cubase.bpm == 120 && s.w.windowState() != TaskState::Done && says);
        if (!says) told("  %s\n  is %s\n  %s\n", steps.c_str(), s.on("Vox").c_str(), s.result().dump().c_str());
    };
    const auto glue = [](Timed& s) { return "{'kind':'audio.glue','events':[" + Song::id(s.verse) + "," + Song::id(s.clap) + "]}"; };
    for (const bool linear : { false, true }) {
        Timed s;
        s.cubase.track("Vox")->linear = linear;
        if (linear) refused(s, glue(s));
        else goes(s, glue(s), "Verse 4-34 part2");
        Timed c;
        const uint64_t part = c.cubase.addPart(c.keys, 8, 24, "Line");
        c.cubase.track("Keys")->linear = linear;
        const std::string split = "{'kind':'part.split','part':'" + host::partId(part) + "','bar':3,'beat':3}";
        if (linear) refused(c, split);
        else {
            goes(c, split, "Verse 4-12 o1 | Clap 32-34");
            CHECK(c.cubase.track("Keys")->parts.size() == 1);
        }
    }
    Timed s;                                            // shared copies of an audio part
    const uint64_t part = s.cubase.addAudioPart(s.vox, 40, 48, "Takes");
    const std::string share = "{'kind':'audio.copy','event':" + Song::id(part) + ",'shared':true,'times':2}";
    goes(s, share, "Verse 4-12 o1 | Clap 32-34 | Takes 40-48 part1 | Takes 48-56 part1 | Takes 56-64 part1");
    Timed l;
    const uint64_t other = l.cubase.addAudioPart(l.vox, 40, 48, "Takes");
    l.cubase.track("Vox")->linear = true;
    for (const char* how : { ",'shared':true,'bar':13}", ",'bar':13,'times':2}" }) refused(l, "{'kind':'audio.copy','event':" + Song::id(other) + how);
}

// The tempo goes back before the audio does, which he had changed.
void otherOrder()
{
    for (const bool linear : { false, true }) {
        Timed s;
        s.cubase.track("Vox")->linear = linear;
        s.run("[" + kSlow + "{'kind':'audio.move'," + s.second() + ",'bar':12,'beat':2},{'kind':'audio.stretch'," + s.first() + ",'bars':1}]");
        s.cubase.audio(s.clap)->start += 1, s.cubase.audio(s.clap)->end += 1;
        s.cubase.audio(s.verse)->stretch *= 0.5;
        s.his();
        s.putBack();
        CHECK(s.cubase.bpm == 120 && s.stepState(0) == "put_back" && s.stepState(1) == "changed_since" && s.stepState(2) == "changed_since");
        s.w.finish();
        s.w.desk->goBack(kStudio, "r1", { false, { 2, 3 } });
        s.w.run();
        const std::string back = s.on("Vox");
        CHECK(back.ends_with("Clap 32-36") && back.starts_with("Verse 4-"));
        if (!back.ends_with("Clap 32-36")) told("  %s\n", back.c_str());
    }
}

} // namespace

void audioTempoTests()
{
    behindATempo();
    aroundATempo();
    crossfaded();
    musicalMode();
    audioParts();
    linearTracks();
    partsToAnotherTempo();
    pieces();
    otherOrder();
}
