#include "his_on_track.h"

#include "cunductor/automation.h"
#include "cunductor/mixer.h"
#include "cunductor/routing.h"
#include "cunductor/sampler.h"
#include "cunductor/song_track.h"
#include "cunductor/texts.h"
#include "cunductor/unseen.h"

namespace cunductor::requests {

std::vector<Words> hisOnTrack(uint64_t track, const std::string& name, const std::optional<host::TrackMix>& left, size_t inserts)
{
    std::vector<Words> his;
    const host::TrackPlugins plugins = host::pluginsOf(track);
    if (plugins.instrument && !host::samplerSound(track)) his.push_back(say("{0} on {1}", plugins.instrument->name, name));
    for (size_t i = inserts; i < plugins.inserts.size(); ++i) his.push_back(say("{0} on {1}", plugins.inserts[i].name, name));

    int others = 0;
    const bool curves = !host::curvesOf(track, &others).empty() || others;     // they move the values by themselves
    if (const auto now = host::readTrackMix(track); left && now && !curves) {
        if (now->volume != left->volume) his.push_back(say("the volume of {0}", name));
        if (now->pan != left->pan && !(left->pan.empty() && now->pan == "C")) his.push_back(say("the pan of {0}", name));     // the first instrument brings it
        if (now->mute != left->mute) his.push_back(say("the mute of {0}", name));
    }
    if (std::string first; !curves && host::trackHoldsMore(track, &first) == host::Answer::Yes) {       // the first only: a plug-in of his hides them
        if (first.find("Send") != std::string::npos) his.push_back(say("a send on {0}", name));
        else if (first.find("channel/EQ") != std::string::npos) his.push_back(say("the EQ of {0}", name));
    }
    for (const Words& from : playsInto(track)) his.push_back(say("{0} to {1}", from, name));
    return his;
}

std::vector<Words> playsInto(uint64_t track)
{
    std::vector<Words> from;
    for (const host::Into& i : host::goingInto(host::channelOf(track)))
        from.push_back(i.send < 0 ? say("the output of {0}", i.name) : say("send {0} of {1}", i.send + 1, i.name));
    return from;
}

} // namespace cunductor::requests
