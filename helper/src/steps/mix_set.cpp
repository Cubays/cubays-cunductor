// mix.set: volume, pan, mute and solo of a track.
#include "list.h"

namespace cunductor::helper::steps {

Json mixSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("mix.set").set("description", "Sets the volume, the pan, the mute and the solo of a track in the mixer, one of them or several in one step."));
    p.set("track", trackProperty());
    p.set("volume", Json::object().set("type", "string").set("description", "The fader as Cubase shows it: \"-8 dB\", \"-oo\" for silence. On a MIDI track a number from \"0\" to \"127\"."));
    p.set("pan", Json::object().set("type", "string").set("description", "\"L20\", \"C\" or \"R20\", up to 100. On a MIDI track a number from \"-63\" to \"63\". A new instrument track has a pan only after its instrument.set."));
    p.set("mute", Json::object().set("type", "boolean").set("description", "true = mute it."));
    p.set("solo", Json::object().set("type", "boolean").set("description", "true = solo it: the user hears only what is soloed. Take it off again when you are done."));
    return stepObject("Sets the values it names of one track: one of \"volume\", \"pan\", \"mute\" and \"solo\" or more, for example {\"kind\":\"mix.set\",\"track\":\"$bass\",\"volume\":\"-8 dB\",\"pan\":\"L20\"}. The answer has an entry for each; \"already_so\" names those that were so before. Tracks that Cubase links to it stay where they are; \"linked\" in the answer names them, "
                      "so give them steps of their own when they belong together. Only a VCA fader, and the mute of a group, take others along: \"moves_along\" names "
                      "those; do not set them as well.", std::move(p), { "kind", "track" });
}

} // namespace cunductor::helper::steps
