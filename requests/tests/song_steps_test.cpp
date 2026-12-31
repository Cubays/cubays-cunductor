// tempo.set, signature.set, audio.import and audio.render: from the client's JSON into the made-up Cubase and back.
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <thread>

#include "cunductor/audio_file.h"
#include "cunductor/render_folder.h"
#include "playback.h"
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;
namespace fs = std::filesystem;

namespace {

// A folder of the test with a short WAV file in it, gone afterwards.
struct Disk {
    fs::path folder = fs::temp_directory_path() / "cunductor-song-steps";
    std::string wav;

    Disk()
    {
        fs::remove_all(folder);
        fs::create_directories(folder / "renders");
        host::useRenderFolder(text(folder / "renders"));
        std::ofstream out(folder / "tone.wav", std::ios::binary);
        const auto put = [&](uint32_t v, int bytes) {
            for (int i = 0; i < bytes; ++i) out.put((char)(v >> (8 * i)));
        };
        out << "RIFF";
        put(36 + 4 * 88200, 4);
        out << "WAVEfmt ";
        put(16, 4), put(1, 2), put(1, 2), put(44100, 4), put(88200, 4), put(2, 2), put(16, 2);
        out << "data";
        put(4 * 88200, 4);
        for (int i = 0; i < 4 * 44100; ++i) put(1000, 2);     // as long as the made-up Cubase makes an event
        wav = text(folder / "tone.wav");
    }
    // The label of a loop program: `beats` of a loop, or a single sound with the one-shot bit.
    void label(bool oneShot, uint32_t beats) const
    {
        std::ofstream out(folder / "tone.wav", std::ios::binary | std::ios::app);
        const auto put = [&](uint32_t v, int bytes) {
            for (int i = 0; i < bytes; ++i) out.put((char)(v >> (8 * i)));
        };
        out << "acid";
        put(24, 4), put(oneShot ? 5 : 4, 4), put(60, 2), put(0x80, 2), put(0, 4), put(beats, 4), put(4, 2), put(4, 2), put(0, 4);
    }
    ~Disk()
    {
        host::useRenderFolder("");
        std::error_code ec;
        fs::remove_all(folder, ec);
    }
    static std::string text(const fs::path& p)
    {
        const std::u8string s = p.u8string();
        return std::string(s.begin(), s.end());
    }
    static std::string json(const std::string& s) { return Json(s).dump().substr(1, Json(s).dump().size() - 2); }
    std::string import(const std::string& more = "") const { return "{'kind':'audio.import','file':'" + json(wav) + "','bar':5" + more + "}"; }
};

// The level is read on another thread: the made-up clock must not run away from it.
void patient(SongWorld& s)
{
    s.w.turn = [&s] {
        s.cubase.turn();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    };
}

void tempoAndSignature()
{
    {
        SongWorld s;
        s.run("[{'kind':'tempo.set','bpm':174},{'kind':'signature.set','signature':'3/4'}]");
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.bpm == 174 && s.cubase.signatures.at(1) == std::make_pair(3, 4));
        CHECK(s.w.shown.steps[0].title == "Tempo 120 to 174 BPM" && s.w.shown.steps[1].title == "Time signature 4/4 to 3/4");
        CHECK(s.cubase.rows.size() == 1 && s.cubase.rows[0].title == "Add a bass");
        s.putBack();
        CHECK(s.cubase.bpm == 120 && s.cubase.signatures.at(1) == std::make_pair(4, 4) && s.result()["state"].str() == "put_back");
    }
    {
        SongWorld s;                    // he has set another one since
        s.run("[{'kind':'tempo.set','bpm':174}]");
        s.cubase.bpm = 90;
        s.his();
        s.putBack();
        CHECK(s.cubase.bpm == 90 && s.step(0)["why"].str() == "The tempo was changed." && s.step(0)["now"].str() == "90 BPM");
    }
    {
        SongWorld s;                    // changed while the window waited
        s.propose("[{'kind':'tempo.set','bpm':174}]");
        s.cubase.bpm = 100;
        s.w.click();
        CHECK(s.cubase.bpm == 100 && s.w.windowState() == TaskState::Refused);
    }
    {
        SongWorld s;
        CHECK(s.refused("[{'kind':'tempo.set','bpm':120}]").starts_with("no_change"));
        CHECK(s.refused("[{'kind':'tempo.set','bpm':0.5}]") == "bad_value: A tempo goes from 1 to 360 BPM." && s.refused("[{'kind':'tempo.set','bpm':20}]") == "taken");
        CHECK(s.refused("[{'kind':'signature.set','signature':'4/4'}]").starts_with("no_change"));
        CHECK(s.refused("[{'kind':'signature.set','signature':'3/5'}]").starts_with("bad_value"));
        CHECK(s.refused("[{'kind':'signature.set','signature':'waltz'}]").starts_with("bad_step"));
    }
}

