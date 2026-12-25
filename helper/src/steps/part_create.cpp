// part.create: an empty MIDI part.
#include "list.h"

namespace cunductor::helper::steps {

Json partCreate()
{
    Json p = Json::object();
    p.set("kind", kindProperty("part.create").set("description", "Makes an empty MIDI part on an instrument or MIDI track, or on an instrument stack, which plays it with all the tracks in it."));
    p.set("track", trackProperty());
    p.set("bar", Json::object().set("type", "integer").set("description", "The bar it starts at, as Cubase counts them. cunductor_project gives the first and the last bar of the project."));
    p.set("bars", Json::object().set("type", "integer").set("description", "How many whole bars long."));
    p.set("name", Json::object().set("type", "string").set("description", "The part's name, up to 100 characters. Left out: the name of the track."));
    p.set("as", asProperty("$line"));
    return stepObject("Makes one part. Notes go into it with notes.write.", std::move(p), { "kind", "track", "bar", "bars" });
}

} // namespace cunductor::helper::steps
