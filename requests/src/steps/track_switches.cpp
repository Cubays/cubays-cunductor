#include "track_switches.h"

#include <algorithm>

#include "cunductor/counted.h"
#include "cunductor/parameter.h"
#include "cunductor/texts.h"
#include "under_curve.h"

namespace cunductor::requests {
namespace {

using host::MixValue;

bool isOn(uint64_t channel, MixValue which)
{
    host::MixState now;
    return channel && host::readMix(channel, which, now) == host::MixRead::Ok && now.value != 0;
}

} // namespace

void TrackSwitches::note(uint64_t track)
{
    on_.clear();
    const uint64_t channel = host::channelOf(track);
    // What a curve moves comes back with the curve.
    if (isOn(channel, MixValue::Mute) && curveAt(ofChannel(host::CurveKind::Mute, channel)) == Curve::No) on_.push_back(MixValue::Mute);
    if (isOn(channel, MixValue::Solo)) on_.push_back(MixValue::Solo);
}

bool TrackSwitches::setAgain(uint64_t track) const
{
    const uint64_t channel = host::channelOf(track);
    bool wrote = false;
    host::resetMergeWindow();
    for (const MixValue which : on_) {
        if (!channel || isOn(channel, which) || host::mixAutomation(channel, which).write) continue;
        host::MixWritten w = host::writeMix(channel, which, 1, true);
        if (w.how == host::MixWrite::OnlyWithOthers) {          // fine when that changes none of them
            const std::vector<uint64_t> others = host::linkedTo(channel, which);
            if (std::all_of(others.begin(), others.end(), [&](uint64_t other) { return isOn(other, which); })) w = host::writeMix(channel, which, 1, false);
        }
        wrote |= w.how == host::MixWrite::Done;
    }
    return wrote;
}

Words TrackSwitches::missing(uint64_t track, const Words& name) const
{
    const uint64_t channel = host::channelOf(track);
    std::vector<Words> all;
    for (const MixValue which : on_)
        if (!isOn(channel, which)) all.push_back(which == MixValue::Mute ? say("the mute of {0}", name) : say("the solo of {0}", name));
    return listOf(all, all.size());
}

} // namespace cunductor::requests
