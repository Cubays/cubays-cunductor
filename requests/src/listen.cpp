// "listen": a range of the song as files in our render folder, for cunductor-mcp.exe to measure and to hand on. It changes nothing
// in the project, so it is no task and nobody has to allow it.
//   args {"from_bar":9,"to_bar":16,"tracks":["t-.."],"in_the_mix":true}   -> {"did":"rendering","listening":"h1"}   no tracks: the whole mix
//   args {"listening":"h1"}      -> the same with "over":false until it is done, then {"did":"rendered","files":[{"track":"t-..","name":"Vox",
//        "file":..,"notes":[[0,0.5,64],..]}],"bars":[[9,0,4],..]}: one file for each track, all equally long, or the one of the output; "notes":
//        see written_notes.h
#include "cunductor/texts.h"
#include "listening.h"

#include <algorithm>
#include <chrono>
#include <deque>
#include <unordered_map>

#include "cunductor/host.h"
#include "cunductor/mixdown.h"
#include "cunductor/mixer.h"
#include "cunductor/render_folder.h"
#include "cunductor/routing.h"
#include "cunductor/song_jobs.h"
#include "cunductor/song_track.h"
#include "cunductor/tempo.h"
#include "cunductor/transport.h"
#include "desk_live.h"
#include "list.h"
#include "muted.h"
#include "steps/names.h"
#include "written_notes.h"

