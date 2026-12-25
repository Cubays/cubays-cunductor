// The audio.* steps on the made-up Cubase: each is done, shown and taken back, by Cubase's Undo and, once something came after it, on
// its own; also when he has changed something since.
#include <cmath>

#include "audio_song.h"

using namespace cunductor;
using namespace cunductor::requests;
using namespace cunductor::requests::audio_song;

namespace {

const char kStart[] = "Verse 4-20 o1 | Clap 32-36 / ";

void everyKind()
{
    Song s;
    const std::string verse = s.of(s.verse), clap = s.of(s.clap);
    CHECK(s.on("Vox") + " / " == kStart);
    s.goes("[{'kind':'audio.cut'," + verse + ",'bar':3,'as':'$second'},{'kind':'audio.move','event':'$second','bar':5}]", "Verse 4-8 o1 | Verse 16-28 o3 | Clap 32-36 / ");
    const auto again = [&] { return s.of(host::eventsOf(s.vox)[0].id); };       // it has come back with another id
    s.goes("[{'kind':'audio.cut'," + again() + ",'bar':3,'beat':2,'as':'$r'},{'kind':'audio.delete','event':'$r'}]", "Verse 4-9 o1 | Clap 32-36 / ");
    s.goes("[{'kind':'audio.cut'," + again() + ",'bar':3,'as':'$mid'},{'kind':'audio.cut','event':'$mid','bar':4,'as':'$r'},{'kind':'audio.delete','event':'$mid'},{'kind':'audio.change','event':'$r','volume':'-6 dB'}]",
           "Verse 4-8 o1 | Verse 12-20 o5 v-6 | Clap 32-36 / ");
    s.goes("[{'kind':'signature.set','signature':'3/4'},{'kind':'audio.change'," + clap + ",'end':[12,2]}]", "Verse 4-20 o1 | Clap 32-34 / ");     // bars as they are then
    s.goes("[{'kind':'audio.change'," + clap + ",'fade_out':2}]", "Verse 4-20 o1 | Clap 32-36 out1 / ");
    s.goes("[{'kind':'audio.copy'," + clap + ",'to':[13,1]}]", "Verse 4-20 o1 | Clap 32-36 | Clap 36-40 | Clap 40-44 | Clap 44-48 / ");
    s.goes("[{'kind':'audio.copy'," + clap + ",'to':[10,4],'name':'Loop'}]", "Verse 4-20 o1 | Clap 32-36 | Loop* 36-39 / ");
    s.goes("[{'kind':'audio.copy'," + clap + ",'bar':1,'times':2," + s.on(s.dub) + ",'as':'$c'},{'kind':'audio.change','event':'$c-2','mute':true}]", "Verse 4-20 o1 | Clap 32-36 / Clap 0-4 | Clap 4-8 m");
    s.goes("[{'kind':'audio.change'," + again() + ",'transpose':-12,'volume_by':'-3 dB','name':'Low'}]", "Low* 4-20 o1 v-3 p-12 | Clap 32-36 / ");
    s.goes("[{'kind':'audio.change'," + again() + ",'volume':'-6 dB','pitch':5},{'kind':'audio.change'," + again() + ",'volume_by':'-3 dB','transpose':-12}]", "Verse 4-20 o1 v-9 p-7 | Clap 32-36 / ");
    s.goes("[{'kind':'audio.change'," + again() + ",'start':[3,1],'end':[7,1]}]", "Verse 8-24 o3 | Clap 32-36 / ");
    s.goes("[{'kind':'audio.move'," + clap + "," + s.on(s.dub) + "}]", "Verse 4-20 o1 / Clap 32-36");
    const std::string clapNow = s.of(host::eventsOf(s.vox)[1].id);
    s.goes("[{'kind':'audio.move'," + clapNow + "," + s.on(s.dub) + ",'bar':2,'beat':1.5},{'kind':'audio.change'," + clapNow + ",'volume':'-3'}]", "Verse 4-20 o1 / Clap 4.5-8.5 v-3");
    s.goes("[{'kind':'audio.stretch'," + again() + ",'bars':2}]", "Verse 4-12 o0.5 s0.5 | Clap 32-36 / ");
    s.goes("[{'kind':'audio.stretch'," + again() + ",'factor':1.5}]", "Verse 4-28 o1.5 s1.5 | Clap 32-36 / ");
    s.goes("[{'kind':'audio.stretch'," + again() + ",'end':[4,1]}]", "Verse 4-12 o0.5 s0.5 | Clap 32-36 / ");
    s.goes("[{'kind':'audio.stretch'," + again() + ",'bpm':120,'file_bpm':90}]", "Verse 4-16 o0.75 s0.75 | Clap 32-36 / ");
    s.goes("[{'kind':'audio.delete'," + again() + "}]", "Clap 32-36 / ");
    // Several steps on one event: each goes back on top of the other.
    s.goes("[{'kind':'audio.change'," + again() + ",'end':[4,1],'fade_in':1},{'kind':'audio.stretch'," + again() + ",'factor':2},{'kind':'audio.move'," + again() + ",'bar':12},{'kind':'audio.cut'," + again() + ",'bar':14,'as':'$x'},"
           "{'kind':'audio.move','event':'$x'," + s.on(s.dub) + ",'bar':1}]", "Clap 32-36 | Verse 44-52 o2 in0.5 s2 / Verse 0-8 o6 s2");
}

void crossfades()
{
    Song s;
    const uint64_t two = s.cubase.addAudio(s.vox, 20, 28, "Two");
    s.cubase.audio(two)->clip = 10, s.cubase.audio(two)->offset = 2, s.cubase.audio(two)->fadeIn = 0.25;
    const auto at = [&](size_t i) { return s.of(host::eventsOf(s.vox)[i].id); };
    const auto with = [&](size_t i) { return ",'with':" + Song::id(host::eventsOf(s.vox)[i].id); };
    CHECK(s.says("[{'kind':'audio.crossfade'," + at(0) + with(1) + "}]", "no_overlap", "the first one ends at [6, 1] and the second one starts at [6, 1]"));
    s.goes("[{'kind':'audio.change'," + at(0) + ",'end':[6,2]},{'kind':'audio.crossfade'," + at(1) + with(0) + "}]", "Verse 4-21 o1 out0.5 x | Two 20-28 o2 in0.5 | Clap 32-36 / ");

    s.cubase.audio(host::eventsOf(s.vox)[0].id)->end = 22;
    s.cubase.audio(host::eventsOf(s.vox)[0].id)->after = host::eventsOf(s.vox)[1].id;
    s.cubase.audio(host::eventsOf(s.vox)[1].id)->before = host::eventsOf(s.vox)[0].id;
    s.cubase.audio(host::eventsOf(s.vox)[0].id)->fadeOut = s.cubase.audio(host::eventsOf(s.vox)[1].id)->fadeIn = 1;
    const std::string crossed = "Verse 4-22 o1 out1 x | Two 20-28 o2 in1 | Clap 32-36 / ";
    CHECK(s.on("Vox") + " / " == crossed);
    s.goes("[{'kind':'audio.crossfade'," + at(0) + with(1) + ",'on':false}]", "Verse 4-22 o1 | Two 20-28 o2 | Clap 32-36 / ");
    s.goes("[{'kind':'audio.move'," + at(1) + ",'bar':7}]", "Verse 4-22 o1 out1 | Two 24-32 o2 in1 | Clap 32-36 / ");        // apart: no crossfade any more
    s.goes("[{'kind':'audio.move'," + at(1) + ",'bar':6,'beat':2}]", "Verse 4-22 o1 out0.5 x | Two 21-29 o2 in0.5 | Clap 32-36 / ");
    s.goes("[{'kind':'audio.delete'," + at(1) + "}]", "Verse 4-22 o1 out1 | Clap 32-36 / ");
    s.goes("[{'kind':'audio.cut'," + at(0) + ",'bar':3,'as':'$r'},{'kind':'audio.change','event':'$r','mute':true}]", "Verse 4-8 o1 | Verse 8-22 o3 out1 x m | Two 20-28 o2 in1 | Clap 32-36 / ");
    CHECK(s.says("[{'kind':'audio.cut'," + at(0) + ",'bar':6,'beat':1.5}]", "out_of_range", "There is a crossfade at that place"));
    CHECK(s.says("[{'kind':'audio.change'," + at(1) + ",'fade_in':1}]", "crossfade", "The left end of it is crossfaded"));
    CHECK(s.refused("[{'kind':'audio.crossfade'," + at(0) + with(1) + "}]").starts_with("no_change"));
}

void whatIsShown()
{
    Song s;
    s.run("[{'kind':'audio.cut'," + s.of(s.verse) + ",'bar':3,'as':'$r'},{'kind':'audio.move','event':'$r','bar':5},{'kind':'audio.change'," + s.of(s.clap) + ",'volume_by':'-3 dB','fade_out':1},{'kind':'audio.copy'," + s.of(s.clap) + ",'times':3}]");
    const std::vector<Change>& shown = s.w.shown.steps;
    CHECK(shown[0].title == "Cut audio Verse on Vox" && shown[0].rows[0].oldValue->text == "bars 2 to 5" && shown[0].rows[0].newValue->text == "bar 2, bars 3 to 5");
    CHECK(shown[1].title == "Move audio Verse on Vox" && shown[1].rows[0].oldValue->text == "bars 3 to 5" && shown[1].rows[0].newValue->text == "bars 5 to 7");
    CHECK(shown[2].title == "Change audio Clap on Vox" && shown[2].rows[0].oldValue->text == "volume 0.00 dB, fade out 0.00 s" && shown[2].rows[0].newValue->text == "volume -3.00 dB, fade out 0.50 s");
    CHECK(shown[3].title == "Copy audio Clap on Vox" && shown[3].effect == Effect::Create);
    uint64_t second = 0, first = 0;
    CHECK(host::findEvent(s.step(0)["id"].str(), second) == host::Found::Yes && host::findEvent(s.step(0)["first"].str(), first) == host::Found::Yes && std::lround(s.cubase.audio(second)->start) == 16 && s.cubase.audio(first)->end == 8);
    CHECK(s.step(1)["id"].str() == s.step(0)["id"].str() && !s.step(3)["id"].str().empty());
}

void refusals()
{
    Song s;
    const std::string verse = s.of(s.verse), clap = s.of(s.clap);
    const uint64_t part = s.cubase.addAudioPart(s.vox, 40, 48, "Takes");
    CHECK(s.says("[{'kind':'audio.cut'," + verse + ",'bar':9}]", "out_of_range", "it goes from [2, 1] to [6, 1]"));
    CHECK(s.says("[{'kind':'audio.change'," + verse + ",'end':[20,1]}]", "out_of_range", "Its sound goes from [1, 3] to [7, 3]"));
    CHECK(s.says("[{'kind':'audio.change'," + verse + ",'end':[1,1]}]", "out_of_range", "after its start"));
    CHECK(s.says("[{'kind':'audio.change'," + verse + ",'volume':'30 dB'}]", "out_of_range", "+24 dB") && s.says("[{'kind':'audio.change'," + verse + ",'volume':'loud'}]", "bad_step", "-oo"));
    CHECK(s.says("[{'kind':'audio.change'," + clap + ",'fade_in':3,'fade_out':3}]", "out_of_range", "2.00 s long") && s.says("[{'kind':'audio.change'," + clap + ",'pitch':25}]", "out_of_range", "-24 to +24"));
    CHECK(s.says("[{'kind':'audio.change'," + clap + "}]", "bad_step", "something to change") && s.says("[{'kind':'audio.change'," + clap + ",'volume':'0 dB'}]", "no_change", "already"));
    CHECK(s.says("[{'kind':'audio.stretch'," + verse + ",'factor':11}]", "out_of_range", "0.1 to 10") && s.says("[{'kind':'audio.stretch'," + verse + ",'bpm':120}]", "no_tempo", "file_bpm") && s.says("[{'kind':'audio.stretch'," + verse + ",'bpm':120,'bars':1}]", "bad_step", "one of"));
    CHECK(s.says("[{'kind':'audio.move'," + verse + ",'bar':99}]", "out_of_range", "after bar 100") && s.says("[{'kind':'audio.move'," + verse + "," + s.on(s.keys) + "}]", "wrong_kind", "audio tracks") && s.says("[{'kind':'audio.move'," + verse + ",'bar':2}]", "no_change", "there already"));
    CHECK(s.says("[{'kind':'audio.copy'," + verse + ",'to':[3,1]}]", "out_of_range", "which is [6, 1]"));
    CHECK(s.says("[{'kind':'audio.crossfade'," + verse + ",'with':" + Song::id(s.verse) + "}]", "bad_step", "different"));
    CHECK(s.says("[{'kind':'audio.change'," + s.of(part) + ",'volume':'-3 dB'}]", "wrong_kind", "audio part") && s.says("[{'kind':'audio.stretch'," + s.of(part) + ",'factor':2}]", "wrong_kind", "audio part"));
    CHECK(s.says("[{'kind':'audio.delete'," + verse + "},{'kind':'audio.move'," + verse + ",'bar':9}]", "deleted_before", "audio event") && s.says("[{'kind':'track.delete'," + s.on(s.vox) + "},{'kind':'audio.move'," + verse + ",'bar':9}]", "deleted_before", "audio event"));
    CHECK(s.says("[{'kind':'audio.move','event':'a-9','bar':9}]", "unknown_id", "no audio event") && s.says("[{'kind':'track.create','type':'audio','name':'A','as':'$a'},{'kind':'audio.move','event':'$a','bar':9}]", "wrong_kind", "is a track"));
    s.cubase.audio(s.verse)->musical = true;
    CHECK(s.says("[{'kind':'audio.change'," + verse + ",'end':[5,1]}]", "musical_mode", "audio.cut") && s.says("[{'kind':'audio.stretch'," + verse + ",'factor':2}]", "musical_mode", "Musical Mode has to be off"));
    s.cubase.audio(s.verse)->locked = true;
    for (const char* step : { "audio.cut", "audio.move" }) CHECK(s.says("[{'kind':'" + std::string(step) + "'," + verse + ",'bar':3}]", "locked", "Unlock"));
    s.cubase.noAudio = true;
    host::stop();
    host::start(host::table());
    CHECK(s.says("[{'kind':'audio.move'," + verse + ",'bar':9}]", "unavailable", "core"));
}

void musicalModeAndParts()
{
    Song s;
    s.cubase.audio(s.verse)->musical = true;
    s.goes("[{'kind':'audio.copy'," + s.of(s.verse) + ",'bar':11,'to':[13,1]},{'kind':'audio.cut'," + s.of(s.verse) + ",'bar':3,'as':'$r'},{'kind':'audio.delete','event':'$r'}]", "Verse 4-8 o1 | Clap 32-36 | Verse 40-48 o1 / ");
    const uint64_t part = s.cubase.addAudioPart(s.vox, 40, 48, "Takes");
    const std::string all = "Verse 4-20 o1 | Clap 32-36 | ";
    s.goes("[{'kind':'audio.move'," + s.of(part) + ",'bar':13},{'kind':'audio.change'," + s.of(part) + ",'end':[14,1],'mute':true,'name':'Best'}]", all + "Best 48-52 m part1 / ");
    s.goes("[{'kind':'audio.copy'," + s.of(part) + "," + s.on(s.dub) + ",'bar':1}]", all + "Takes 40-48 part1 / Takes 0-8 part1");
    s.goes("[{'kind':'audio.cut'," + s.of(part) + ",'bar':12,'as':'$r'},{'kind':'audio.delete','event':'$r'}]", all + "Takes 40-44 part1 / ");
}

// What he has changed since stays, and goes only when he agrees. The rest goes back.
void hisSince()
{
    const auto over = [](SongWorld& s, int64_t n) {
        s.w.finish();
        s.w.desk->goBack(kStudio, "r1", { false, { n } });
        s.w.run();
    };
    {
        Song s;
        s.run("[{'kind':'audio.change'," + s.of(s.verse) + ",'volume':'-6 dB'},{'kind':'audio.move'," + s.of(s.clap) + ",'bar':12}]");
        s.cubase.audio(s.verse)->volume = -9;
        s.cubase.audio(s.clap)->pitch = 2;              // another value of it is none of the step's business
        s.his();
        s.putBack();
        CHECK(s.on("Vox") == "Verse 4-20 o1 v-9 | Clap 32-36 p2" && s.stepState(0) == "changed_since" && s.step(0)["why"].str() == "The audio was changed." && s.stepState(1) == "put_back");
        over(s, 1);
        CHECK(s.on("Vox") == "Verse 4-20 o1 | Clap 32-36 p2");
    }
    {
        Song s;                                         // he moves what was trimmed: it goes back where it is now
        s.run("[{'kind':'audio.change'," + s.of(s.verse) + ",'start':[3,1]},{'kind':'audio.move'," + s.of(s.clap) + ",'bar':12}]");
        s.cubase.audio(s.verse)->start += 20, s.cubase.audio(s.verse)->end += 20;
        s.cubase.audio(s.clap)->start += 1, s.cubase.audio(s.clap)->end += 1;
        s.his();
        s.putBack();
        CHECK(s.on("Vox") == "Verse 24-40 o1 | Clap 45-49" && s.stepState(0) == "put_back" && s.stepState(1) == "changed_since" && s.step(1)["why"].str() == "The audio was moved or resized.");
        over(s, 2);
        CHECK(s.on("Vox") == "Verse 24-40 o1 | Clap 32-36");
    }
    {
        Song s;                                         // a half he has worked on keeps the cut, and what the cut needs
        s.run("[{'kind':'audio.change'," + s.of(s.verse) + ",'volume':'-6 dB'},{'kind':'audio.cut'," + s.of(s.verse) + ",'bar':3,'as':'$r'},{'kind':'audio.change'," + s.of(s.clap) + ",'mute':true}]");
        s.cubase.audio(host::eventsOf(s.vox)[1].id)->fadeOut = 1;
        s.his();
        s.putBack();
        CHECK(s.on("Vox") == "Verse 4-8 o1 v-6 | Verse 8-20 o3 v-6 out1 | Clap 32-36" && s.stepState(0) == "kept" && s.stepState(1) == "changed_since" && s.stepState(2) == "put_back");
        over(s, 2);
        s.w.finish();
        s.w.desk->goBack(kStudio, "r1");
        s.w.run();
        CHECK(s.on("Vox") == "Verse 4-20 o1 | Clap 32-36");
    }
    {
        Song s;                                         // he has deleted one half, and one of two copies
        s.run("[{'kind':'audio.cut'," + s.of(s.verse) + ",'bar':3,'as':'$r'},{'kind':'audio.copy'," + s.of(s.clap) + ",'times':2}]");
        s.cubase.track("Vox")->audio.erase(host::eventsOf(s.vox)[1].id);
        s.cubase.track("Vox")->audio.erase(host::eventsOf(s.vox)[2].id);
        s.his();
        s.putBack();
        CHECK(s.on("Vox") == "Verse 4-8 o1 | Clap 32-36" && s.step(0)["why"].str() == "One of the two halves was deleted." && s.stepState(1) == "put_back");
        over(s, 1);
        CHECK(s.on("Vox") == "Verse 4-20 o1 | Clap 32-36");
    }
    {
        Song s;                                         // a copy he has changed is his
        s.run("[{'kind':'audio.copy'," + s.of(s.clap) + "}]");
        s.cubase.audio(host::eventsOf(s.vox)[2].id)->pitch = 5;
        s.his();
        s.putBack();
        CHECK(s.on("Vox") == "Verse 4-20 o1 | Clap 32-36 | Clap 36-40 p5" && s.stepState(0) == "changed_since");
    }
    {
        Song s;                                         // and one he has deleted has nothing left to go back
        s.run("[{'kind':'audio.change'," + s.of(s.clap) + ",'volume':'-6 dB'}]");
        s.cubase.track("Vox")->audio.erase(s.clap);
        s.later();
        CHECK(s.w.windowState() == TaskState::PutBack && s.on("Vox") == "Verse 4-20 o1");
    }
    {
        Song s;                                         // he undoes our put back, and it can go once more
        s.run("[{'kind':'audio.cut'," + s.of(s.verse) + ",'bar':3,'as':'$r'},{'kind':'audio.move','event':'$r','bar':5}]");
        s.his();
        s.putBack();
        CHECK(s.on("Vox") == "Verse 4-20 o1 | Clap 32-36" && s.step(0)["event"].str() == host::eventId(host::eventsOf(s.vox)[0].id) && !s.step(0).has("first"));
        s.cubase.undo();
        s.later();
        CHECK(s.on("Vox") == "Verse 4-8 o1 | Verse 16-28 o3 | Clap 32-36" && s.w.windowState() == TaskState::Done);
        s.his();
        s.putBack();
        CHECK(s.on("Vox") == "Verse 4-20 o1 | Clap 32-36" && s.w.windowState() == TaskState::PutBack);
    }
    {
        Song s;                                         // the same with a half that the task has deleted: that was not him
        s.run("[{'kind':'audio.cut'," + s.of(s.verse) + ",'bar':3,'as':'$r'},{'kind':'audio.delete','event':'$r'}]");
        for (int round = 0; round < 2; ++round) {
            s.his();
            s.putBack();
            CHECK(s.on("Vox") == "Verse 4-20 o1 | Clap 32-36" && s.w.windowState() == TaskState::PutBack);
            s.cubase.undo();
            s.later();
            CHECK(s.on("Vox") == "Verse 4-8 o1 | Clap 32-36" && s.w.windowState() == TaskState::Done);
        }
    }
}

// The pieces of an event have other ids than the event had.
void cutSince()
{
    constexpr auto split = [](host::FakeCubase& c) { c.split(host::eventsOf(c.track("Vox")->handle)[0].id, 12); };
    {
        Song s;
        s.run("[{'kind':'audio.change'," + s.of(s.verse) + ",'volume':'-9 dB','transpose':2,'fade_in':1,'fade_out':2}]");
        s.cubase.edit("Split", split);
        s.later();
        CHECK(s.on("Vox") == "Verse 4-12 o1 v-9 in0.5 p2 | Verse 12-20 o5 v-9 out1 p2 | Clap 32-36" && s.w.windowState() == TaskState::Done);
        s.putBack();
        CHECK(s.on("Vox") == "Verse 4-12 o1 | Verse 12-20 o5 | Clap 32-36" && s.w.windowState() == TaskState::PutBack);
    }
    {
        Song s;                                         // one of the two has another value by now, and he agrees
        s.run("[{'kind':'audio.change'," + s.of(s.verse) + ",'volume':'-9 dB'}]");
        s.cubase.edit("Split", split);
        s.cubase.audio(host::eventsOf(s.vox)[1].id)->volume = -4;
        s.his();
        s.putBack();
        CHECK(s.on("Vox") == "Verse 4-12 o1 v-9 | Verse 12-20 o5 v-4 | Clap 32-36" && s.stepState(0) == "changed_since" && s.step(0)["why"].str() == "The audio was changed.");
        s.w.finish();
        s.w.desk->goBack(kStudio, "r1", { false, { 1 } });
        s.w.run();
        CHECK(s.on("Vox") == "Verse 4-12 o1 | Verse 12-20 o5 | Clap 32-36" && s.stepState(0) == "put_back");
    }
    {
        Song s;                                         // a place is not the pieces' own
        s.run("[{'kind':'audio.move'," + s.of(s.verse) + ",'bar':3}]");
        s.cubase.edit("Split", [](host::FakeCubase& c) { c.split(host::eventsOf(c.track("Vox")->handle)[0].id, 16); });
        s.putBack();
        CHECK(s.on("Vox") == "Verse 8-16 o1 | Verse 16-24 o5 | Clap 32-36" && s.stepState(0) == "kept" && s.step(0)["why"].str() == "The audio was cut.");
    }
    {
        Song s;                                         // a cut and a copy: all of what he made of them goes, once he agrees
        s.run("[{'kind':'audio.copy'," + s.of(s.verse) + "," + s.on(s.dub) + ",'bar':2},{'kind':'audio.cut'," + s.of(s.verse) + ",'bar':5}]");
        s.cubase.edit("Split", [](host::FakeCubase& c) {
            c.split(host::eventsOf(c.track("Vox")->handle)[0].id, 8);
            c.split(host::eventsOf(c.track("Dub")->handle)[0].id, 8);
        });
        const std::string now = s.on("Vox") + " / " + s.on("Dub");
        s.putBack();
        CHECK(now == "Verse 4-8 o1 | Verse 8-16 o3 | Verse 16-20 o7 | Clap 32-36 / Verse 4-8 o1 | Verse 8-20 o3" && s.on("Vox") + " / " + s.on("Dub") == now &&
              s.step(0)["why"].str() == "The audio was cut." && s.step(1)["why"].str() == "The audio was cut.");
        s.w.finish();
        s.w.desk->goBack(kStudio, "r1", { false, { 1, 2 } });
        s.w.run();
        CHECK(s.on("Vox") + " / " + s.on("Dub") == "Verse 4-20 o1 | Clap 32-36 / " && s.w.windowState() == TaskState::PutBack);
    }
    {
        Song s;                                         // deleted, and another one lies in its place: that one is nobody's piece
        s.cubase.addAudio(s.vox, 4, 20, "Verse");
        s.cubase.audio(host::eventsOf(s.vox)[1].id)->volume = -9;
        s.run("[{'kind':'audio.change'," + s.of(s.verse) + ",'volume':'-9 dB'}]");
        s.cubase.edit("Delete", [](host::FakeCubase& c) { auto& all = c.track("Vox")->audio; all.erase(all.begin()); });
        s.later();
        CHECK(!s.w.press("Put back") && s.on("Vox") == "Verse 4-20 v-9 | Clap 32-36");
    }
}

// Cut in a second round, and the cut is put back as another event: the first round still knows it.
void cameBack()
{
    Song s;
    const std::string one = s.of(s.verse);
    s.run("[{'kind':'audio.change'," + one + ",'volume':'-9 dB'}]");
    s.w.finish();
    s.run("[{'kind':'audio.cut'," + one + ",'bar':4,'as':'$b'},{'kind':'audio.delete','event':'$b'}]");
    s.his();
    s.later();
    CHECK(s.on("Vox") == "Verse 4-12 o1 v-9 | Clap 32-36");
    s.putBack();
    s.w.finish();
    CHECK(s.on("Vox") == "Verse 4-20 o1 v-9 | Clap 32-36" && host::eventsOf(s.vox)[0].id == s.verse);
    s.later();
    s.w.desk->goBack(kStudio, "r1", { false, { 1 } });
    s.w.run();
    CHECK(s.on("Vox") == "Verse 4-20 o1 | Clap 32-36");
    s.cubase.undo();                                            // ... and the one before is back
    s.cubase.undo();
    s.later();
    s.w.desk->goBack(kStudio, "r1", { false, { 1 } });
    s.w.run();
    CHECK(s.on("Vox") == "Verse 4-12 o1 | Clap 32-36");
}

void withOtherSteps()
{
    Song s;                                             // onto a track the same task makes
    s.run("[{'kind':'track.create','type':'audio','name':'Double','as':'$t'},{'kind':'audio.move'," + s.of(s.clap) + ",'track':'$t','bar':1},{'kind':'audio.copy'," + s.of(s.verse) + ",'track':'$t'}]");
    CHECK(s.on("Double") == "Clap 0-4 | Verse 20-36 o1" && s.on("Vox") == "Verse 4-20 o1" && s.cubase.rows.size() == 1 && s.w.windowState() == TaskState::Done);
    s.his();
    s.putBack();
    CHECK(!s.cubase.track("Double") && s.on("Vox") == "Verse 4-20 o1 | Clap 32-36");
    CHECK(s.w.windowState() == TaskState::PutBack);

    Song o;                                             // with something of his on it the track stays, and so does what needs it
    o.run("[{'kind':'track.create','type':'audio','name':'Double','as':'$t'},{'kind':'audio.copy'," + o.of(o.clap) + ",'track':'$t'}]");
    o.cubase.addAudio(o.cubase.track("Double")->handle, 60, 64, "His");
    o.his();
    o.putBack();
    CHECK(o.on("Double") == "His 60-64" && o.stepState(1) == "put_back" && o.step(0)["why"].str().find("audio on the track that is not from this task") != std::string::npos);

    Song v;                                             // in a new version of the track, by the ids of the old one
    v.run("[{'kind':'version.create'," + v.on(v.vox) + ",'copy':true},{'kind':'audio.move'," + v.of(v.clap) + ",'bar':3},{'kind':'audio.delete'," + v.of(v.verse) + "}]");
    CHECK(v.on("Vox") == "Clap 8-12" && v.w.windowState() == TaskState::Done);
    v.his();
    v.putBack();
    CHECK(v.on("Vox") == "Verse 4-20 o1 | Clap 32-36" && v.w.windowState() == TaskState::PutBack);
    CHECK(v.says("[{'kind':'version.create'," + v.on(v.vox) + ",'copy':false},{'kind':'audio.move'," + v.of(v.clap) + ",'bar':3}]", "other_version", "another version"));
    CHECK(v.says("[{'kind':'audio.move'," + v.of(v.clap) + ",'bar':3},{'kind':'version.create'," + v.on(v.vox) + ",'copy':true}]", "wrong_order", "audio events"));

    Song d;
    d.run("[{'kind':'track.delete'," + d.on(d.vox) + "}]");
    CHECK(d.w.shown.steps[0].rows[0].oldValue->text == "audio track, 2 audio events");

    Song no;                                            // one that cannot go holds all of it back, and is named
    no.cubase.addTrack(512, "Marker");                    // CU_TRACK_OTHER
    no.cubase.turn();
    const std::string marker = "'track':'" + no.track("Marker") + "'";
    CHECK(no.refused("[{'kind':'track.delete'," + no.on(no.vox) + "},{'kind':'track.delete'," + marker + "}]").starts_with("wrong_kind: \"Marker\" is a track of the type \"other\", which cannot be deleted here. MIDI,"));
    CHECK(no.refused("[{'kind':'audio.move'," + no.of(no.clap) + "," + marker + "}]") == "wrong_kind: Audio events go on audio tracks. \"Marker\" is a track of the type \"other\"." && host::eventsOf(no.vox).size() == 2);
}

// Of a core that cannot keep an event: only Cubase's Undo brings it back.
void withoutKeeping()
{
    Song s;
    s.cubase.noKeep = true;
    host::stop();
    host::start(host::table());
    s.run("[{'kind':'audio.cut'," + s.of(s.verse) + ",'bar':3},{'kind':'audio.delete'," + s.of(s.clap) + "}]");
    CHECK(s.on("Vox") == "Verse 4-8 o1 | Verse 8-20 o3");
    s.putBack();
    CHECK(s.on("Vox") == "Verse 4-20 o1 | Clap 32-36");

    Song l;
    l.cubase.noKeep = true;
    host::stop();
    host::start(host::table());
    l.run("[{'kind':'audio.cut'," + l.of(l.verse) + ",'bar':3},{'kind':'audio.change'," + l.of(l.clap) + ",'mute':true}]");
    l.his();
    l.putBack();
    CHECK(l.on("Vox") == "Verse 4-8 o1 | Verse 8-20 o3 | Clap 32-36" && l.stepState(0) == "kept" && l.step(0)["why"].str().starts_with("Only Cubase's own Undo brings it back"));
}

// The track has been switched between musical and linear time base: Cubase would give what was kept another length.
void otherTimeBaseSince()
{
    Song s;
    s.run("[{'kind':'audio.cut'," + s.of(s.verse) + ",'bar':3},{'kind':'audio.delete'," + s.of(s.clap) + "}]");
    s.cubase.otherTimeBase = true;
    s.his();
    s.putBack();
    CHECK(s.on("Vox") == "Verse 4-8 o1 | Verse 8-20 o3" && s.stepState(0) == "kept" && s.stepState(1) == "kept");
    CHECK(s.step(0)["why"].str().starts_with("Only Undo in Cubase brings it back") && s.step(1)["why"].str().starts_with("Only Undo in Cubase brings it back"));
}

// He has changed it between the question and the click, or Cubase refuses it then: nothing of the task is done.
void notAsShown()
{
    Song s;
    s.propose("[{'kind':'audio.change'," + s.of(s.clap) + ",'volume':'-6 dB'},{'kind':'audio.move'," + s.of(s.verse) + ",'bar':10}]");
    s.cubase.audio(s.verse)->start += 1;
    s.w.click();
    CHECK(s.on("Vox") == "Verse 5-20 o1 | Clap 32-36" && s.w.windowState() == TaskState::Refused);
    Song l;
    l.propose("[{'kind':'audio.change'," + l.of(l.clap) + ",'volume':'-6 dB'},{'kind':'audio.move'," + l.of(l.verse) + ",'bar':10}]");
    l.cubase.track("Vox")->locked = true;
    l.w.click();
    CHECK(l.on("Vox") == "Verse 4-20 o1 | Clap 32-36");
}

} // namespace

void audioStepTests()
{
    everyKind();
    crossfades();
    whatIsShown();
    refusals();
    musicalModeAndParts();
    hisSince();
    cutSince();
    cameBack();
    withOtherSteps();
    withoutKeeping();
    otherTimeBaseSince();
    notAsShown();
}
