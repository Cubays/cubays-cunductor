// sampler.set and tracks of the type "sampler", and what the reading requests say about them.
#include <cmath>

#include "../src/list.h"
#include "../src/steps/sampler_values.h"
#include "chain_world.h"
#include "cunductor/audio_event.h"
#include "cunductor/render_folder.h"
#include "cunductor/sampler.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;
using S = host::SamplerControl;

struct SamplerWorld : ChainWorld {
    std::string clap = wav("clap.wav", 2), bell = wav("bell 音.wav", 4);
    uint64_t drums = cubase.addTrack(C::kSampler, "Drums");

    SamplerWorld() { was(drums).file = clap; }

    // Mono, 8 bits, 8000 Hz.
    std::string wav(const std::string& name, int seconds)
    {
        const uint32_t n = 8000 * (uint32_t)seconds;
        std::string b = "RIFF";
        const auto number = [&](uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) b += (char)(v >> 8 * i); };
        number(36 + n, 4), b += "WAVEfmt ", number(16, 4), number(1, 2), number(1, 2), number(8000, 4), number(8000, 4), number(1, 2), number(8, 2), b += "data", number(n, 4);
        b.append(n, '\x60');
        const std::filesystem::path p = folder / std::filesystem::path((const char8_t*)name.c_str());
        std::filesystem::create_directories(folder);
        std::ofstream(p, std::ios::binary) << b;
        const std::u8string s = p.u8string();
        return { s.begin(), s.end() };
    }
    static std::string quoted(std::string path)
    {
        for (size_t i = 0; (i = path.find('\\', i)) != path.npos; i += 2) path.insert(i, 1, '\\');
        return "'" + path + "'";
    }
    C::Sampler& was(uint64_t t) { return *cubase.track(t)->sampler; }
    std::string on(const std::string& name, const std::string& rest) { return kindStep("sampler.set", "'track':'" + (name[0] == '$' ? name : track(name)) + "'," + rest); }
    double value(uint64_t t, S c) { return host::samplerValue(t, c).value_or(NAN); }
    bool is(uint64_t t, S c, double v) { return std::fabs(value(t, c) - v) < 1e-3; }
    Json read(const std::string& name)
    {
        Request r;
        r.args.set("track", track(name));
        return channel(r)()->result;
    }
};
const std::string kNew = "{'kind':'track.create','type':'sampler','name':'Clap','as':'$c'}";

void valueTexts()
{
    const auto to = [](const char* name, const char* text, double seconds = 2) { return samplerMeant(*samplerNamed(name), text, seconds); };
    const auto gives = [&](const char* name, const char* text, double v) { const auto m = to(name, text); return m.value && std::fabs(*m.value - v) < 1e-6; };
    CHECK(gives("Release", "200 ms", 200) && gives("release", "0.2 s", 200) && gives("Attack", "1.5 s", 1500) && gives("Sustain", "80 %", 80) && gives("Sustain", "80", 80));
    CHECK(gives("Cutoff", "8 kHz", 8000) && gives("Filter Cutoff", "440 Hz", 440) && gives("cutoff", "440", 440) && gives("Volume", "-6 dB", -6) && gives("Level", "-oo", -96));
    CHECK(gives("Root Key", "C3", 60) && gives("root key", "f#2", 54) && gives("Root Key", "Eb3", 63) && gives("Root Key", "60", 60) && gives("Key Low", "C-2", 0) && gives("Key High", "G8", 127));
    CHECK(gives("Pan", "L40", -40) && gives("Pan", "R 40", 40) && gives("Pan", "C", 0) && gives("Pan", "-25", -25) && gives("Pan", "30 R", 30));
    CHECK(gives("Trigger Mode", "one-shot", 2) && gives("Loop Mode", "Until Release", 4) && gives("Filter Shape", "hp6+lp18", 6) && gives("Mono", "on", 1));
    CHECK(gives("Sample Start", "25 %", 25) && gives("Sample Start", "0.5 s", 25) && gives("Sample End", "1500 ms", 75) && gives("Coarse", "-12 semitones", -12) && gives("Polyphony", "8", 8));
    // Without a unit a time or a place says nothing, and neither does what Cubase cannot do.
    CHECK(!to("Release", "200").value && !to("Sample Start", "50").value && !to("Release", "31 s").value && !to("Cutoff", "5 Hz").value && !to("Octave", "1.5").value && !to("Root Key", "H3").value && !to("Root Key", "G#8").value);
    CHECK(!to("Sample Start", "0.5 s", 0).value && !to("Volume", "loud").value && !to("Pan", "L-4").value && !to("Release", "nan ms").value && !to("Mono", "2").value && !to("Root Key", "").value);
    const SamplerMeant mode = to("Trigger Mode", "Loop");
    CHECK(to("Release", "200").why == "\"Release\" goes from \"0 ms\" to \"30 s\", not \"200\". Say the unit too, \"ms\" or \"s\"." && mode.choices.items().size() == 4);
    CHECK(!samplerNamed("") && !samplerNamed("Warp"));
    // What it reads is what it takes.
    for (const SamplerName& n : samplerNames())
        for (const double v : { n.min, n.usual, n.max }) {
            const std::string text = samplerText(n, v).en();
            const SamplerMeant back = samplerMeant(n, text, 2);
            CHECK(back.value && sameSampler(n, v, *back.value));
            if (!back.value && !marksOnly) printf("  %s \"%s\"\n", n.name, text.c_str());
        }
}