// Whether it follows the tempo: as Cubase does it by hand, but what calls itself a one-shot keeps its length; or as asked.
void importedTempo()
{
    constexpr char kPlain[] = "4.0 s long", kFollows[] = "1.0 s long, Follow Tempo";
    enum { kCubase, kOwn, kFollow };            // CuSongImportTempo
    const struct { int beats; bool oneShot; const char *more, *there; int asked; const char* told; } kTempo[] = {
        { 0, false, "", kPlain, kCubase, "" },
        { 2, false, "", kFollows, kCubase, "stretched" },
        { 2, true, "", kPlain, kOwn, "one-shot" },
        { 2, false, ",'musical_mode':false", kPlain, kOwn, "" },
        { 2, true, ",'musical_mode':false", kPlain, kOwn, "" },
        { 2, true, ",'musical_mode':true", kFollows, kFollow, "" },
    };
    for (const auto& t : kTempo) {
        Disk disk;
        if (t.beats) disk.label(t.oneShot, (uint32_t)t.beats);
        SongWorld s;
        s.cubase.importBeats = t.beats;
        s.run("[" + disk.import(t.more) + "]");
        const Json step = s.step(0);
        const bool follows = t.there == kFollows;
        CHECK(s.w.windowState() == TaskState::Done && s.stepState(0) == "done" && s.cubase.importTempo == t.asked && step["now"].str() == t.there);
        CHECK(step["musical_mode"].boolOr(!follows) == follows && step["seconds"].numberOr(0) == (follows ? 1 : 4) && step["file_seconds"].numberOr(0) == 4);
        CHECK(step["bpm"].numberOr(0) == (follows ? 30 : 0));
        CHECK(*t.told ? step["about_tempo"].str().find(t.told) != std::string::npos : step["about_tempo"].isNull());
    }
}

void import()
{
    Disk disk;
    {
        SongWorld s;
        s.run("[" + disk.import(",'as':'$tone'") + "]");
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.tracks.size() == 1 && s.cubase.tracks[0].name == "tone" && s.cubase.importedAt == 16);
        CHECK(s.w.shown.steps[0].title == "Import tone.wav onto a new track at bar 5" && s.w.shown.steps[0].note.find("cunductor-song-steps") != std::string::npos);
        CHECK(s.w.shown.steps[0].summary == "4.0 s long" && s.step(0)["id"].str() == s.track("tone"));
        s.putBack();
        CHECK(s.cubase.tracks.empty() && s.result()["state"].str() == "put_back");
    }
    // What he has done with it makes it his.
    constexpr char kEvents[] = "There is more on the track now, or its audio was moved or changed.";
    constexpr char kRouting[] = "Sends or the output of the track were changed.";
    const struct { void (*change)(host::FakeCubase&); const char* why; } kHis[] = {
        { [](host::FakeCubase& c) { c.tracks[0].name = "Mine"; }, "The track was renamed." },
        { [](host::FakeCubase& c) { c.tracks[0].inserts.push_back("Comp"); }, "There is a plug-in on the track now." },
        { [](host::FakeCubase& c) { c.channel(c.tracks[0].handle).volume = -6; }, "Volume, pan or mute of the track were changed." },
        { [](host::FakeCubase& c) { c.tracks[0].events += ", another"; }, kEvents },
        { [](host::FakeCubase& c) { c.addPart(c.tracks[0].handle, 0, 4, "Mine"); }, kEvents },
        { [](host::FakeCubase& c) { c.channel(c.tracks[0].handle).sends[0].on = true; }, kRouting },
        { [](host::FakeCubase& c) { c.channel(c.tracks[0].handle).output.name = "Bus"; }, kRouting },
        { [](host::FakeCubase& c) { c.tracks[0].versions = { { "v1", 1, {} }, { "v2", 2, {} } }; }, "The track has another version now." },
        { [](host::FakeCubase& c) { c.tracks[0].madeIn = c.visit; c.tracks[0].more = host::Answer::Yes; }, "There is automation or EQ on the track now." },
    };
    for (const auto& his : kHis) {
        SongWorld s;
        s.run("[" + disk.import() + "]");
        CHECK(s.cubase.framedTracks.size() == 1 && s.cubase.framedEvents.size() == 1 && s.cubase.tracks.back().audio.contains(s.cubase.framedEvents[0]));
        his.change(s.cubase);
        s.his();
        s.later();
        s.putBack();
        CHECK(s.cubase.tracks.size() == 1 && s.step(0)["why"].str() == his.why && s.step(0)["with_consent"].boolOr(false));
        s.w.desk->goBack(kStudio, "r1", { false, { 1 } });
        s.w.run();
        CHECK(s.cubase.tracks.empty() && s.stepState(0) == "put_back" && !s.step(0)["overwrote"].isNull());
    }
    {
        SongWorld s;                    // what cannot be read is not taken for untouched
        s.run("[" + disk.import() + "]");
        s.cubase.contentFails = true;
        s.his();
        s.putBack();
        CHECK(s.cubase.tracks.size() == 1 && s.step(0)["why"].str().starts_with("It cannot be read whether there is more") && s.step(0)["with_consent"].boolOr(false));
        s.w.desk->goBack(kStudio, "r1", { false, { 1 } });
        s.w.run();
        CHECK(s.cubase.tracks.empty());
    }
    {
        SongWorld s;                    // what his settings put on every new track does not count
        s.cubase.importInserts = { "Gate" };
        s.run("[" + disk.import(",'name':'Kick'") + "]");
        CHECK(s.cubase.tracks[0].name == "Kick");
        s.putBack();
        CHECK(s.cubase.tracks.empty());
    }
    {
        SongWorld s;                    // later steps use the track, and it takes no parts and no instrument
        s.run("[" + disk.import(",'as':'$t'") + ",{'kind':'mix.set','track':'$t','volume':'-8 dB'}]");
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.channel(s.cubase.tracks[0].handle).volume == -8);
        s.putBack();
        CHECK(s.cubase.tracks.empty());
        CHECK(s.refused("[" + disk.import(",'as':'$t'") + ",{'kind':'part.create','track':'$t','bar':1,'bars':1}]").starts_with("wrong_kind"));
        CHECK(s.refused("[" + disk.import(",'as':'$t'") + ",{'kind':'instrument.set','track':'$t','instrument':'Retrologue'}]").starts_with("no_slot"));
    }
    {
        SongWorld s;                    // he added an audio track at the same moment: the file is in, its track is anybody's guess
        s.cubase.importUnsure = true;
        s.run("[" + disk.import() + "]");
        CHECK(s.w.windowState() == TaskState::Done && s.stepState(0) == "done" && s.step(0)["now"].str().starts_with("the file is in the project, but which track"));
        CHECK(s.step(0)["id"].isNull());
        for (const char* then : { "{'kind':'mix.set','track':'$t','volume':'-8 dB'}", "{'kind':'automation.write','track':'$t','value':'volume','points':[[1,1,-6]]}",
                                  "{'kind':'audio.render','from_bar':1,'to_bar':2,'tracks':['$t']}", "{'kind':'track.colour','track':'$t','colour':'red'}" }) {
            SongWorld t;
            t.cubase.importUnsure = true;
            t.run("[" + disk.import(",'as':'$t'") + "," + then + "]");
            CHECK(t.stepState(0) == "done" && t.stepState(1) != "done" && t.step(1)["why"].str().find("not certain which one it is") != std::string::npos);
            CHECK(t.cubase.tracks.size() == 1 && t.cubase.tracks[0].name == "tone" && t.cubase.renders.empty());
        }
    }
    {
        SongWorld s;                    // another mod's import or render runs: it waits for it
        s.propose("[" + disk.import() + "]");
        s.cubase.job = [] {};
        s.cubase.jobLeft = 5;
        s.w.click();
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.tracks.size() == 1);
    }
    {
        SongWorld s;                    // Cubase cannot use it after all
        s.cubase.jobFails = -11;
        s.run("[" + disk.import() + "]");
        CHECK(s.w.heading() == "Nothing changed" && s.result()["state"].str() == "stopped" && s.cubase.tracks.empty() && s.step(0)["why"].str() == "Cubase cannot use the file.");
    }
    {
        SongWorld s;
        CHECK(s.refused("[{'kind':'audio.import','file':'tone.wav','bar':1}]").starts_with("bad_file"));
        CHECK(s.refused("[{'kind':'audio.import','file':'" + Disk::json(disk.wav) + "x','bar':1}]").starts_with("bad_file"));
        CHECK(s.refused("[{'kind':'audio.import','file':'" + Disk::json(disk.wav) + "','bar':300}]").starts_with("out_of_range"));
        CHECK(s.refused("[" + disk.import(",'musical_mode':'yes'") + "]").starts_with("bad_step"));
        CHECK(s.refused("[{'kind':'audio.import','file':'" + Disk::json(disk.wav) + "'}]").starts_with("bad_step"));
    }
}

