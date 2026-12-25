#include "destinations.h"

#include <algorithm>
#include <cctype>

#include "cunductor/host.h"
#include "cunductor/mixer.h"
#include "cunductor/routing.h"
#include "cunductor/song_track.h"
#include "steps/chain_step.h"

namespace cunductor::requests {
namespace {

const char* kindWord(host::Destination::Kind k)
{
    using Kind = host::Destination::Kind;
    return k == Kind::Group ? "group" : k == Kind::Fx ? "fx" : k == Kind::Output ? "output" : k == Kind::SideChain ? "side_chain" : "other";
}

std::string lower(std::string s)
{
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

Reply no(const char* reason, std::string why) { return Reply::good(Json::object().set("cannot_read", reason).set("why", std::move(why))); }

} // namespace

Reply destinationsOf(const Json& args)
{
    const std::string &track = args["track"].str(), &of = args["of"].str(), words = lower(args["words"].str());
    if (track.empty() || !(of.empty() || of == "send" || of == "output")) return Reply::refused(code::badRequest);
    if (const std::string why = cannotChain(); !why.empty()) return no("unavailable", why);
    uint64_t handle = 0;
    if (const host::Found f = host::findTrack(track, handle); f != host::Found::Yes)
        return Reply::refused(f == host::Found::OldId ? code::oldId : f == host::Found::UnknownId ? code::unknownId : code::gone);
    const uint64_t channel = host::channelOf(handle);
    const bool output = of == "output";
    if (!channel || (output ? !host::outputOf(channel) : !host::sendCount(channel)))
        return no("wrong_kind", output ? "The output of this track cannot be chosen." : "This track has no sends.");
    const std::vector<host::Destination> all = host::destinations(channel, output ? -1 : 0);
    if (all.empty()) return no("not_now", "Cubase does not say where this can go now: a menu or a list is open in it.");

    const int64_t first = std::clamp<int64_t>(args["first"].intOr(1), 1, 1000000), max = std::clamp<int64_t>(args["max"].intOr(100), 1, 200);
    int64_t total = 0;
    Json list = Json::array();
    for (const host::Destination& d : all) {
        if (d.kind == host::Destination::Kind::None || lower(d.name).find(words) == std::string::npos) continue;
        if (++total >= first && total < first + max) list.push(Json::object().set("name", d.name).set("kind", kindWord(d.kind)));
    }
    Json out = Json::object().set("total", total).set("next", first + max <= total ? Json(first + max) : Json());
    return Reply::good(std::move(out.set("destinations", std::move(list))));
}

} // namespace cunductor::requests