// "take this clap, make a sampler track of it, play it on 2 and 4"
void newTrack()
{
    SamplerWorld s;
    s.run("[" + kNew + "," + s.on("$c", "'file':" + s.quoted(s.clap) + ",'values':[['Trigger Mode','One-Shot'],['Release','200 ms'],['Cutoff','8 kHz']]") +
          ",{'kind':'part.create','track':'$c','bar':1,'bars':1,'notes':[[2,0.25,'C3',100],[4,0.25,'C3',100]]}]");
    const auto* t = s.cubase.track("Clap");
    CHECK(s.w.windowState() == TaskState::Done && t && t->sampler && t->sampler->file == s.clap && s.cubase.rows.size() == 1);
    CHECK(t && s.is(t->handle, S::TriggerMode, 2) && s.is(t->handle, S::Release, 200) && s.is(t->handle, S::Cutoff, 8000) && s.is(t->handle, S::Filter, 1) && s.is(t->handle, S::Decay, 250));
    CHECK(s.w.shown.steps[0].title == "Sampler Track Clap" && s.w.shown.steps[1].title == "Load sample clap.wav on Clap (new)" && s.step(2)["now"].str() == "Trigger Mode One-Shot, Release 200 ms, Cutoff 8000 Hz, Filter On");
    s.putBack();
    CHECK(!s.cubase.track("Clap") && s.w.windowState() == TaskState::PutBack);

    // On its own, step by step, once something of his came after it.
    s.run("[" + kNew + "," + s.on("$c", "'file':" + s.quoted(s.clap) + ",'values':[['Release','200 ms']]") + "]");
    s.his();
    s.putBack();
    CHECK(!s.cubase.track("Clap") && s.w.windowState() == TaskState::PutBack);

    // What he has set on it since makes it his.
    s.run("[" + kNew + "," + s.on("$c", "'file':" + s.quoted(s.clap)) + "]");
    s.was(s.cubase.track("Clap")->handle).values[(int)S::Volume] = -6;
    s.his();
    s.putBack();
    CHECK(s.cubase.track("Clap") && s.was(s.cubase.track("Clap")->handle).file == s.clap && s.stepState(0) == "kept" && s.stepState(1) == "changed_since");
}

// A legacy render or a listening used as a sample must survive cache cleanup.
void aRenderIsCopied()
{
    SamplerWorld s;
    const std::filesystem::path song = s.folder / "song";
    std::filesystem::create_directories(s.folder / "renders");
    std::filesystem::create_directories(song);
    host::useRenderFolder((s.folder / "renders").string());
    const std::string render = s.wav("renders/render-1.wav", 1);
    s.cubase.folder = "";
    CHECK(s.refused("[" + s.on("Drums", "'file':" + s.quoted(render)) + "]").starts_with("bad_file: Cunductor deletes cached renders"));
    const auto blocked = s.folder / "blocked";
    std::filesystem::create_directory(blocked);
    std::ofstream(blocked / "Audio") << "occupied";
    s.cubase.folder = blocked.string();
    s.run("[" + s.on("Drums", "'file':" + s.quoted(render)) + "]");
    CHECK(s.was(s.drums).file == s.clap && !s.step(0).has("copied"));
    s.w.finish();
    s.cubase.folder = song.string();
    s.run("[" + s.on("Drums", "'file':" + s.quoted(render)) + "]");
    const std::string copy = (song / "Audio" / "render-1.wav").string();
    CHECK(s.w.windowState() == TaskState::Done && s.was(s.drums).file == copy && std::filesystem::exists(copy) && std::filesystem::exists(render) && s.step(0)["copied"].str().starts_with("The file is copied"));
    CHECK(s.step(0)["file"].str() == copy);
    s.his();
    s.putBack();
    CHECK(s.was(s.drums).file == s.clap);
    s.run("[" + s.on("Drums", "'file':" + s.quoted(render)) + "]");         // the copy is there already
    CHECK(s.was(s.drums).file == copy);
    s.w.finish();
    s.was(s.drums).values[(int)S::Coarse] = 3;
    CHECK(s.refused("[" + s.on("Drums", "'file':" + s.quoted(render)) + "]").starts_with("no_change:"));
    CHECK(s.is(s.drums, S::Coarse, 3));
    std::fstream(render, std::ios::binary | std::ios::in | std::ios::out).seekp(-1, std::ios::end).put('x'); // same size, different data
    s.run("[" + s.on("Drums", "'file':" + s.quoted(render)) + "]");
    CHECK(s.was(s.drums).file == (song / "Audio" / "render-1 (2).wav").string());
    s.w.finish();
    s.run("[" + s.on("Drums", "'file':" + s.quoted(s.bell)) + "]");
    CHECK(s.was(s.drums).file == s.bell && !s.step(0).has("copied"));       // any other file stays where it is
    s.w.finish();
    std::filesystem::create_directory(s.folder / "renders" / "render-2");
    const auto stem = s.wav("renders/render-2/stem.wav", 1);
    s.run("[" + s.on("Drums", "'file':" + s.quoted(stem)) + "]");
    CHECK(s.was(s.drums).file == (song / "Audio" / "stem.wav").string());
    CHECK(std::ifstream(copy, std::ios::binary).seekg(-1, std::ios::end).get() == 0x60);
    host::useRenderFolder("");
}