// Onto an audio track that is there: no track is made, and Cubase's Undo takes the audio off again.
void importedOnto()
{
    Disk disk;
    const std::string own = ",'musical_mode':false";
    {
        SongWorld s;
        const uint64_t hits = s.cubase.addTrack(host::FakeCubase::kAudio, "Hits");
        s.cubase.track(hits)->audio[900] = { 0, 4, "Old", "", 4 };
        s.cubase.addTrack(host::FakeCubase::kMidi, "Keys");
        s.cubase.turn();
        const std::string onto = own + ",'track':'" + s.track("Hits") + "'";
        s.run("[" + disk.import(onto + ",'event_as':'$e'") + ",{'kind':'audio.copy','event':'$e','bar':9}]");
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.tracks.size() == 2 && s.cubase.track(hits)->audio.size() == 3 && s.cubase.importedAt == 16);
        CHECK(s.w.shown.steps[0].title == "Import tone.wav onto Hits at bar 5" && s.w.shown.steps[0].effect == Effect::Create);
        const Json step = s.step(0);
        CHECK(step["id"].str() == s.track("Hits") && step["event"].str().starts_with("a-") && step["seconds"].numberOr(0) == 4 && step["now"].str() == "4.0 s long" && step["file"].str() == disk.wav);
        s.putBack();
        CHECK(s.cubase.tracks.size() == 2 && s.cubase.track(hits)->audio.size() == 1 && s.cubase.track(hits)->audio.contains(900) && s.w.windowState() == TaskState::PutBack);

        // Something of his on top: it is there still.
        s.run("[" + disk.import(onto) + "]");
        s.his();
        s.later();
        CHECK(s.stepState(0) == "done" && s.cubase.track(hits)->audio.size() == 2);

        CHECK(s.refused("[" + disk.import(",'track':'" + s.track("Keys") + "'") + "]") == "wrong_kind: An audio file goes on an audio track. \"Keys\" is a track of the type \"midi\".");
        CHECK(s.refused("[" + disk.import(onto + ",'name':'Hit'") + "]").starts_with("bad_step: \"name\" is the name of a new track"));
        CHECK(s.refused("[" + disk.import(",'track':'nope'") + "]").starts_with("unknown_id"));
    }
    {
        SongWorld s;                    // two files on one new track, whichever way it was made
        s.run("[{'kind':'track.create','type':'audio','name':'Hits','as':'$t'}," + disk.import(own + ",'track':'$t'") + "," + "{'kind':'audio.import','file':'" + Disk::json(disk.wav) + "','bar':9,'track':'$t'" + own + "}]");
        for (int i = 0; i < 3; ++i) CHECK(s.stepState(i) == "done");
        CHECK(s.cubase.tracks.size() == 1 && s.cubase.tracks[0].audio.size() == 2);
        s.putBack();
        CHECK(s.cubase.tracks.empty() && s.result()["state"].str() == "put_back");
        s.run("[" + disk.import(own + ",'as':'$t'") + ",{'kind':'audio.import','file':'" + Disk::json(disk.wav) + "','bar':9,'track':'$t','event_as':'$e'" + own + "},{'kind':'audio.change','event':'$e','volume_by':'-3 dB'}]");
        for (int i = 0; i < 3; ++i) CHECK(s.stepState(i) == "done");
        CHECK(s.cubase.tracks.size() == 1 && s.cubase.tracks[0].audio.size() == 2 && s.cubase.tracks[0].audio.rbegin()->second.volume == -3);
        s.putBack();
        CHECK(s.cubase.tracks.empty() && s.result()["state"].str() == "put_back");
    }
    {
        SongWorld s;                    // Cubase cannot use it after all
        const uint64_t hits = s.cubase.addTrack(host::FakeCubase::kAudio, "Hits");
        s.cubase.turn();
        s.cubase.jobFails = -11;
        s.run("[" + disk.import(",'track':'" + s.track("Hits") + "'") + "]");
        CHECK(s.w.heading() == "Nothing changed" && s.cubase.track(hits)->audio.empty() && s.step(0)["why"].str() == "Cubase cannot use the file.");
    }
}

