#include "track_output.h"

#include <algorithm>

#include "cunductor/counted.h"
#include "cunductor/mixer.h"
#include "cunductor/texts.h"
#include "cunductor/track_names.h"

namespace cunductor::requests {
namespace {

std::optional<host::Destination> outputNow(uint64_t track)
{
    const uint64_t channel = host::channelOf(track);
    return channel ? host::outputOf(channel) : std::nullopt;
}

} // namespace

void TrackOutputs::note(uint64_t track)
{
    noted_.clear();
    moved_ = false;
    std::vector<uint64_t> in{ track };
    for (const host::TrackNames::Row& r : host::readTrackNames().rows) {     // a folder comes before what lies in it
        const bool inside = std::find(in.begin(), in.end(), r.folder) != in.end();
        if (inside) in.push_back(r.track);
        if (!inside && r.track != track) continue;
        if (const std::optional<host::Destination> to = outputNow(r.track)) noted_.push_back({ r.track, r.name, *to, *to, std::nullopt });
    }
}

void TrackOutputs::moved()
{
    if (moved_) return;
    moved_ = true;
    for (Noted& n : noted_)
        if (const std::optional<host::Destination> to = outputNow(n.track); to && !host::sameDestination(*to, n.before)) n.after = *to;
    std::erase_if(noted_, [](const Noted& n) { return !n.after; });
}

void TrackOutputs::going()
{
    for (Noted& n : noted_) {
        const std::optional<host::Destination> to = outputNow(n.track);
        n.back = to && n.after && !host::sameDestination(*to, *n.after) ? *to : n.before;
    }
}

bool TrackOutputs::setAgain() const
{
    bool wrote = false;
    for (const Noted& n : noted_) {
        const std::optional<host::Destination> to = outputNow(n.track);
        if (!n.after || !to || host::sameDestination(*to, n.back)) continue;
        wrote |= host::writeOutput(host::channelOf(n.track), n.back).how == host::ChainWritten::How::Done;
    }
    return wrote;
}

Words TrackOutputs::missing() const
{
    std::vector<Words> all;
    for (const Noted& n : noted_) {
        const std::optional<host::Destination> to = outputNow(n.track);
        if (n.after && to && !host::sameDestination(*to, n.back)) all.push_back(say("the output of {0}", n.name));
    }
    return listOf(all, all.size());
}

} // namespace cunductor::requests