namespace cunductor::requests {
namespace {

constexpr size_t kKept = 16;

struct Listening {
    std::string id;
    uint64_t project = 0;
    host::MixdownRef job;
    std::vector<Json> of;       // what is said of each file besides its path
    Json bars;                  // [bar, where it begins in seconds, its beats]; the last entry is the end, without beats
    bool stoppedHim = false;    // he was playing
};
std::deque<Listening> g_kept;   // the newest last
int g_count = 0;

// Keep only paths after the polling history rolls over. Never interpret a client id as a path.
struct Take { uint64_t project; std::string file; };
std::unordered_map<std::string, Take> g_takes;

Reply no(const char* did, std::string why = {})
{
    Json out = Json::object().set("did", did);
    if (!why.empty()) out.set("why", std::move(why));
    return Reply::good(std::move(out));
}

// The time of each bar in the file, so that a hit can be told as bar and beat.
Json barTimes(const BarRange& range, host::Bars& bars)
{
    Json all = Json::array();
    const std::optional<double> zero = host::secondsAt(range.start), end = host::secondsAt(range.end);
    if (!zero || !end) return all;
    for (int n = range.first.number; n <= range.last.number; ++n) {
        const std::optional<host::Bar> bar = bars.number(n);
        const std::optional<double> at = bar ? host::secondsAt(bar->start) : std::nullopt;
        if (!at) return Json::array();
        all.push(Json::array().push(n).push(*at - *zero).push(bar->beats));
    }
    return all.push(Json::array().push(range.last.number + 1).push(*end - *zero));
}

Reply begin(const Json& args)
{
    for (const std::string& missing : { host::songMissing(), host::mixdownMissing() })
        if (!missing.empty()) return no("unavailable", missing);
    host::Bars bars;
    BarRange range;
    if (const std::string why = readBars(args["from_bar"], args["to_bar"], bars, range); !why.empty()) return no("bad_range", why);
    host::Mixdown what;
    what.start = range.start;
    what.end = range.end;
    what.heard = args["in_the_mix"].boolOr(false) ? host::Heard::Mix : host::Heard::Channel;
    Listening l;
    for (const Json& id : args["tracks"].items()) {
        uint64_t track = 0;
        const host::Found f = host::findTrack(id.str(), track);
        if (f != host::Found::Yes) return Reply::refused(f == host::Found::UnknownId ? code::unknownId : f == host::Found::OldId ? code::oldId : code::gone);
        const std::optional<host::Track> t = host::readTrack(track);
        if (!t || t->type == std::string("midi") || !host::channelOf(track))
            return no("no_sound", '"' + (t ? t->name : id.str()) + "\" makes no sound of its own. Name the instrument, audio, group or FX track it is heard through");
        const uint64_t channel = host::channelOf(track);
        if (std::find(what.channels.begin(), what.channels.end(), channel) != what.channels.end()) continue;
        what.channels.push_back(channel);
        l.of.push_back(Json::object().set("track", id).set("name", t->name));
        std::string why = silenced(channel);
        if (why == kMutedItself || (why.empty() && what.heard == host::Heard::Mix))
            if (const Words way = mutedOnTheWay(channel); !way.empty()) why = way.en();
        if (!why.empty()) l.of.back().set("silent_because", std::move(why));
        if (Json notes = writtenNotes(track, range.start, range.end); !notes.isNull()) l.of.back().set("notes", std::move(notes));
    }
    const bool whole = what.channels.empty();
    if (whole) {
        const std::vector<uint64_t> outputs = host::outputs();
        if (outputs.empty()) return no("no_sound", "the project has no output");
        what.channels = { outputs.front() };
        l.of = { Json::object().set("name", host::channelName(outputs.front())) };
    }
    const std::optional<host::Transport> now = host::readTransport();
    if (now && now->recording) return no("recording");
    if (host::songWorks()) return no("busy", "Cubase renders or imports something");
    if (const Words why = host::notNow(); !why.empty()) return no("busy", why);
    if (liveDesk() && liveDesk()->occupied()) return no("busy", "a task is still running");

    if (const Words why = mutedOutput(what.channels, what.heard == host::Heard::Mix); !why.empty()) return no("failed", why);

    what.folder = host::newRenderFolder();
    host::Outcome refused;
    l.job = host::mixdown(what, refused);
    if (!l.job) return no(refused.later ? "busy" : "failed", refused.why);
    l.project = host::project();
    const auto stamp = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch());
    l.id = "listen-" + std::to_string(stamp.count()) + "-" + std::to_string(++g_count);
    l.bars = barTimes(range, bars);
    l.stoppedHim = now && now->playing;
    host::log("listen: " + l.id + ", " + barRange(range.first.number, range.last.number) + (whole ? ", the whole mix" : ", " + std::to_string(what.channels.size()) + " track(s)"));
    if (g_kept.size() >= kKept) g_kept.pop_front();
    g_kept.push_back(std::move(l));
    return Reply::good(Json::object().set("did", "rendering").set("listening", g_kept.back().id).set("over", false));
}

Reply look(const std::string& id)
{
    const auto l = std::find_if(g_kept.begin(), g_kept.end(), [&](const Listening& k) { return k.id == id; });
    if (l == g_kept.end()) return no("forgotten");
    if (!l->job->done) return Reply::good(Json::object().set("did", "rendering").set("listening", id).set("over", false));
    const host::MixdownJob& job = *l->job;
    if (!job.outcome.ok) return no("failed", job.outcome.why);
    Json files = Json::array();
    if (job.files.empty() || job.files.size() != l->of.size() || !l->project || l->project != host::project()) return no("forgotten");
    for (size_t i = 0; i < job.files.size(); ++i) {
        const std::string part = job.files.size() == 1 ? id : id + "-" + std::to_string(i + 1);
        g_takes.emplace(part, Take{ l->project, job.files[i].file });
        files.push(Json(l->of[i]).set("file", job.files[i].file).set("listen_id", part));
    }
    Json out = Json::object().set("did", "rendered").set("listening", id).set("files", std::move(files)).set("seconds", job.files.front().seconds).set("bars", l->bars);
    if (job.files.size() > 1) {
        // The helper writes the measured sum next to the individual stems.
        const std::string& first = job.files.front().file;
        const std::string sum = first.substr(0, first.find_last_of("\\/") + 1) + "_" + id + ".wav";
        g_takes.emplace(id, Take{ l->project, sum });
        out.set("sum_file", sum);
    }
    out.set("listen_id", id);
    if (l->stoppedHim) out.set("stopped_playing", true);
    return Reply::good(std::move(out));
}

} // namespace

bool listeningRuns() { return !g_kept.empty() && !g_kept.back().job->done && host::ownMixdownRuns(); }
Words notNow() { return listeningRuns() ? say("Cubase is rendering what the AI listens to") : host::notNow(); }
void dropListenings() { g_kept.clear(); g_takes.clear(); }

std::string listeningFile(const std::string& id)
{
    const auto it = g_takes.find(id);
    if (it == g_takes.end() || it->second.project != host::project() || !host::isRender(it->second.file)) return {};
    return it->second.file;
}

Work listen(const Request& r)
{
    if (r.args.has("resolve")) {
        const std::string file = listeningFile(r.args["resolve"].str());
        return inOneTurn(file.empty() ? no("forgotten") : Reply::good(Json::object().set("file", file)));
    }
    return inOneTurn(r.args["listening"].isNull() ? begin(r.args) : look(r.args["listening"].str()));
}

} // namespace cunductor::requests
