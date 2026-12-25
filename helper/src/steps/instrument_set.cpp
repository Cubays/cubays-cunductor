// instrument.set and sound.set: what plays on a track, and how it sounds.
#include "list.h"

namespace cunductor::helper::steps {
namespace {

Json soundProperty(const char* description) { return Json::object().set("type", "string").set("description", description); }

} // namespace

Json instrumentSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("instrument.set").set("description", "Puts an instrument on an instrument track; one that is there is replaced."));
    p.set("track", trackProperty());
    p.set("instrument", Json::object().set("type", "string").set("description", "Its id from cunductor_find (i-...), or its whole name, for example \"Vital\"."));
    p.set("sound", soundProperty("A sound for it, by its id from cunductor_find (s-...). Left out: the plug-in as it starts."));
    return stepObject("Loads an instrument. A heavy one takes several seconds, and Cubase stands still meanwhile. The answer has its id for cunductor_plugin and parameter.set.",
                      std::move(p), { "kind", "track", "instrument" });
}

Json soundSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("sound.set").set("description", "Loads another sound into a plug-in that is there."));
    p.set("track", trackProperty().set("description", "The track whose instrument gets it: an id (t-...), or the \"as\" of an earlier track.create. Give this or \"plugin\"."));
    p.set("plugin", Json::object().set("type", "string").set("description", "A plug-in by its id (p-...), for example an effect."));
    p.set("sound", soundProperty("The sound's id from cunductor_find (s-...)."));
    return stepObject("Loads a sound. All settings of the plug-in change; Put back brings the old ones. It counts as done only when the plug-in reads back as that sound.", std::move(p), { "kind", "sound" });
}

} // namespace cunductor::helper::steps