void anotherSound()
{
    SamplerWorld s;
    C::Sampler& his = s.was(s.drums);
    his.values[(int)S::Coarse] = 3;
    his.bends = 5;
    his.release = 1.5;
    s.run("[" + s.on("Drums", "'file':" + s.quoted(s.bell)) + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.was(s.drums).file == s.bell && s.is(s.drums, S::Coarse, 0) && s.step(0)["now"].str() == "bell 音.wav");
    CHECK(s.w.shown.steps[0].summary == "clap.wav to bell 音.wav");
    s.his();
    s.putBack();
    CHECK(s.was(s.drums).file == s.clap && s.is(s.drums, S::Coarse, 3) && s.was(s.drums).bends == 5 && s.is(s.drums, S::Release, 1500));

    // The plug-in writes the path in its own way.
    std::string slashes = s.bell;
    std::replace(slashes.begin(), slashes.end(), '\\', '/');
    s.run("[" + s.on("Drums", "'file':'" + slashes + "'") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.was(s.drums).file == s.bell && s.step(0)["now"].str() == "bell 音.wav");
    CHECK(s.refused("[" + s.on("Drums", "'file':'" + slashes + "'") + "]").starts_with("no_change: "));
    s.his();
    s.putBack();
    CHECK(s.was(s.drums).file == s.clap && s.is(s.drums, S::Coarse, 3));

    // He has put on another one, or moved a knob of the new one: it stays, unless he agrees.
    for (const bool sound : { true, false }) {
        SamplerWorld s;
        s.was(s.drums).values[(int)S::Coarse] = 3;
        s.run("[" + s.on("Drums", "'file':" + s.quoted(s.bell)) + "]");
        if (sound) s.was(s.drums) = { "D:\\his.wav" };
        else s.was(s.drums).values[(int)S::Volume] = -9;
        s.his();
        s.putBack();
        CHECK(s.stepState(0) == "changed_since" && s.was(s.drums).file == (sound ? "D:\\his.wav" : s.bell));
        s.w.desk->goBack(kStudio, "r1", { true, {} });
        for (int i = 0; i < 100 && s.was(s.drums).file != s.clap; ++i) s.w.run(), s.later();
        CHECK(s.was(s.drums).file == s.clap && s.is(s.drums, S::Coarse, 3));
    }
}

