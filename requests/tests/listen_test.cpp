// "listen": bars as a file for cunductor-mcp.exe, without a task and in every mode.
#include <cmath>
#include <filesystem>

#include "cunductor/audio_file.h"
#include "cunductor/render_folder.h"
#include "cunductor/requests.h"
#include "cunductor/routing.h"
#include "cunductor/song_part.h"
#include "listening.h"
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

struct Ear {
    std::filesystem::path folder = std::filesystem::temp_directory_path() / "cunductor-listen-test";
    SongWorld s;

    Ear()
    {
        std::filesystem::create_directories(folder);
        host::useRenderFolder(folder.string());
        s.cubase.jobTurns = 3;
    }
    ~Ear()
    {
        dropListenings();
        host::useRenderFolder("");
        std::error_code ec;
        std::filesystem::remove_all(folder, ec);
    }
    Json ask(std::string args)
    {
        std::replace(args.begin(), args.end(), '\'', '"');
        Request r;
        r.op = "listen";
        r.args = Json::parse(args).value_or(Json());
        const std::optional<Reply> reply = answer(r)();
        return !reply ? Json() : reply->ok ? reply->result : Json::object().set("code", reply->code);
    }
    Json untilDone(const std::string& args)
    {
        Json r = ask(args);
        const std::string id = r["listening"].str();
        CHECK(r["did"].str() == "rendering" && !r["over"].boolOr(true) && listeningRuns());
        for (int i = 0; i < 10 && !r["over"].boolOr(true); ++i) {
            s.cubase.turn();
            r = ask("{'listening':'" + id + "'}");
        }
        CHECK(!listeningRuns());
        return r;
    }
};

} // namespace