// The event has a name too: import, copy and process are one task.
void importedEvent()
{
    Disk disk;
    const std::string own = ",'musical_mode':false,'as':'$t','event_as':'$e'", open = ",'as':'$t','event_as':'$e'";
    const auto events = [](SongWorld& s) { return s.cubase.tracks[0].audio; };
    {
        SongWorld s;
        s.run("[" + disk.import(own) + ",{'kind':'audio.copy','event':'$e','bar':3,'as':'$c'},{'kind':'audio.process','events':['$c'],'processes':[{'do':'reverse'}]},"
              "{'kind':'audio.copy','event':'$e'},{'kind':'audio.cut','event':'$e','bar':6,'as':'$rest'},{'kind':'audio.delete','event':'$rest'},{'kind':'audio.change','event':'$e','volume_by':'-3 dB'},{'kind':'mix.set','track':'$t','volume':'-8 dB'}]");
        for (int i = 0; i < 8; ++i) CHECK(s.stepState(i) == "done");
        const auto all = events(s);
        const auto at = [&](double start) { return std::find_if(all.begin(), all.end(), [&](const auto& e) { return std::fabs(e.second.start - start) < 1e-6; }); };
        CHECK(all.size() == 3 && at(8) != all.end() && at(16) != all.end() && at(24) != all.end());
        CHECK(at(8)->second.processes.size() == 1 && at(16)->second.processes.empty() && at(16)->second.end == 20 && at(16)->second.volume == -3 && at(24)->second.end == 32);
        CHECK(s.step(0)["event"].isNull() == false && s.step(0)["file"].str() == disk.wav && !s.step(0)["copied"].boolOr(true));
        CHECK(s.w.shown.steps[1].title == "Copy audio tone on tone (new)");
    }
    {
        SongWorld s;                    // all of it goes again
        s.run("[" + disk.import(own) + ",{'kind':'audio.copy','event':'$e','bar':3},{'kind':'audio.change','event':'$e','name':'Hit'}]");
        CHECK(s.w.windowState() == TaskState::Done && events(s).size() == 2);
        s.putBack();
        CHECK(s.cubase.tracks.empty() && s.result()["state"].str() == "put_back");
    }
    {
        SongWorld s;                    // Cubase stretches a loop: it goes on with the length it has got
        disk.label(false, 2);
        s.cubase.importBeats = 2;
        s.run("[" + disk.import(open) + ",{'kind':'audio.copy','event':'$e','bar':9,'as':'$c'},{'kind':'audio.move','event':'$c','bar':10},{'kind':'audio.change','event':'$c','pitch':-2}]");
        for (int i = 0; i < 4; ++i) CHECK(s.stepState(i) == "done");
        const auto copied = events(s);
        CHECK(copied.size() == 2 && std::fabs(copied.rbegin()->second.start - 36) < 1e-4 && std::fabs(copied.rbegin()->second.end - 38) < 1e-4);
        s.putBack();
        CHECK(s.cubase.tracks.empty());
        // What counts on the length waits for it.
        for (const char* then : { "{'kind':'audio.copy','event':'$e'}", "{'kind':'audio.copy','event':'$e','bar':9,'times':2}", "{'kind':'audio.copy','event':'$e','bar':9,'to':[10,1]}", "{'kind':'audio.glue','events':['$e','$e2']}",
                                  "{'kind':'audio_clip.set','event':'$e','bars':1}", "{'kind':'audio.process','events':['$e'],'processes':[{'do':'time_stretch','factor':2}]}" })
            CHECK(s.refused("[" + disk.import(open) + "," + disk.import(",'event_as':'$e2'") + "," + then + "]").starts_with("length_unknown: How long this audio"));
        for (const char* then : { "{'kind':'audio.cut','event':'$e','bar':6}", "{'kind':'audio.change','event':'$e','end':[6,1]}", "{'kind':'audio.stretch','event':'$e','factor':2}" })
            CHECK(s.refused("[" + disk.import(open) + "," + then + "]").starts_with("out_of_range: How long this audio"));
        CHECK(s.refused("[" + disk.import(open) + ",{'kind':'audio.copy','event':'$t','bar':3}]") == "wrong_kind: \"$t\" is a track. Here goes an audio event; an audio.import names its one with \"event_as\".");
        CHECK(s.refused("[" + disk.import(",'as':'$x','event_as':'$x'") + "]").starts_with("bad_name"));
    }
    {
        SongWorld s;                    // his preferences have it copied into the project
        const fs::path copy = disk.folder / "Audio" / "tone.wav";
        fs::create_directories(copy.parent_path());
        fs::copy_file(pathOf(disk.wav), copy);
        s.cubase.importCopies = Disk::text(copy);
        s.run("[" + disk.import(own) + ",{'kind':'audio.copy','event':'$e','bar':3}]");
        CHECK(s.stepState(1) == "done" && s.step(0)["copied"].boolOr(false) && s.step(0)["file"].str() == Disk::text(copy));
    }
}