// What he has moved since stays, the rest goes back.
void someValues()
{
    SamplerWorld s;
    s.was(s.drums).drawn = true;
    s.was(s.drums).bends = 2;
    s.run("[" + s.on("Drums", "'values':[['Release','200 ms'],['Attack','10 ms'],['Pan','L20'],['Coarse','2']]") + "]");      // the release is so already
    CHECK(s.w.windowState() == TaskState::Done && s.is(s.drums, S::Attack, 10) && s.is(s.drums, S::Pan, -20) && s.is(s.drums, S::Coarse, 2) && !s.was(s.drums).drawn);
    CHECK(s.w.shown.steps[0].title == "Sampler Control on Drums");
    CHECK(s.w.shown.steps[0].summary == "Attack 0 ms, Pan C, Coarse 0 to Attack 10 ms, Pan L20, Coarse 2");
    s.his();
    s.putBack();
    CHECK(s.is(s.drums, S::Attack, 0) && s.is(s.drums, S::Pan, 0) && s.was(s.drums).drawn && s.was(s.drums).bends == 2);

    s.run("[" + s.on("Drums", "'values':[['Pan','L20'],['Coarse','2']]") + "]");
    s.was(s.drums).values[(int)S::Pan] = 55;
    s.his();
    s.putBack();
    CHECK(s.is(s.drums, S::Coarse, 0) && s.is(s.drums, S::Pan, 55));

    s.run("[" + s.on("Drums", "'values':[['Volume','-3 dB']]") + "]");
    s.was(s.drums).values[(int)S::Volume] = -12;
    s.his();
    s.putBack();
    CHECK(s.is(s.drums, S::Volume, -12) && s.stepState(0) == "changed_since");
}

// The piece of a file that an audio event plays.
void fromEvent()
{
    SamplerWorld s;
    const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox"), e = s.cubase.addAudio(vox, 4, 6, "Vox");        // one second at 120 bpm
    C::Audio& a = *s.cubase.audio(e);
    a.file = s.bell, a.clip = 4, a.offset = 1;
    const std::string event = "'event':'" + host::eventId(e) + "'";
    s.run("[" + kNew + "," + s.on("$c", event) + "]");
    const uint64_t t = s.cubase.track("Clap")->handle;
    CHECK(s.w.windowState() == TaskState::Done && s.was(t).file == s.bell && s.is(t, S::Start, 25) && s.is(t, S::End, 50) && !s.step(1).has("not_taken_over"));
    s.cubase.audio(e)->pitch = 2;
    s.run("[" + s.on("Drums", event + ",'values':[['Sample End','100 %']]") + "]");      // what the client says goes before
    CHECK(s.is(s.drums, S::Start, 25) && s.is(s.drums, S::End, 100) && s.step(0).has("not_taken_over"));
    const uint64_t part = s.cubase.addAudioPart(vox, 8, 12, "Chops");
    CHECK(s.refused("[" + s.on("Drums", "'event':'" + host::eventId(part) + "'") + "]").starts_with("wrong_kind: "));
}

void refusals()
{
    SamplerWorld s;
    const auto drums = [&](const std::string& rest) { return s.refused("[" + s.on("Drums", rest) + "]"); };
    CHECK(drums("'file':" + s.quoted(s.clap)).starts_with("no_change: ") && drums("'values':[['Release','200 ms']]").starts_with("no_change: "));
    CHECK(drums("'file':'clap.wav'").starts_with("bad_file: ") && drums("'file':'D:\\\\\\\\none\\\\\\\\x.wav'").starts_with("bad_file: "));
    CHECK(drums("'values':[]").starts_with("bad_step: ") && drums("'values':[['Release',200]]").starts_with("bad_step: ") && drums("'values':[['Pan','C'],['pan','L1']]").starts_with("bad_step: "));
    CHECK(drums("'file':'D:\\\\\\\\x.wav','event':'e-1'").starts_with("bad_step: "));
    CHECK(drums("'values':[['Warp','On']]").starts_with("bad_value: ") && s.refusal["choices"].items().size() == samplerNames().size());
    CHECK(drums("'values':[['Sample Start','60 %'],['Sample End','40 %']]").starts_with("bad_value: ") && drums("'values':[['Key Low','C7']]").starts_with("bad_value: "));
    s.cubase.addTrack(C::kInstrument, "Bass");
    CHECK(s.refused("[" + s.on("Bass", "'values':[['Pan','C']]") + "]").starts_with("wrong_kind: "));
    // A new sound puts the values back, so it comes first, and a track without one has none to set.
    CHECK(s.refused("[" + s.on("Drums", "'values':[['Pan','L1']]") + "," + s.on("Drums", "'file':" + s.quoted(s.bell)) + "]").starts_with("wrong_order: "));
    CHECK(s.refused("[" + s.on("Drums", "'values':[['Pan','L1']]") + "," + s.on("Drums", "'values':[['Pan','L2']]") + "]").starts_with("twice: "));
    CHECK(s.refused("[" + s.on("Drums", "'file':" + s.quoted(s.bell)) + "," + s.on("Drums", "'file':" + s.quoted(s.clap)) + "]").starts_with("twice: "));
    CHECK(s.refused("[" + kNew + "," + s.on("$c", "'values':[['Pan','L1']]") + "]").starts_with("no_sound: "));
    CHECK(s.cubase.rows.empty() && s.was(s.drums).file == s.clap);

    // Changed between the plan and the click: nothing is written.
    CHECK(s.propose("[" + s.on("Drums", "'file':" + s.quoted(s.bell)) + "]")["state"].str() == "running");
    s.was(s.drums).file = "D:\\his.wav";
    s.w.click();
    CHECK(s.w.windowState() == TaskState::Refused && s.was(s.drums).file == "D:\\his.wav");
    s.was(s.drums).file = s.clap;
    s.cubase.notTaken = s.bell;
    CHECK(s.propose("[" + kNew + "," + s.on("$c", "'file':" + s.quoted(s.bell)) + "]")["state"].str() == "running");
    s.w.click();
    CHECK(!s.cubase.track("Clap") && s.cubase.rows.empty() && s.result().dump().find("another try") != std::string::npos);
}