void listenTests()
{
    {
        Ear e;                          // the mix, with the time of each bar: 120 BPM, bar 10 in 3/4
        e.s.cubase.signatures[10] = { 3, 4 };
        e.s.cubase.signatures[11] = { 4, 4 };
        e.s.cubase.playing = true;
        const size_t rows = e.s.cubase.rows.size();
        const Json r = e.untilDone("{'from_bar':9,'to_bar':10}");
        CHECK(r["did"].str() == "rendered" && r["files"].items().size() == 1 && r["files"].items()[0]["name"].str() == "Stereo Out" && r["files"].items()[0]["track"].isNull() && r["bars"].dump() == "[[9,0,4],[10,2,3],[11,3.5]]" && r["seconds"].numberOr(0) == 3.5 && r["stopped_playing"].boolOr(false));
        const std::string file = r["files"].items()[0]["file"].str();
        CHECK(std::filesystem::exists(pathOf(file)) && readSound(file)->channels == 2 && file.starts_with(e.folder.string()));
        const auto& made = e.s.cubase.exports;
        CHECK(made.size() == 1 && made[0].channels == std::vector<uint64_t>{ 1 } && made[0].start == 32 && made[0].end == 39 && made[0].effects == 0 && made[0].bits == 24 && made[0].tail == 0);
        CHECK(e.s.cubase.rows.size() == rows && e.ask("{'listening':'h999'}")["did"].str() == "forgotten");
        const std::string id = r["listen_id"].str();
        CHECK(id.starts_with("listen-") && listeningFile(id) == file && e.ask("{'resolve':'" + id + "'}")["file"].str() == file);
        const std::string keep = "[{'kind':'audio.keep','listen_id':'" + id + "'}]";
        CHECK(e.s.refused("[{'kind':'audio.keep','listen_id':'../tone.wav'}]").starts_with("bad_listening"));
        e.s.cubase.folder.clear();
        CHECK(e.s.refused(keep).starts_with("bad_folder"));
        const auto project = e.folder.parent_path() / "cunductor-keep-test";
        std::filesystem::create_directories(project);
        e.s.cubase.folder = project.string();
        e.s.cubase.playing = false;
        e.s.run(keep);
        const std::string saved = e.s.step(0)["file"].str();
        CHECK(e.s.w.windowState() == TaskState::Done && !saved.empty() && pathOf(saved).parent_path() == project / "Audio" / "Cunductor");
        CHECK(!saved.empty() && readSound(saved) && readSound(saved)->samples == readSound(file)->samples && made.size() == 1);
        e.s.w.finish();
        e.s.run(keep);
        CHECK(e.s.step(0)["file"].str() == saved && made.size() == 1 && !e.s.w.offers("Put back"));
        e.s.w.finish();
        std::filesystem::remove(pathOf(file));
        CHECK(e.s.refused(keep).starts_with("bad_listening") && std::filesystem::exists(pathOf(saved)));
        dropListenings();
        CHECK(listeningFile(id).empty());
        std::error_code ec;
        if (!saved.empty() && pathOf(saved).parent_path() == project / "Audio" / "Cunductor") std::filesystem::remove(pathOf(saved), ec);
        std::filesystem::remove(project / "Audio" / "Cunductor", ec);
        std::filesystem::remove(project / "Audio", ec);
        std::filesystem::remove(project, ec);
        CHECK(e.untilDone("{'from_bar':9}")["bars"].dump() == "[[9,0,4],[10,2]]");
    }
    {
        Ear e;                          // chosen tracks
        e.s.cubase.addTrack(host::FakeCubase::kAudio, "Vox");
        e.s.cubase.addTrack(host::FakeCubase::kMidi, "Keys");
        e.s.cubase.addTrack(host::FakeCubase::kAudio, "Pad");
        e.s.cubase.turn();
        const std::string vox = e.s.track("Vox"), pad = e.s.track("Pad");
        const Json r = e.untilDone("{'from_bar':1,'tracks':['" + pad + "','" + vox + "','" + pad + "']}");      // a file for each, in one go
        const std::vector<Json>& files = r["files"].items();
        CHECK(e.s.cubase.exports.size() == 1 && (e.s.cubase.exports[0].channels == std::vector<uint64_t>{ e.s.cubase.track("Pad")->channel, e.s.cubase.track("Vox")->channel }) && r["stopped_playing"].isNull());
        CHECK(files.size() == 2 && files[0]["listen_id"].str() != files[1]["listen_id"].str() && listeningFile(files[1]["listen_id"].str()) == files[1]["file"].str());
        CHECK(!r["sum_file"].str().empty() && listeningFile(r["listen_id"].str()) == r["sum_file"].str());
        CHECK(files.size() == 2 && files[0]["track"].str() == pad && files[0]["name"].str() == "Pad" && files[1]["track"].str() == vox && files[1]["file"].str().ends_with("Vox.wav") && files[0]["silent_because"].isNull());
        CHECK(e.untilDone("{'from_bar':1,'in_the_mix':true,'tracks':['" + vox + "']}")["did"].str() == "rendered" && e.s.cubase.exports[1].effects == 3);
        CHECK(e.ask("{'from_bar':1,'tracks':['" + e.s.track("Keys") + "']}")["did"].str() == "no_sound" && e.ask("{'from_bar':1,'tracks':['t-nothing']}")["code"].str() == code::unknownId);
        for (int i = 0; i < 5; ++i) e.s.cubase.turn();
        e.s.cubase.channel(e.s.cubase.track("Vox")->channel).mute = true;
        const Json muted = e.untilDone("{'from_bar':1,'tracks':['" + vox + "','" + pad + "']}");
        CHECK(muted["files"].items()[0]["silent_because"].str() == "it is muted" && muted["files"].items()[1]["silent_because"].isNull() && e.s.cubase.exports.size() == 3);
        e.s.cubase.addTrack(host::FakeCubase::kGroup, "Drums");
        e.s.cubase.turn();
        const uint64_t drums = e.s.cubase.track("Drums")->channel;
        for (const host::Destination& d : host::destinations(e.s.cubase.track("Pad")->channel, -1))
            if (d.channel == drums) CHECK(host::writeOutput(e.s.cubase.track("Pad")->channel, d).how == host::ChainWritten::How::Done);
        for (int i = 0; i < 5; ++i) e.s.cubase.turn();
        e.s.cubase.channel(drums).mute = true;                                          // counts only through the mix
        CHECK(e.untilDone("{'from_bar':1,'tracks':['" + pad + "']}")["files"].items()[0]["silent_because"].isNull());
        const Json through = e.untilDone("{'from_bar':1,'in_the_mix':true,'tracks':['" + pad + "']}");
        CHECK(through["files"].items()[0]["silent_because"].str() == "the group \"Drums\" is muted");
        e.s.cubase.channel(e.s.cubase.track("Pad")->channel).mute = true;               // as Cubase does with those of a group
        CHECK(e.untilDone("{'from_bar':1,'tracks':['" + pad + "']}")["files"].items()[0]["silent_because"].str() == "the group \"Drums\" is muted");
        e.s.cubase.exports.resize(3);
        e.s.cubase.channel(1).mute = true;                                              // Stereo Out
        for (const std::string& tracks : { ",'tracks':['" + vox + "']", std::string() }) {      // not the track is blamed
            const Json out = e.ask("{'from_bar':1" + tracks + "}");
            CHECK(out["did"].str() == "failed" && out["why"].str() == "the output \"Stereo Out\" is muted in Cubase, so nothing can be heard" && e.s.cubase.exports.size() == 3);
        }
    }
    {
        Ear e;                          // the notes that are heard, for the helper to compare: 120 BPM, bar 2 from quarter note 4 on
        const uint64_t bass = e.s.cubase.addTrack(host::FakeCubase::kInstrument, "Bass"), vox = e.s.cubase.addTrack(host::FakeCubase::kAudio, "Vox");
        const uint64_t line = e.s.cubase.addPart(bass, 0, 7, "Line"), off = e.s.cubase.addPart(bass, 4, 8, "Off");
        const auto note = [&](uint64_t part, double start, double length, int pitch) {
            e.s.cubase.addNote(part, { start, length, pitch, 100, 0 });
        };
        note(line, 0, 1, 36);
        note(line, 3, 2, 38);           // reaches into bar 2
        note(line, 6, 4, 43);           // ends with its part
        note(line, 5, 0.5, 41);
        note(line, 7.5, 0.5, 45);       // outside
        note(off, 4, 1, 72);
        e.s.cubase.part(off)->muted = true;
        e.s.cubase.turn();
        const std::string both = ",'tracks':['" + e.s.track("Bass") + "','" + e.s.track("Vox") + "']}";
        const Json r = e.untilDone("{'from_bar':2" + both);
        CHECK(r["files"].items()[0]["notes"].dump() == "[[-0.5,0.5,38],[0.5,0.75,41],[1,1.5,43]]" && !r["files"].items()[1].has("notes") && vox);
        CHECK(!e.untilDone("{'from_bar':5" + both)["files"].items()[0].has("notes"));
    }
    {
        Ear e;                          // a task sent meanwhile waits for the end of the render
        e.s.cubase.jobTurns = 40;
        const std::string id = e.ask("{'from_bar':1}")["listening"].str();
        bool early = false;
        e.s.w.turn = [&] {
            early |= listeningRuns() && e.s.cubase.bpm != 120;
            e.s.cubase.turn();
            e.s.w.going = notNow();
        };
        e.s.propose("[{'kind':'tempo.set','bpm':90}]");
        e.s.w.going = notNow();
        for (int i = 0; i < 20; ++i) e.s.w.step();
        CHECK(listeningRuns() && e.s.cubase.bpm == 120 && e.s.result()["waiting_for"].str() == "Cubase is rendering what the AI listens to");
        e.s.w.run();
        CHECK(!listeningRuns() && !early && e.s.cubase.bpm == 90 && e.s.result()["state"].str() == "done" && e.ask("{'listening':'" + id + "'}")["did"].str() == "rendered");
    }
    {
        Ear e;                          // not now, not at all, and gone wrong
        CHECK(e.ask("{'from_bar':200}")["why"].str() == "the project goes from bar 1 to bar 100" && e.ask("{'from_bar':5,'to_bar':4}")["did"].str() == "bad_range" && e.ask("{}")["did"].str() == "bad_range");
        e.s.cubase.recording = true;
        CHECK(e.ask("{'from_bar':1}")["did"].str() == "recording");
        e.s.cubase.recording = false;
        CHECK(e.ask("{'from_bar':1}")["did"].str() == "rendering" && e.ask("{'from_bar':2}")["did"].str() == "busy");
        for (int i = 0; i < 5; ++i) e.s.cubase.turn();
        e.s.cubase.jobFails = -13;
        e.s.cubase.exportWhy = "Disk full.";
        const Json r = e.untilDone("{'from_bar':1}");
        CHECK(r["did"].str() == "failed" && r["why"].str() == "Cubase did not make the files: Disk full.");
        e.s.cubase.exportRefused = -15;
        e.s.cubase.exportWhy = "the channel \"Verb \"big\"\" has no audio channels where the export would take its sound";
        CHECK(e.ask("{'from_bar':1}")["why"].str() == "Cubase would hang: \"Verb \"big\"\", or the group it goes to, has no audio channels");
    }
}