void exportStems()
{
    Disk disk;
    const fs::path project = disk.folder / "project";
    fs::create_directories(project);
    const auto tracks = [](SongWorld& s) {
        patient(s);
        s.cubase.addTrack(host::FakeCubase::kAudio, "Vox");
        s.cubase.addTrack(host::FakeCubase::kInstrument, "Bass");
        s.cubase.addTrack(host::FakeCubase::kMidi, "Keys");
        s.cubase.turn();
    };
    const auto two = [](SongWorld& s) { return "'tracks':['" + s.track("Vox") + "','" + s.track("Bass") + "']"; };
    {
        SongWorld s;                    // into a new folder of the project, the mix with them
        tracks(s);
        s.cubase.folder = project.string();
        for (int n = 1; n <= 2; ++n) {
            s.run("[{'kind':'audio.export','from_bar':9,'to_bar':16," + two(s) + ",'mix':true,'tail_seconds':3}]");
            const Json step = s.step(0);
            const std::vector<Json>& files = step["files"].items();
            CHECK(s.w.windowState() == TaskState::Done && s.w.shown.steps[0].title == "Export bars 9 to 16, Vox, Bass, " + host::projectName() + ", about 19 s");
            CHECK(step["state"].str() == "done" && files.size() == 3 && step["seconds"].numberOr(0) == 19 && step["bits"].intOr(0) == 24 && step["now"].str() == "3 audio files of 19.0 s");
            CHECK(step["folder"].str() == Disk::text(project / "Mixdown" / (n == 1 ? "Stems bars 9-16" : "Stems bars 9-16 (2)")) && fs::exists(pathOf(files[1]["file"].str())));
            CHECK(files[0]["track"].str() == s.track("Vox") && files[2]["name"].str() == host::projectName() && files[2]["file"].str().ends_with("\\" + host::projectName() + ".wav") && files[2]["track"].isNull() && files[0]["peak_db"].items().size() == 2);
        }
        const auto& e = s.cubase.exports[0];
        CHECK((e.channels == std::vector<uint64_t>{ s.cubase.track("Vox")->channel, s.cubase.track("Bass")->channel, 1 }) && e.start == 32 && e.end == 64 && e.tail == 3 && e.effects == 0 && e.sampleRate == 0);
        CHECK(!s.w.offers("Put back") && s.result()["can_put_back"].isNull() && s.cubase.rows.empty());
    }
    {
        SongWorld s;                    // the mix under a name of the client
        tracks(s);
        s.cubase.folder = project.string();
        const std::string mix = "[{'kind':'audio.export','from_bar':1,'to_bar':1,'mix':true,'mix_name':'";
        for (const char* bad : { "a/b", "x.", " x", "what?" }) CHECK(s.refused(mix + bad + "'}]").starts_with("bad_step"));
        s.run(mix + "Demo 2'}]");
        CHECK(s.step(0)["files"].items()[0]["name"].str() == "Demo 2" && s.step(0)["files"].items()[0]["file"].str().ends_with("\\Demo 2.wav"));
    }
    {
        SongWorld s;                    // to the client's own folder, and what cannot be
        tracks(s);
        s.cubase.folder.clear();
        s.cubase.renderLevel = 0;
        const std::string mine = Disk::text(disk.folder / "mine"), start = "[{'kind':'audio.export','from_bar':1,'to_bar':1,", all = start + two(s) + ",'folder':'" + Disk::json(mine) + "'";
        CHECK(s.refused(start + two(s) + "}]").starts_with("bad_folder") && s.refused(start + two(s) + ",'folder':'stems'}]").starts_with("bad_folder"));
        CHECK(s.refused(start + "'folder':'" + Disk::json(mine) + "'}]").starts_with("bad_step") && s.refused(start + "'tracks':['" + s.track("Keys") + "'],'folder':'" + Disk::json(mine) + "'}]").starts_with("wrong_kind"));
        CHECK(s.refused(all + ",'bits':20}]").starts_with("bad_step") && s.refused(all + ",'effects':'wet'}]").starts_with("bad_step") && s.refused(all + ",'tail_seconds':601}]").starts_with("bad_step"));
        CHECK(s.refused(all + ",'sample_rate':5}]").starts_with("bad_step") && s.cubase.exports.empty());
        s.run(all + ",'effects':'dry','bits':16,'sample_rate':44100}]");
        CHECK(s.step(0)["now"].str() == "2 audio files of 2.0 s, 2 silent" && s.step(0)["folder"].str() == mine && s.cubase.exports[0].effects == 1 && s.cubase.exports[0].bits == 16 && s.cubase.exports[0].sampleRate == 44100 && !s.step(0).has("mixer_history"));
        s.run(start + two(s) + ",'effects':'groups','folder':'" + Disk::json(Disk::text(disk.folder / "groups")) + "'}]");
        CHECK(s.cubase.exports[1].effects == 2 && s.step(0).has("mixer_history"));
        s.run(all + "}]");              // the files are there by now
        CHECK(s.result()["state"].str() == "stopped" && s.step(0)["why"].str().starts_with("There is a file of that name in the folder"));
    }
    {
        SongWorld s;                    // a track the task makes; cancelled in Cubase
        tracks(s);
        s.cubase.folder = project.string();
        s.run("[" + disk.import(",'as':'$t'") + ",{'kind':'audio.export','from_bar':1,'to_bar':2,'tracks':['$t']}]");
        CHECK(s.stepState(1) == "done" && s.cubase.exports.size() == 1);
        s.cubase.jobFails = -11;
        s.run("[{'kind':'audio.export','from_bar':1,'to_bar':2,'mix':true}]");
        CHECK(s.w.heading() == "Nothing changed" && s.step(0)["why"].str().starts_with("The export was cancelled in Cubase") && s.step(0)["files"].isNull());
    }
}

