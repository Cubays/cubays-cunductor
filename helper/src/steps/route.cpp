// send.set and output.set: where a track's signal goes.
#include "list.h"

namespace cunductor::helper::steps {

Json sendSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("send.set").set("description", "Sets one of the 8 sends of a track: where it goes, its level, on or off, before or after the fader."));
    p.set("track", trackProperty());
    p.set("send", Json::object().set("type", "integer").set("description", "The number of the send from cunductor_project, from 1. Left out with \"to\": the one that goes there already, else the first empty one."));
    p.set("to", Json::object().set("type", "string").set("description", "The id of an FX or group track (t-...), the \"as\" of an earlier track.create that makes one, or the name of what Cubase offers there: a track, an output, a side-chain input (cunductor_find with \"what\":\"destinations\" lists them). \"none\" = nowhere, which empties the send. Left out: as it is."));
    p.set("level", Json::object().set("type", "string").set("description", "As Cubase shows it: \"-12 dB\", \"-oo\" for silence. Left out: as it is; a new send comes with the level Cubase gives it, so set one."));
    p.set("on", Json::object().set("type", "boolean").set("description", "Left out: as it is; a new send is switched on."));
    p.set("pre", Json::object().set("type", "boolean").set("description", "true = before the fader. Left out: as it is."));
    return stepObject("Sets one send. Everything for one send goes into one step. For a new FX track make it first in the same task, with track.create.", std::move(p), { "kind", "track" });
}

Json outputSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("output.set").set("description", "Sets where the output of a track goes: a group or an output."));
    p.set("track", trackProperty());
    p.set("to", Json::object().set("type", "string").set("description", "The id of a group track (t-...), the \"as\" of an earlier track.create that makes one, or the name of what Cubase offers, for example \"Stereo Out\" (cunductor_find with \"what\":\"destinations\", \"of\":\"output\" lists them). \"none\" = no output: the track is not heard."));
    return stepObject("Routes one track.", std::move(p), { "kind", "track", "to" });
}

} // namespace cunductor::helper::steps
