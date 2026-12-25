// audio.process and audio.unprocess: Cubase's Direct Offline Processing.
#include "audio_song.h"
#include "cunductor/requests.h"

using namespace cunductor;
using namespace cunductor::requests;
using namespace cunductor::requests::audio_song;

namespace {

// "Verse" is on Vox from bar 2 to 6, "Clap" from bar 9 to 10.
struct Processed : Song {
    std::string process(const std::string& events, const std::string& what) const { return "{'kind':'audio.process','events':[" + events + "],'processes':[" + what + "]}"; }
    std::string off(const std::string& events, const std::string& rest = "") const { return "{'kind':'audio.unprocess','events':[" + events + "]" + rest + "}"; }
    Json list(size_t event = 0)         // as cunductor_audio tells it
    {
        Request r;
        r.op = "audio";
        r.args = Json::object().set("track", host::trackId(vox));
        const Work work = answer(r);
        for (int i = 0; i < 1000; ++i)
            if (const auto reply = work()) return reply->result["events"].items()[event]["processes"];
        return {};
    }
    const std::vector<Fake::Audio::Process>& on(uint64_t event) { return cubase.audio(event)->processes; }
    using Song::on;
};

void oneRowForAll()
{
    Processed s;
    s.cubase.jobTurns = 3;
    s.run("[" + s.process(s.id(s.verse) + "," + s.id(s.clap), "{'do':'reverse'},{'do':'normalize','db':-1}") + "]");
    s.later();
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 1 && s.cubase.rows[0].title == "Process 2 audio events" && s.on(s.verse).size() == 2 && s.on(s.clap).size() == 2);
    CHECK(s.w.shown.steps[0].title == "Process 2 audio events" && s.w.shown.steps[0].rows[0].newValue->text == "Reverse, Normalize -1 dB");
    CHECK(s.list().dump() == "[{\"do\":\"reverse\"},{\"do\":\"normalize\",\"db\":-1}]" && s.list(1).dump() == s.list().dump());
    s.cubase.undo();
    s.later();
    CHECK(s.w.windowState() == TaskState::PutBack && s.on(s.verse).empty());
    s.cubase.redo();
    s.later();
    CHECK(s.w.windowState() == TaskState::Done);
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.on(s.verse).empty() && s.on(s.clap).empty() && s.cubase.rows.empty());
}

void offAgain()
{
    Processed s;
    s.run("[" + s.process(s.id(s.verse), "{'do':'reverse'},{'do':'gain','db':-6},{'do':'silence'}") + "]");
    s.w.finish();
    s.run("[" + s.off(s.id(s.verse), ",'processes':[2]") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.list().dump() == "[{\"do\":\"reverse\"},{\"do\":\"silence\"}]" && s.cubase.rows.size() == 2);
    CHECK(s.w.shown.steps[0].title == "Remove processing from Verse on Vox" && s.w.shown.steps[0].rows[0].oldValue->text == "Reverse, Gain -6 dB, Silence" && s.w.shown.steps[0].rows[0].newValue->text == "Reverse, Silence");
    s.w.finish();
    s.run("[" + s.off(s.id(s.verse)) + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.on(s.verse).empty() && s.w.shown.steps[0].rows[0].newValue->text == "not processed");
    s.w.finish();
    CHECK(s.says("[" + s.off(s.id(s.verse)) + "]", "no_change", "No process"));
    s.cubase.audio(s.verse)->processes = { { 0, 0, 0, "", "Squasher", {}, 5 }, { 1 } };
    CHECK(s.list().dump() == "[{\"do\":\"other\",\"name\":\"Squasher\",\"plugin\":true,\"off\":true},{\"do\":\"reverse\"}]");
    CHECK(s.says("[" + s.off(s.id(s.verse), ",'processes':[3]") + "]", "out_of_range", "2 process(es)"));
}

// The same clip on two events: only the one named is another then.
void versionOfItsOwn()
{
    Processed s;
    s.run("[{'kind':'audio.copy'," + s.of(s.clap) + ",'bar':12}]");
    s.w.finish();
    s.run("[" + s.process(s.id(s.clap), "{'do':'reverse'}") + "]");
    CHECK(s.result().dump().find("\"new_version\":true") != std::string::npos);
    CHECK(s.list(1).dump() == "[{\"do\":\"reverse\"}]" && s.list(2).isNull());
}