void render()
{
    Disk disk;
    const auto output = disk.folder / "Audio" / "Cunductor";
    {
        SongWorld s;
        s.cubase.folder.clear();
        CHECK(s.refused("[{'kind':'audio.render','from_bar':1,'to_bar':1}]").starts_with("bad_folder"));
        CHECK(s.cubase.renders.empty() && !fs::exists(output));
    }
    {
        SongWorld s;
        s.cubase.folder = Disk::text(disk.folder / "blocked");
        fs::create_directory(disk.folder / "blocked");
        std::ofstream(disk.folder / "blocked" / "Audio") << "occupied";
        s.run("[{'kind':'audio.render','from_bar':1,'to_bar':1}]");
        CHECK(s.cubase.renders.empty() && s.step(0)["file"].isNull() && fs::is_empty(disk.folder / "renders"));
    }
    {
        SongWorld s;
        s.cubase.folder = Disk::text(disk.folder);
        patient(s);
        s.run("[{'kind':'audio.render','from_bar':9,'to_bar':16}]");
        const Json step = s.step(0);
        CHECK(s.w.windowState() == TaskState::Done && s.w.shown.steps[0].title == "Render bars 9 to 16, whole mix, about 16 s");
        CHECK(s.cubase.renders.size() == 1 && s.cubase.renders[0].start == 32 && s.cubase.renders[0].end == 64 && s.cubase.renders[0].tracks.empty());
        CHECK(step["state"].str() == "done" && step["seconds"].numberOr(0) == 16 && step["sample_rate"].intOr(0) == 44100 && step["channels"].intOr(0) == 2);
        CHECK(step["file"].str() == s.cubase.renders[0].file && fs::exists(pathOf(step["file"].str())) && pathOf(step["file"].str()).parent_path() == output);
        CHECK(step["peak_db"].items().size() == 2 && std::fabs(step["peak_db"].items()[0].numberOr(0) + 6) < 0.11 && std::fabs(step["peak_db"].items()[1].numberOr(0) + 12) < 0.11);
        CHECK(std::fabs(step["rms_db"].items()[0].numberOr(0) + 6) < 0.11 && !step["silent"].boolOr(true) && step["now"].str() == "16.0 s, peak -6.0 dB");
        CHECK(step["kept"].str().find("until it is deleted") != std::string::npos && step["kept"].str().find("older than a week") == std::string::npos);
        const auto saved = pathOf(step["file"].str());
        if (fs::exists(saved)) fs::last_write_time(saved, fs::file_time_type::clock::now() - std::chrono::hours(24 * 30));
        host::removeOldRenders();
        CHECK(fs::exists(saved) && !host::isRender(step["file"].str()) && fs::is_empty(disk.folder / "renders"));
        CHECK(!s.w.offers("Put back") && s.result()["can_put_back"].isNull() && step["clipping"].isNull());
    }
    for (const auto& [level, clipped] : { std::pair{ 1.0, true }, std::pair{ 0.995, true }, std::pair{ 0.99, false } }) {
        SongWorld s;                    // a peak that reads 0.0 dB is said, in the words of cunductor_listen
        s.cubase.folder = Disk::text(disk.folder);
        patient(s);
        s.cubase.renderLevel = level;
        s.run("[{'kind':'audio.render','from_bar':1,'to_bar':1}]");
        CHECK(s.step(0)["clipping"].str() == (clipped ? "It clips: the peak is at 0 dB." : ""));
    }
    {
        SongWorld s;                    // nothing to hear, and to the client's own file
        s.cubase.folder.clear();
        patient(s);
        s.cubase.renderLevel = 0;
        const std::string file = Disk::text(disk.folder / "mine.wav");
        s.run("[{'kind':'audio.render','from_bar':1,'to_bar':1,'file':'" + Disk::json(file) + "'}]");
        CHECK(s.step(0)["silent"].boolOr(false) && s.step(0)["peak_db"].dump() == "[null,null]" && s.step(0)["file"].str() == file);
        CHECK(s.step(0)["kept"].str().find("older than a week") == std::string::npos);
        // Never over a file.
        CHECK(s.refused("[{'kind':'audio.render','from_bar':1,'to_bar':1,'file':'" + Disk::json(file) + "'}]").starts_with("bad_file"));
        CHECK(s.refused("[{'kind':'audio.render','from_bar':1,'to_bar':1,'file':'mine2.wav'}]").starts_with("bad_file"));
        CHECK(s.refused("[{'kind':'audio.render','from_bar':1,'to_bar':1,'file':'" + Disk::json(file) + ".mp3'}]").starts_with("bad_file"));
        CHECK(s.refused("[{'kind':'audio.render','from_bar':2,'to_bar':1}]").starts_with("bad_step"));
        CHECK(s.refused("[{'kind':'audio.render','from_bar':1,'to_bar':101}]").starts_with("out_of_range"));
    }
    {
        SongWorld s;                    // chosen tracks, one of them made by the task; a MIDI track has nothing to solo
        s.cubase.folder = Disk::text(disk.folder);
        patient(s);
        s.cubase.addTrack(host::FakeCubase::kAudio, "Vox");
        s.cubase.addTrack(host::FakeCubase::kMidi, "Keys");
        CHECK(s.refused("[{'kind':'audio.render','from_bar':1,'to_bar':2,'tracks':['" + s.track("Keys") + "']}]").starts_with("wrong_kind"));
        s.run("[" + disk.import(",'as':'$t'") + ",{'kind':'audio.render','from_bar':1,'to_bar':2,'tracks':['" + s.track("Vox") + "','$t']}]");
        CHECK(s.w.shown.steps[1].title == "Render bars 1 to 2, Vox, tone (new), about 4 s" || s.w.shown.steps[1].title == "Render bars 1 to 2, Vox, tone, about 4 s");
        CHECK(s.cubase.renders.size() == 1 && s.cubase.renders[0].tracks.size() == 2);
        // Only the import is put back; what was rendered stays a file, and does not count as something left.
        s.putBack();
        CHECK(s.cubase.tracks.size() == 2 && s.result()["state"].str() == "put_back" && s.stepState(1) == "done");
    }
    {
        SongWorld s;                    // silent, and why: the output, or the group of the track
        s.cubase.folder = Disk::text(disk.folder);
        patient(s);
        const uint64_t vox = s.cubase.addTrack(host::FakeCubase::kAudio, "Vox"), drums = s.cubase.addTrack(host::FakeCubase::kGroup, "Drums");
        const std::string whole = "[{'kind':'audio.render','from_bar':1,'to_bar':1}]", one = "[{'kind':'audio.render','from_bar':1,'to_bar':1,'tracks':['" + s.track("Vox") + "']}]";
        s.cubase.renderLevel = 0;
        s.run(whole);
        CHECK(s.step(0)["silent"].boolOr(false) && s.step(0)["silent_because"].isNull());
        s.cubase.channel(1).mute = true;                                                // Stereo Out
        for (const std::string& task : { whole, one }) {
            s.run(task);
            CHECK(s.step(0)["silent_because"].str() == "the output \"Stereo Out\" is muted in Cubase, so nothing can be heard");
        }
        s.cubase.renderLevel = 0.5;                                                     // automation took the mute off
        s.run(whole);
        CHECK(!s.step(0)["silent"].boolOr(true) && s.step(0)["silent_because"].isNull());
        s.cubase.channel(1).mute = false;
        for (const host::Destination& d : host::destinations(s.cubase.track(vox)->channel, -1))
            if (d.channel == s.cubase.track(drums)->channel) CHECK(host::writeOutput(s.cubase.track(vox)->channel, d).how == host::ChainWritten::How::Done);
        for (int i = 0; i < 5; ++i) s.cubase.turn();
        s.cubase.channel(s.cubase.track(drums)->channel).mute = true;
        s.cubase.renderRefused = -10;       // CU_SONG_MUTED: the core sees only the track, for Cubase mutes Vox along
        s.run(one);
        CHECK(s.step(0)["state"].str() == "refused" && s.step(0)["why"].str() == "The group \"Drums\" is muted.");
        s.cubase.renderRefused = -11;       // CU_SONG_FILE
        s.run(one);
        CHECK(s.step(0)["why"].str().find("Drums") == std::string::npos);
    }
    {
        SongWorld s;                    // Cubase plays more than the chosen track: the answer names it
        s.cubase.folder = Disk::text(disk.folder);
        patient(s);
        s.cubase.addTrack(host::FakeCubase::kAudio, "Vox");
        s.run("[{'kind':'audio.render','from_bar':1,'to_bar':1,'tracks':['" + s.track("Vox") + "']}]");
        CHECK(s.step(0)["also_heard"].isNull());
        s.cubase.alsoHeard = { s.cubase.addTrack(host::FakeCubase::kAudio, "Bass"), s.cubase.addTrack(host::FakeCubase::kAudio, "Lead") };
        s.run("[{'kind':'audio.render','from_bar':1,'to_bar':1,'tracks':['" + s.track("Vox") + "']}]");
        CHECK(s.step(0)["also_heard"].str().starts_with("Bass, Lead: "));
    }
    {
        SongWorld s;                    // what comes after a render is not written before it
        s.cubase.folder = Disk::text(disk.folder);
        patient(s);
        const uint64_t vox = s.cubase.addTrack(host::FakeCubase::kAudio, "Vox");
        s.cubase.addTrack(host::FakeCubase::kAudio, "Bass");
        s.cubase.jobTurns = 3;
        s.run("[{'kind':'track.rename','track':'" + s.track("Vox") + "','name':'Lead'},{'kind':'audio.render','from_bar':1,'to_bar':1},{'kind':'track.rename','track':'" + s.track("Bass") +
              "','name':'Sub'}]");
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.track(vox)->name == "Lead" && s.cubase.rows.size() == 2);
        s.putBack();
        CHECK(s.cubase.track("Vox") && s.cubase.track("Bass") && s.result()["state"].str() == "put_back");
    }
    {
        SongWorld s;                    // a render is not counted as something that was put back
        s.cubase.folder = Disk::text(disk.folder);
        patient(s);
        s.run("[{'kind':'audio.render','from_bar':1,'to_bar':1},{'kind':'tempo.set','bpm':174}]");
        s.cubase.bpm = 90;
        s.his();
        s.putBack();
        CHECK(s.result()["state"].str() == "not_put_back");
    }
    {
        SongWorld s;                    // cancelled in Cubase
        s.cubase.folder = Disk::text(disk.folder);
        patient(s);
        s.cubase.jobFails = -12;
        s.run("[{'kind':'audio.render','from_bar':1,'to_bar':1}]");
        CHECK(s.w.heading() == "Nothing changed" && s.result()["state"].str() == "stopped" && s.step(0)["why"].str().starts_with("There is no file") && s.step(0)["file"].isNull());
    }
    {
        SongWorld s;                    // while a range of ours plays: Cubase stops it for the render, and he gets back what he had
        s.cubase.folder = Disk::text(disk.folder);
        patient(s);
        int64_t now = 1000;
        usePlayback({ [](int) {}, [&] { return now; } });
        Play what;
        what.from = 32;
        what.to = 40;
        what.cycle = true;
        s.cubase.cursor = 5;
        playback().play(what);
        for (int i = 0; i < 20; ++i) now += 30, playback().tick();
        CHECK(s.cubase.playing && s.cubase.cycle);
        s.w.turn = [&] {
            s.cubase.turn();
            now += 50;
            playback().tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        };
        s.run("[{'kind':'audio.render','from_bar':1,'to_bar':1}]");
        for (int i = 0; i < 20; ++i) now += 30, playback().tick();      // the timer goes on
        CHECK(s.w.windowState() == TaskState::Done && !s.cubase.cycle && s.cubase.cursor == 5 && s.cubase.renders.size() == 1);
        dropPlayback();
    }
}

