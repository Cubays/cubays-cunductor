// track.rename, track.colour, track.move, track.delete: tracks that are in the project.
#include "list.h"

namespace cunductor::helper::steps {
namespace {

Json trackThere() { return Json::object().set("type", "string").set("description", "The track's id from cunductor_project or cunductor_context (t-...)."); }

} // namespace

Json trackRename()
{
    Json p = Json::object();
    p.set("kind", kindProperty("track.rename").set("description", "Gives a track another name."));
    p.set("track", trackThere());
    p.set("name", Json::object().set("type", "string").set("description", "The new name, 1 to 100 characters."));
    return stepObject("Renames one track.", std::move(p), { "kind", "track", "name" });
}

Json trackColour()
{
    Json p = Json::object();
    p.set("kind", kindProperty("track.colour").set("description", "Gives a track another colour."));
    p.set("track", trackProperty());
    p.set("colour", Json::object().set("type", "string").set("description", "\"#RRGGBB\" (the nearest colour of the project's palette is taken), the name of a colour of that palette, or \"default\". The answer has the one it became, with its value."));
    return stepObject("Colours one track.", std::move(p), { "kind", "track", "colour" });
}

Json trackMove()
{
    Json p = Json::object();
    p.set("kind", kindProperty("track.move").set("description", "Puts a track to another place in the track list, also into a folder or out of one."));
    p.set("track", trackProperty());
    placeProperties(p, "Left out, all three: at the end of the folder it is in.");
    return stepObject("Moves one track; a folder goes with all that is in it. It changes only the list, not where the sound goes. Not into or out of an instrument stack.", std::move(p), { "kind", "track" });
}

Json trackDelete()
{
    Json p = Json::object();
    p.set("kind", kindProperty("track.delete").set("description", "Deletes a track with everything on it, or an empty folder."));
    p.set("track", trackThere());
    return stepObject("Deletes a MIDI, instrument, sampler, audio, group, FX or VCA track with its parts, plug-ins and settings, or a folder that nothing is in any more. With a track of another type the whole task is refused before anything is written, as with every step that cannot be made: leave it out. What other tracks lose is in the answer: \"was_output_of\" (these have no output then: "
                      "route them elsewhere with output.set in earlier steps), \"was_sent_from\", \"moved_channels\" of a VCA. Put back works while nothing else was changed in Cubase since.",
                      std::move(p), { "kind", "track" });
}

} // namespace cunductor::helper::steps
