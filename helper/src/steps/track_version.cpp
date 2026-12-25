// version.create, version.switch, version.rename: Cubase's Track Versions.
#include "list.h"

namespace cunductor::helper::steps {
namespace {

Json nameProperty(const char* description) { return Json::object().set("type", "string").set("description", description); }
Json trackThere() { return Json::object().set("type", "string").set("description", "The track's id from cunductor_project or cunductor_context (t-...)."); }

} // namespace

Json versionCreate()
{
    Json p = Json::object();
    p.set("kind", kindProperty("version.create").set("description", "Makes a new Track Version of a track and switches to it."));
    p.set("track", trackThere());
    p.set("copy", Json::object().set("type", "boolean").set("description", "true = with a copy of every part and audio event of the track, false = empty."));
    p.set("name", nameProperty("What it is called. Left out: Cubase's own, \"v2\". Say what is different: \"Chorus with thirds\"."));
    return stepObject("For an alternative that leaves what is there as it is: the version before keeps all its parts and audio events, and the user can switch back at any time. Later steps of this task work in the new version; "
                      "with \"copy\" true they name what is in it by the ids you have. Put it before all steps for parts and audio events of that track.", std::move(p), { "kind", "track", "copy" });
}

Json versionSwitch()
{
    Json p = Json::object();
    p.set("kind", kindProperty("version.switch").set("description", "Switches a track to another of its Track Versions."));
    p.set("track", trackThere());
    p.set("version", Json::object().set("type", "integer").set("description", "Its number in \"versions\" of cunductor_notes, from 1."));
    return stepObject("The track plays and shows that version from then on. Its parts and audio events get readable with cunductor_notes and cunductor_audio after this task.", std::move(p), { "kind", "track", "version" });
}

Json versionRename()
{
    Json p = Json::object();
    p.set("kind", kindProperty("version.rename").set("description", "Gives a Track Version another name."));
    p.set("track", trackThere());
    p.set("version", Json::object().set("type", "integer").set("description", "Its number in \"versions\" of cunductor_notes or cunductor_audio, from 1. Left out: the active one."));
    p.set("name", nameProperty("The new name."));
    return stepObject("The active version stays the active one. A track with a single version has no \"versions\" and nothing to name.", std::move(p), { "kind", "track", "name" });
}

} // namespace cunductor::helper::steps
