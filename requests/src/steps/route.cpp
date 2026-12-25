#include "route.h"

#include <algorithm>

#include "cunductor/texts.h"
#include "chain_step.h"
#include "cunductor/mixer.h"
#include "cunductor/song_track.h"
#include "list.h"

namespace cunductor::requests {
namespace {

constexpr size_t kMostChoices = 200;       // the side-chain inputs come last in what Cubase offers
constexpr int kMostAsked = 8;           // tracks looked at in place of one that is still to be made

// By its channel alone: the kind Cubase gives a bus need not be that of its track.
bool isIt(const host::Destination& a, const host::Destination& b) { return b.channel ? a.channel == b.channel : host::sameDestination(a, b); }

std::vector<host::Destination> offered(Thing& track, int number, TaskDraft& draft)
{
    if (!track.made) return host::destinations(channelNow(track), number);
    // Its own list is there only with it. What others can be sent to, it can too, and so it can to those others.
    using Kind = host::Destination::Kind;
    std::vector<host::Destination> all;
    int asked = 0;
    const auto add = [&](const host::Destination& d) {
        if (std::none_of(all.begin(), all.end(), [&](const host::Destination& a) { return isIt(a, d); })) all.push_back(d);
    };
    for (const host::TrackNames::Row& row : draft.tracks().rows) {
        const uint64_t channel = host::channelOf(row.track);
        const std::string_view type = row.type;
        const bool has = channel && (number < 0 ? host::outputOf(channel).has_value() : host::sendCount(channel) > 0);
        if (has && ++asked <= kMostAsked)
            for (const host::Destination& d : host::destinations(channel, number)) add(d);
        if (channel && (type == "group" || type == "fx")) add({ type == "fx" ? Kind::Fx : Kind::Group, row.name, channel, 0 });
    }
    return all;
}

} // namespace

edit::Progress offeredTo(uint64_t channel, int number, host::Destination& to, Thing* made)
{
    using S = edit::Progress::Status;
    if (made && !(to.channel = channelNow(*made))) return { S::Nothing, say("the track has no mixer channel now") };
    if (to.kind == host::Destination::Kind::None) return { S::Working, {} };
    const std::vector<host::Destination> all = host::destinations(channel, number);
    if (all.empty()) return { S::NotNow, say("a menu or a list is open in Cubase") };
    const auto it = std::find_if(all.begin(), all.end(), [&](const host::Destination& d) { return isIt(d, to); });
    if (it == all.end()) return { S::Nothing, say("Cubase does not offer \"{0}\" to this track", to.name) };
    to = *it;
    return { S::Working, {} };
}

Words routeName(const host::Destination& to) { return to.kind == host::Destination::Kind::None ? say("No Bus") : Words(to.name); }

RouteMeant routeMeant(const std::string& text, Thing& track, int number, TaskDraft& draft)
{
    if (text == "none") return { host::Destination{}, {}, {}, {}, {} };
    uint64_t channel = 0;
    if (text.starts_with("t-") || text.starts_with('$')) {
        const Meant other = trackMeant(text, draft);
        if (!other.thing) return { std::nullopt, {}, other.reason, other.why, {} };
        if (const Thing& t = *other.thing; t.made && &t != &track && (t.type == "group" || t.type == "fx"))
            return { host::Destination{ t.type == "fx" ? host::Destination::Kind::Fx : host::Destination::Kind::Group, t.name, 0, 0 }, other.thing, {}, {}, {} };
        channel = other.thing->made ? 0 : channelNow(*other.thing);
        if (!channel) return { std::nullopt, {}, "no_such_destination", "Nothing can be sent to \"" + other.thing->label + "\": only groups, FX tracks, output buses and side-chains take a signal.", {} };
    }
    const std::vector<host::Destination> all = offered(track, number, draft);
    if (all.empty() && !track.made) return { std::nullopt, {}, "not_now", "Cubase does not say where this can go. A menu or a list is open in it, or the track has no such thing.", {} };
    std::vector<host::Destination> fit;
    for (const host::Destination& d : all)
        if (d.kind != host::Destination::Kind::None && (channel ? d.channel == channel : d.name == text)) fit.push_back(d);
    if (fit.size() == 1) return { fit[0], {}, {}, {}, {} };
    RouteMeant none{ std::nullopt, {}, fit.empty() ? "no_such_destination" : "ambiguous",
                     fit.empty() ? "Cubase does not offer \"" + text + "\" here. \"choices\" has what it offers; what would make a loop is not among it."
                                 : "More than one destination is called \"" + text + "\". Give the id of the group or FX track.", Json::array() };
    size_t left = 0;
    for (const host::Destination& d : all) {
        if (d.kind == host::Destination::Kind::None) continue;
        if (none.choices.items().size() < kMostChoices) none.choices.push(d.name);
        else ++left;
    }
    if (left) none.why += ' ' + std::to_string(left) + " more are not in \"choices\": cunductor_find with \"what\":\"destinations\" lists all.";
    return none;
}

} // namespace cunductor::requests