void oldRenders()
{
    Disk disk;
    const fs::path in = disk.folder / "renders";
    const auto make = [&](const char* name, int days) {
        std::ofstream(in / name) << "x";
        fs::last_write_time(in / name, fs::file_time_type::clock::now() - std::chrono::hours(24 * days));
    };
    make("render-old.wav", 8);
    make("render-new.wav", 6);
    make("mine.wav", 30);
    make("render-old.txt", 30);
    for (const int days : { 8, 6 }) {           // of a listening: a folder with a file for each track
        const fs::path folder = in / ("render-folder-" + std::to_string(days));
        fs::create_directory(folder);
        std::ofstream(folder / "Vox.wav") << "x";
        fs::last_write_time(folder, fs::file_time_type::clock::now() - std::chrono::hours(24 * days));
    }
    host::removeOldRenders();
    CHECK(!fs::exists(in / "render-folder-8") && fs::exists(in / "render-folder-6" / "Vox.wav"));
    CHECK(!fs::exists(in / "render-old.wav") && fs::exists(in / "render-new.wav") && fs::exists(in / "mine.wav") && fs::exists(in / "render-old.txt"));
}

} // namespace

void songStepTests()
{
    tempoAndSignature();
    importedTempo();
    import();
    importedOnto();
    importedEvent();
    render();
    exportStems();
    oldRenders();
}
