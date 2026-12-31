// cunductor_listen: a few bars of the song as measurements, and as sound for a client that can hear.
#include "../measured.h"
#include "../sound_block.h"
#include "../target.h"
#include "listen_answer.h"
#include "spectrum.h"
#include "task_wait.h"

namespace cunductor::helper::tools {
namespace {

constexpr int kBeginMs = 10000;
constexpr DWORD kRenderMs = 45000;      // clients give up on a tool after a minute
constexpr double kMostMinutes = 10;

Json schema()
{
    Json p = Json::object();
    p.set("from_bar", Json::object().set("type", "integer").set("description", "The first bar."));
    p.set("to_bar", Json::object().set("type", "integer").set("description", "The last bar, included. Left out: only the first one."));
    p.set("tracks", Json::object().set("type", "array").set("items", Json::object().set("type", "string"))
                        .set("description", "Only these tracks, by id (t-...): each is measured by itself, and all together. Left out: the whole mix."));
    p.set("in_the_mix", Json::object().set("type", "boolean").set("description",
          "true: the tracks with what they send to FX tracks, through their groups and through the output with its plug-ins. Takes a second or more for each track. Left out: each as its own channel gives it."));
    p.set("sound", Json::object().set("type", "boolean").set("description",
          "true puts the sound itself into the answer. Only if you can hear audio in a tool's answer; if you take text and images alone, leave it out."));
    p.set("against", Json::object().set("type", "string").set("description",
          "A listen_id of an earlier preview or the path of an external WAV to compare with: the answer then has the difference, and both sounds equally loud."));
    p.set("listening", Json::object().set("type", "string").set("description", "Only when an answer said that Cubase is still rendering: its \"listening\", instead of the bars."));
    p.set("spectrum", spectrumSchema());
    p.set("instance", instanceProperty());
    return Json::object().set("type", "object").set("properties", std::move(p)).set("additionalProperties", false);
}

// "" = it is read.
std::string readFile(const std::string& path, Sound& out)
{
    const std::optional<AudioFile> file = readAudioFile(path);
    if (!file || file->aiff) return "it is not a WAV file that can be read";
    if (file->seconds() > kMostMinutes * 60) return "it is longer than " + std::to_string((int)kMostMinutes) + " minutes";
    std::optional<Sound> sound = readSound(path);
    if (!sound) return "it cannot be read";
    out = std::move(*sound);
    return {};
}

constexpr size_t kFewestHits = 16;      // of a track, where there are many

std::vector<measure::WrittenNote> writtenIn(const Json& notes)
{
    std::vector<measure::WrittenNote> out;
    for (const Json& n : notes.items()) {
        const std::vector<Json>& v = n.items();
        if (v.size() == 3) out.push_back({ v[0].numberOr(0), v[1].numberOr(0), (int)v[2].intOr(0) });
    }
    return out;
}

// Of chosen tracks each by itself, and all together: one file is that itself, several get their sum as a new file beside them. That file
// is what "against" of a later call compares with.
ToolResult heard(const Asked& asked, const Wanted& wanted)
{
    const std::vector<Json>& files = asked.result["files"].items();
    Json answer = without(without(asked.result, "files"), "sum_file");
    Sound now;
    Json tracks = Json::array();
    for (const Json& f : files) {
        const std::string& path = f["file"].str();
        Sound one;
        if (const std::string why = readFile(path, one); !why.empty()) return ToolResult::error("bad_audio", "The preview cannot be used: " + why + '.');
        if (!f.has("track")) {              // the whole mix
            for (const Json::Member& m : f.members()) if (m.first != "file") answer.set(m.first, m.second);
            now = std::move(one);
            break;
        }
        Json track = without(without(f, "notes"), "file").set("measured", measured(one, asked.result["bars"], std::max(kFewestHits, kMostHits / files.size())));
        if (const std::optional<int> octaves = measure::octavesFromNotes(viewOf(one), writtenIn(f["notes"]))) track.set("octaves_above_notes", *octaves);
        tracks.push(std::move(track));
        addSound(now, one);
    }
    if (!tracks.items().empty()) answer.set("tracks", std::move(tracks));
    if (files.size() > 1) {
        const std::string& sum = asked.result["sum_file"].str();
        if (sum.empty() || (!writeSound(sum, now) && !readAudioFile(sum)))
            return ToolResult::error("bad_audio", "The combined preview could not be saved. Listen again.");
    }
    Asked all = asked;
    all.result = std::move(answer);
    return listened(answerOf(all, {}), now, wanted);
}

ToolResult call(const Json& arguments, const Caller& caller)
{
    if (arguments.has("spectrum")) return readSpectrum(arguments, caller);
    const bool again = !arguments["listening"].isNull();
    if (!again && arguments["from_bar"].isNull()) return ToolResult::error("bad_argument", "\"from_bar\" is missing: the first bar to listen to.");
    Wanted wanted{ arguments["sound"].boolOr(false), arguments["against"].str(), {} };
    if (!wanted.against.empty()) {              // before Cubase stands still for nothing
        Sound earlier;
        std::string path = wanted.against;
        if (path.starts_with("listen-")) {
            Request resolve;
            resolve.op = "listen";
            resolve.args = Json::object().set("resolve", path);
            const Asked prior = askChosen(arguments, resolve, caller.cancel);
            if (!prior.instance) return prior.refusal;
            path = prior.result["file"].str();
            if (path.empty()) return ToolResult::error("bad_argument", "No such listen_id in this project session. Listen again.");
        }
        if (const std::string why = readFile(path, earlier); !why.empty()) return ToolResult::error("bad_argument", "\"against\" is of no use: " + why + '.');
        wanted.earlier = std::move(earlier);
    }

    Request status;
    status.op = "listen";
    status.args = Json::object().set("listening", arguments["listening"]);
    if (!again) {
        Request begin;
        begin.op = "listen";
        begin.waitMs = kBeginMs;
        begin.args = Json::object().set("from_bar", arguments["from_bar"]).set("to_bar", arguments["to_bar"]).set("tracks", arguments["tracks"]).set("in_the_mix", arguments["in_the_mix"]);
        const Asked begun = askChosen(arguments, begin, caller.cancel);
        if (!begun.instance) return begun.refusal;
        if (begun.result["did"].str() != "rendering") return { answerOf(begun, listenText(begun.result)), true };
        status.args.set("listening", begun.result["listening"]);
    }
    const Asked asked = askUntilOver(arguments, status, kRenderMs, caller.cancel);
    if (!asked.instance) return asked.refusal;
    const std::string& did = asked.result["did"].str();
    if (did != "rendered") return { answerOf(asked, listenText(asked.result)), did != "rendering" };
    return heard(asked, wanted);
}

} // namespace

extern const Tool listen;
const Tool listen = {
    "cunductor_listen",
    "Cubase: listen to some bars",
    "Listens to bars of the song, the whole mix or chosen tracks, and measures them: loudness, peak, tone (the level of each octave), stereo (\"sides_db\": what differs left and right against what both "
    "have, higher is wider; \"balance_db\" above 0 leans right) and \"hits\", the clear attacks as [bar, beat]; soft or running sounds may have none, and with \"sounds_from_the_start\" "
    "the one on the first beat is not among them. Of chosen tracks each is measured by itself, in one go, so ask for all you want to know of at once; \"measured\" is their sum. They are heard "
    "as their own channel gives them, with its plug-ins and fader; \"in_the_mix\": true adds what they send to FX tracks, their groups and the output. "
    "\"octaves_above_notes\" says how a track with MIDI notes sounds against them: 0 as written, 1 an octave higher, -1 an octave lower, because the preset is made so. It compares "
    "with the notes as they are now, so it stays when they were moved to make up for it. Without it "
    "nothing sure can be said, as for chords, drums and fewer than four single notes. "
    "For cached levels by time, call again with e.g. {\"spectrum\":{\"listen_id\":\"listen-...\",\"bands_hz\":[[30,200]],\"step_ms\":100}}. This does not render or stop playback. "
    "To listen to bars 9 to 16 of two tracks: "
    "{\"from_bar\":9,\"to_bar\":16,\"tracks\":[\"t-1\",\"t-2\"]}. With \"sound\": true you get the sound as well, of several tracks their sum, at most a minute of it: 4 to 8 bars at a time are best. To compare, listen twice: before and "
    "after a change, or to other bars or to an imported song, the second time with \"against\": the first answer's \"listen_id\". It changes nothing in the project, but Cubase stops playing and does not answer "
    "until it is done, a second or two for a few bars. Use audio.keep with the listen_id of the sum or a track to keep its exact WAV in the project before closing. Preview ids last for this project session. Use audio.render for a fresh render.",
    Tool::Effect::Harmless,
    schema,
    call,
};

} // namespace cunductor::helper::tools