// What an earlier step makes, and what a later one does to it by then.
void amongOthers()
{
    Processed s;
    s.run("[{'kind':'audio.copy'," + s.of(s.clap) + ",'bar':12,'as':'$copy'}," + s.process("'$copy'", "{'do':'time_stretch','factor':2},{'do':'pitch_shift','semitones':-0.5,'algorithm':'MPEX - Mix'}") +
          ",{'kind':'audio.change','event':'$copy','end':[13,3]}]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 3);
    CHECK(s.on("Vox") == "Verse 4-20 o1 | Clap 32-36 | Clap 44-50");
    CHECK(s.w.shown.steps[1].rows[0].newValue->text == "Time Stretch 200%, Pitch Shift -0.5");
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.on("Vox") == "Verse 4-20 o1 | Clap 32-36");
}

void everyKind()
{
    Processed s;
    s.run("[" + s.process(s.id(s.verse), "{'do':'normalize','lufs':-14},{'do':'invert_phase','channel':'left'},{'do':'remove_dc'},{'do':'stereo_flip','flip':'merge'},{'do':'fade_in'},"
                                         "{'do':'fade_out','points':[[0,1],[0.3,0.35],[1,0]],'way':'damped'},{'do':'envelope','points':[[0,1],[1,0.5]]},{'do':'resample','hz':22050}") + "]");
    CHECK(s.w.windowState() == TaskState::Done);
    CHECK(s.w.shown.steps[0].rows[0].newValue->text == "Normalize -14 LUFS, Invert Phase (L), Remove DC Offset, Stereo Flip (L+R), Fade In, Fade Out, Envelope, Resample 22050 Hz");
    CHECK(s.list().dump() == "[{\"do\":\"normalize\",\"lufs\":-14},{\"do\":\"invert_phase\",\"channel\":\"left\"},{\"do\":\"remove_dc\"},{\"do\":\"stereo_flip\",\"flip\":\"merge\"},"
                             "{\"do\":\"fade_in\",\"points\":[[0,0],[1,1]],\"way\":\"lines\"},{\"do\":\"fade_out\",\"points\":[[0,1],[0.3,0.35],[1,0]],\"way\":\"damped\"},"
                             "{\"do\":\"envelope\",\"points\":[[0,1],[1,0.5]],\"way\":\"lines\"},{\"do\":\"resample\",\"hz\":22050}]");
}

void wrong()
{
    Processed s;
    const auto one = [&](const char* what) { return "[" + s.process(s.id(s.verse), what) + "]"; };
    CHECK(s.says(one("{'do':'gain'}"), "bad_step", "-120 to 24") && s.says(one("{'do':'normalize','db':1}"), "bad_step", "from -60 to 0") && s.says(one("{'do':'echo'}"), "bad_step", "\"pitch_shift\""));
    CHECK(s.says(one("{'do':'pitch_shift','semitones':2,'algorithm':'Nonsense'}"), "no_such_algorithm", "Nonsense") && s.refusal["choices"].items().size() == 3);
    CHECK(s.says(one("{'do':'envelope'}"), "bad_step", "points") && s.says(one(""), "bad_step", "processes"));
    CHECK(s.says("[" + s.process(s.id(s.verse) + "," + s.id(s.verse), "{'do':'reverse'}") + "]", "twice", "twice"));
    s.cubase.audio(s.verse)->musical = true, s.cubase.audio(s.verse)->bpm = 120;
    CHECK(s.says(one("{'do':'resample','hz':22050}"), "musical_mode", "audio_clip.set"));
    s.cubase.jobFails = -10;             // CU_ARR_FAILED
    s.run(one("{'do':'reverse'}"));
    CHECK(s.w.windowState() != TaskState::Done && s.on(s.verse).empty() && s.cubase.rows.empty());
}

} // namespace

void audioProcessTests()
{
    oneRowForAll();
    offAgain();
    versionOfItsOwn();
    amongOthers();
    everyKind();
    wrong();
}