// The audio is paused when the sound is loaded: the whole edit is done again in a later turn, and nobody sees that it was.
void audioPaused()
{
    SamplerWorld s;
    s.cubase.notTaken = s.bell;
    s.cubase.notTakenTimes = 3;
    s.run("[" + s.on("Drums", "'values':[['Pan','L10']]") + "," + kNew + ",{'kind':'part.create','track':'$c','bar':1,'bars':2,'as':'$p'},{'kind':'notes.write','part':'$p','notes':[[60,1,1,1,100],[62,2,1,1,100]]},"
          + s.on("$c", "'file':" + s.quoted(s.bell)) + "," + s.on("$c", "'values':[['Release','40 ms']]") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 1 && s.cubase.notTakenTimes == 0);
    const auto* t = s.cubase.track("Clap");
    CHECK(t && s.was(t->handle).file == s.bell && s.is(t->handle, S::Release, 40) && s.is(s.drums, S::Pan, -10));
    CHECK(host::partsOf(t->handle).size() == 1 && host::notesOf(host::partsOf(t->handle)[0]).size() == 2);
    s.settle();
    CHECK(s.cubase.framedTracks == std::vector<uint64_t>({ s.drums, t->handle }) || s.cubase.framedTracks == std::vector<uint64_t>({ t->handle, s.drums }));
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && !s.cubase.track("Clap") && s.is(s.drums, S::Pan, 0));
}

void underACurve()
{
    SamplerWorld s;
    s.cubase.addInstrument(s.drums, "Sampler Track", 0.5);
    C::Device& d = *s.cubase.device(s.drums);
    d.params = { { 62, "Filter Cutoff", "Hz", 10, 22000, 22000 }, { 81, "Pan", "", -100, 100, 0 } };
    s.cubase.track(s.drums)->curves.push_back({ 6, d.id, 0, 62, { { 0, 0.25 }, { 8, 0.75 } } });
    s.cubase.readOn.insert("plug-in " + std::to_string(d.id));
    CHECK(s.refused("[" + s.on("Drums", "'values':[['Cutoff','1 kHz']]") + "]").starts_with("automation_holds: "));
    s.run("[" + s.on("Drums", "'values':[['Pan','L10']]") + "]");
    CHECK(s.is(s.drums, S::Pan, -10));
    // The same value by its number in the plug-in.
    CHECK(s.refused("[" + s.on("Drums", "'values':[['Pan','L30']]") + "," + kindStep("parameter.set", "'plugin':'" + host::pluginId(d.id) + "','parameter':81,'to_value':0.2") + "]").starts_with("twice: "));
}

void reading()
{
    SamplerWorld s;
    s.was(s.drums).values[(int)S::RootKey] = 48;
    CHECK(samplerShort(s.drums).dump() == "{\"sound\":\"clap.wav\",\"root_key\":\"C2\"}");
    const Json all = s.read("Drums")["sampler"];
    CHECK(all["file"].str() == s.clap && all["values"].items().size() == samplerNames().size() && all["values"].items()[0].dump() == "[\"Root Key\",\"C2\"]" && all["seconds"].numberOr(0) == 2 && !all.has("missing"));
    s.was(s.drums).missing = true;
    CHECK(samplerShort(s.drums)["missing"].boolOr(false) && s.read("Drums")["sampler"]["missing"].boolOr(false));
    s.cubase.addTrack(C::kSampler, "Empty");
    CHECK(samplerShort(s.cubase.track("Empty")->handle).dump() == "{\"sound\":null}");
    CHECK(samplerShort(s.cubase.addTrack(C::kAudio, "Vox")).isNull());
}

} // namespace

void samplerStepTests()
{
    valueTexts();
    newTrack();
    aRenderIsCopied();
    anotherSound();
    someValues();
    fromEvent();
    refusals();
    audioPaused();
    underACurve();
    reading();
}
