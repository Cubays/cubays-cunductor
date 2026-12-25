#include "muted.h"

#include <algorithm>
#include <optional>

#include "cunductor/mixdown.h"
#include "cunductor/mixer.h"
#include "cunductor/routing.h"
#include "cunductor/texts.h"

namespace cunductor::requests {

std::string silenced(uint64_t channel)
{
    host::MixState state;
    if (host::readMix(channel, host::MixValue::Mute, state) != host::MixRead::Ok) return {};
    return state.value > 0.5 ? kMutedItself : state.mutedBySolo ? "something else is soloed" : "";
}

namespace {

// The groups and the output that are muted, from the channel on.
std::vector<host::Destination> mutedAfter(uint64_t channel)
{
    std::vector<host::Destination> all;
    for (int i = 0; i < 64; ++i) {                          // groups can go into groups
        const std::optional<host::Destination> to = host::outputOf(channel);
        const bool group = to && to->kind == host::Destination::Kind::Group;
        if (!group && !(to && to->kind == host::Destination::Kind::Output)) break;
        uint64_t next = to->channel;
        if (!group && !next)
            for (const uint64_t out : host::outputs())
                if (host::channelName(out) == to->name) next = out;
        if (next && silenced(next) == kMutedItself) all.push_back(*to);
        if (!group || !next) break;
        channel = next;
    }
    return all;
}

} // namespace

Words mutedOnTheWay(uint64_t channel)
{
    const std::vector<host::Destination> all = mutedAfter(channel);
    if (all.empty()) return {};
    return all.front().kind == host::Destination::Kind::Group ? say("the group \"{0}\" is muted", all.front().name) : say("the output \"{0}\" is muted", all.front().name);
}

std::string mutedAlongWith(uint64_t channel)
{
    const std::vector<host::Destination> all = mutedAfter(channel);
    return all.empty() ? std::string() : all.back().name;
}

Words mutedOutput(const std::vector<uint64_t>& channels, bool throughMix)
{
    if (!std::all_of(channels.begin(), channels.end(), [&](uint64_t c) { return !silenced(c).empty() || (throughMix && !mutedOnTheWay(c).empty()); })) return {};
    for (const uint64_t out : host::outputs())
        if (silenced(out) == kMutedItself) return say("the output \"{0}\" is muted in Cubase, so nothing can be heard", host::channelName(out));
    return {};
}

std::vector<std::string> mutedOutputs()
{
    std::vector<std::string> names;
    for (const uint64_t out : host::outputs())
        if (silenced(out) == kMutedItself) names.push_back(host::channelName(out));
    return names;
}

} // namespace cunductor::requests
