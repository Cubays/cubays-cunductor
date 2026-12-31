// "meters": where the main output, or the channels the client names, go over 0 dB while the user plays the song. Nothing is played,
// stopped or judged for it.
//   args {"action":"watch","channels":["t-..","Stereo Out"],"minutes":10}, {"action":"result"} or {"action":"stop"}
#include <algorithm>
#include <cctype>
#include <cmath>

#include "cunductor/host.h"
#include "cunductor/meters.h"
#include "cunductor/mixer.h"
#include "cunductor/song.h"
#include "cunductor/song_track.h"
#include "list.h"
#include "muted.h"

namespace cunductor::requests {
namespace {

constexpr size_t kMostChannels = 16, kMostPlaces = 8;
constexpr int kMinutes = 10;

Reply told(const char* did, const std::string& why)
{
    host::log(std::string("meters: ") + did);
    return Reply::good(Json::object().set("did", did).set("why", why));
}

bool sameName(const std::string& a, const std::string& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](unsigned char x, unsigned char y) { return tolower(x) == tolower(y); });
}

// A track by its id or an output by its name. "" = `out` has it.
std::string channelMeant(const std::string& ref, std::vector<uint64_t>& out)
{
    uint64_t found = 0, track = 0;
    for (const uint64_t o : host::outputs())
        if (!found && sameName(host::channelName(o), ref)) found = o;
    if (!found && host::findTrack(ref, track) == host::Found::Yes && !(found = host::channelOf(track))) return '"' + ref + "\" has no mixer channel";
    if (!found) return '"' + ref + "\" is neither the id of a track nor the name of an output";
    if (!host::hasLevel(found)) return '"' + host::channelName(found) + "\" has no meter: MIDI tracks and VCA faders have none, and no track that is switched off";
    if (std::find(out.begin(), out.end(), found) == out.end()) out.push_back(found);
    return {};
}

Json nameOf(uint64_t channel)
{
    Json j = Json::object();
    if (const uint64_t track = host::trackOf(channel)) j.set("track", host::trackId(track));
    return j.set("name", host::channelName(channel));
}

double rounded(double v, double steps) { return std::round(v * steps) / steps; }

Json place(double ppq, host::Bars& bars)
{
    const std::optional<host::Bar> bar = bars.around(ppq);
    return bar ? Json::array().push((int64_t)bar->number).push(rounded(bar->beatAt(ppq), 100)) : Json();
}

// The places of the song, each once however often it was played, and at most kMostPlaces: the longest ones.
void placesOnto(Json& j, const host::Watched& w, host::Bars& bars)
{
    std::vector<host::Over> all;
    host::Over still;
    std::vector<host::Over> seen = w.overs;
    std::sort(seen.begin(), seen.end(), [](const host::Over& a, const host::Over& b) { return a.from < b.from; });
    for (const host::Over& o : seen) {
        const bool again = o.playing && !all.empty() && o.from <= all.back().to + host::kSamePlace;
        if (o.playing && !again) { all.push_back(o); continue; }
        host::Over& into = o.playing ? all.back() : still;
        into.db = into.times ? std::max(into.db, o.db) : o.db;
        into.to = std::max(into.to, o.to);
        into.times += o.times;
    }
    const size_t count = all.size();
    std::stable_sort(all.begin(), all.end(), [](const host::Over& a, const host::Over& b) { return a.to - a.from > b.to - b.from; });
    if (count > kMostPlaces) all.resize(kMostPlaces);
    std::sort(all.begin(), all.end(), [](const host::Over& a, const host::Over& b) { return a.from < b.from; });
    Json over = Json::array();
    for (const host::Over& o : all) over.push(Json::object().set("from", place(o.from, bars)).set("to", place(o.to, bars)).set("db", rounded(o.db, 10)).set("times", o.times));
    if (count) j.set("over", std::move(over));
    if (const size_t more = count - all.size() + (size_t)w.dropped) j.set("more_places", (int64_t)more);
    if (still.times) j.set("over_while_stopped", Json::object().set("db", rounded(still.db, 10)).set("times", still.times));
}

Reply result(const char* did)
{
    const host::LevelWatch watch = host::readLevelWatch();
    using State = host::LevelWatch::State;
    if (watch.state == State::None) return told("none", "nothing is watched");
    if (watch.state == State::OtherProject) return told("other_project", "another project was opened, and what was seen is gone");
    Json channels = Json::array();
    host::Bars bars;
    const std::vector<uint64_t> outputs = host::outputs();
    const auto watched = [&](uint64_t c) { return std::any_of(watch.channels.begin(), watch.channels.end(), [&](const host::Watched& w) { return w.channel == c; }); };
    size_t places = 0;
    for (const host::Watched& w : watch.channels) {
        Json j = nameOf(w.channel);
        if (w.moved) j.set("highest_db", rounded(w.highest, 10));
        else if (std::string why = silenced(w.channel); !why.empty()) j.set("silent_because", why);
        if (w.beforeFader) j.set("before_the_fader", true);
        placesOnto(j, w, bars);
        places += j["over"].items().size();
        channels.push(std::move(j));
    }
    Json out = Json::object().set("did", did).set("watching", watch.state == State::Running).set("seconds", (int64_t)std::lround(watch.seconds));
    if (watch.state == State::TimeOver) out.set("time_over", true);
    out.set("channels", std::move(channels));
    if (std::any_of(outputs.begin(), outputs.end(), watched)) {
        Json others = Json::array();
        for (const uint64_t o : outputs)
            if (!watched(o)) others.push(host::channelName(o));
        if (!others.items().empty()) out.set("other_outputs", std::move(others));
    }
    host::log(std::string("meters: ") + did + ", " + std::to_string(watch.channels.size()) + " channel(s), " + std::to_string(places) + " place(s)");
    return Reply::good(std::move(out));
}

Reply watch(const Json& args)
{
    std::vector<uint64_t> channels;
    if (args["channels"].items().size() > kMostChannels) return told("bad_request", "\"channels\" has at most " + std::to_string(kMostChannels));
    for (const Json& ref : args["channels"].items())
        if (const std::string why = channelMeant(ref.str(), channels); !why.empty()) return told("bad_request", why);
    if (channels.empty()) {
        const std::vector<uint64_t> outputs = host::outputs();
        if (outputs.empty()) return told("bad_request", "the project has no output");
        channels = { outputs.front() };
    }
    const int64_t minutes = args["minutes"].intOr(kMinutes);
    if (minutes < 1 || minutes > host::kMostWatchMinutes) return told("bad_request", "\"minutes\" is 1 to " + std::to_string(host::kMostWatchMinutes));
    if (const Words why = host::watchLevels(channels, (double)minutes * 60); !why.empty()) return told("failed", why.en());
    return result("watch");
}

} // namespace

Work meters(const Request& r)
{
    const std::string& action = r.args["action"].str();
    if (!host::metersMissing().empty()) return inOneTurn(told("unavailable", host::metersMissing()));
    if (action == "watch") return inOneTurn(watch(r.args));
    if (action == "stop") host::endLevelWatch();
    else if (action != "result") return inOneTurn(Reply::refused(code::badRequest));
    return inOneTurn(result(action == "stop" ? "stop" : "result"));
}

} // namespace cunductor::requests
