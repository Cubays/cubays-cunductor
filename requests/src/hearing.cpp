// "hear": he shows a control by moving it.
//   args {"plugin":"p-.."} or {"track":"t-.."}: any plug-in of the track      -> {"did":"waiting","hearing":"c1","over":false}
//   args {"hearing":"c1"}      -> the same until he has moved one and let it rest, then {"did":"shown","plugin":{..},"parameter":{..}}
//   args {"hearing":"c1","stop":true}
#include "hearing.h"

#include <windows.h>

#include <cmath>
#include <memory>

#include "cunductor/chain.h"
#include "cunductor/clean_text.h"
#include "desk_live.h"
#include "cunductor/host.h"
#include "cunductor/mixer.h"
#include "cunductor/quick_control.h"
#include "cunductor/song_track.h"
#include "list.h"
#include "messages_of.h"

namespace cunductor::requests {
namespace {

constexpr int kEveryMs = 200;
constexpr int64_t kAtRestMs = 2000;                 // then he has let go of it, or keeps it there
constexpr int64_t kWaitMs = 3 * 60 * 1000;

std::unique_ptr<Hearing> g_hearing;

Json shown(double value, const std::string& text) { return Json::object().set("value", std::round(value * 1e6) / 1e6).set("text", text); }

Reply no(const char* did, std::string why = {})
{
    Json out = Json::object().set("did", did).set("over", true);
    if (!why.empty()) out.set("why", std::move(why));
    return Reply::good(std::move(out));
}

Reply notThere(host::Found f) { return Reply::refused(f == host::Found::OldId ? code::oldId : f == host::Found::UnknownId ? code::unknownId : code::gone); }

Hearing& hearing()
{
    if (!g_hearing) useHearing({ [](int ms) { host::callHearing(ms, tickHearing); }, [] { return (int64_t)GetTickCount64(); } });
    return *g_hearing;
}

Reply begin(const Json& args)
{
    const std::string &plugin = args["plugin"].str(), &track = args["track"].str();
    if (plugin.empty() == track.empty()) return no("bad_request", "it needs \"plugin\" or \"track\"");
    if (const std::string why = host::quickControlsMissing(); !why.empty()) return no("unavailable", why);
    std::vector<uint64_t> plugins;
    std::string name;
    if (!plugin.empty()) {
        host::ParameterPlace p;
        if (const host::Found f = host::findPlugin(plugin, p); f != host::Found::Yes) return notThere(f);
        plugins = { p.plugin };
        name = p.pluginName;
    } else {
        uint64_t handle = 0;
        if (const host::Found f = host::findTrack(track, handle); f != host::Found::Yes) return notThere(f);
        if (const std::optional<host::Track> t = host::readTrack(handle)) name = t->name;
        const uint64_t channel = host::channelOf(handle);
        for (const int slot : host::pluginSlots(channel))
            if (const std::optional<host::Slot> s = host::readSlot(channel, slot); s && s->device) plugins.push_back(s->device);
    }
    const std::string hint = panel::cleanText(args["hint"].str(), 64);
    if (!hint.empty()) name += "  ·  AI  " + hint;
    const std::string id = hearing().begin(plugins, name);
    if (id.empty()) return no("nothing_to_hear", plugin.empty() ? "the track has no plug-in in an insert, as its instrument or as a modulator" : "only an insert, an instrument or a modulator can be heard");
    if (Desk* desk = liveDesk()) desk->showPanel(true);
    return Reply::good(hearing().told(id));
}

} // namespace

std::string Hearing::begin(const std::vector<uint64_t>& plugins, const std::string& of)
{
    end("stopped");
    taken_.reset();
    for (const uint64_t p : plugins)
        if (host::hear(p)) plugins_.push_back(p);
    if (plugins_.empty()) return {};
    did_ = "waiting";
    of_ = of;
    until_ = out_.now() + kWaitMs;
    ++count_;
    host::log("hear: c" + std::to_string(count_) + ", " + std::to_string(plugins_.size()) + " plug-in(s)");
    out_.callMeIn(kEveryMs);
    return 'c' + std::to_string(count_);
}

void Hearing::end(const char* did)
{
    for (const uint64_t p : plugins_) host::unhear(p);
    plugins_.clear();
    if (did_ != "waiting") return;
    did_ = did;
    host::log("hear: " + did_);
}

void Hearing::tick()
{
    if (did_ != "waiting") return;
    const int64_t now = out_.now();
    for (size_t i = 0; !taken_ && i < plugins_.size();) {
        const host::Heard h = host::heard(plugins_[i]);
        if (h.taken) {
            Taken t{ {}, h.taken->before, h.taken->before, now };
            if (host::findParameter(host::pluginId(plugins_[i]), h.taken->param, t.place) == host::Found::Yes) taken_ = std::move(t);
        }
        if (h.ended) plugins_.erase(plugins_.begin() + (ptrdiff_t)i);
        else ++i;
    }
    if (taken_) {
        const host::ParameterState is = host::readParameter(taken_->place);
        if (!is.value) return end("gone");
        if (*is.value != taken_->now) taken_->now = *is.value, taken_->since = now;
        if (now - taken_->since >= kAtRestMs) return end("shown");
    } else if (plugins_.empty()) {
        return end("gone");
    } else if (now >= until_) {
        return end("nobody");
    }
    out_.callMeIn(kEveryMs);
}

Json Hearing::told(const std::string& id) const
{
    if (did_.empty() || id != 'c' + std::to_string(count_)) return Json::object().set("did", "forgotten").set("over", true);
    Json out = Json::object().set("did", did_).set("hearing", id).set("over", did_ != "waiting");
    if (did_ != "shown") return out;
    const host::ParameterPlace& p = taken_->place;
    if (const std::optional<host::Track> t = p.track ? host::readTrack(p.track) : std::nullopt) out.set("track", toJson(messageOf(*t)));
    Json parameter = Json::object().set("id", (int64_t)p.param).set("name", p.paramName);
    const double value = host::readParameter(p).value.value_or(taken_->now);     // he can have gone on since
    const Json now = shown(value, host::parameterText(p, value));
    for (const Json::Member& m : now.members()) parameter.set(m.first, m.second);
    parameter.set("before", shown(taken_->before, host::parameterText(p, taken_->before)));
    if (p.readOnly) parameter.set("read_only", true);
    return out.set("plugin", Json::object().set("id", host::pluginId(p.plugin)).set("name", p.pluginName)).set("parameter", std::move(parameter));
}

void useHearing(Hearing::Outside outside) { g_hearing = std::make_unique<Hearing>(std::move(outside)); }
void tickHearing() { if (g_hearing) g_hearing->tick(); }
std::string hearingWaitsFor() { return g_hearing ? g_hearing->waitsFor() : std::string(); }
void dropHearing() { g_hearing.reset(); }

Work hear(const Request& r)
{
    if (r.args["hearing"].isNull()) return inOneTurn(begin(r.args));
    const std::string& id = r.args["hearing"].str();
    if (r.args["stop"].boolOr(false) && hearing().told(id)["did"].str() == "waiting") hearing().stop();
    return inOneTurn(Reply::good(hearing().told(id)));
}

} // namespace cunductor::requests
