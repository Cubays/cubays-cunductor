// quick_control.point, .clear and .set: the eight Quick Controls of a track and of a plug-in.
#include "list.h"

namespace cunductor::helper::steps {
namespace {

Json text(const char* description) { return Json::object().set("type", "string").set("description", description); }
Json numberProperty() { return Json::object().set("type", "integer").set("description", "Which one, 1 to 8."); }
constexpr char kTrack[] = "The track (t-...) whose Quick Control it is.";

} // namespace

Json quickControlPoint()
{
    Json p = Json::object();
    p.set("kind", kindProperty("quick_control.point").set("description", "Lets a Quick Control of a track, or of a plug-in, point to a value, so that the user has it under one of eight knobs, also on a controller."));
    p.set("track", text("The track (t-...) whose Quick Control it is. Left out: it is one of the plug-in itself."));
    p.set("number", numberProperty());
    p.set("plugin", text("It points to a parameter of this plug-in (p-...), goes with \"parameter\"; of a track: one that is on it."));
    p.set("parameter", Json::object().set("type", "integer").set("description", "The parameter's id from cunductor_plugin or cunductor_hear."));
    p.set("value", Json::object().set("type", "string").set("enum", Json::array().push("volume").push("pan").push("send")).set("description", "Of a track, instead of a plug-in: this value of the track; \"send\" is the level of a send, goes with \"send\"."));
    p.set("send", Json::object().set("type", "integer").set("description", "The number of the send, from 1."));
    return stepObject("The value itself does not change. What there was before comes back with put back; Cubase's Undo does not know of it. The third knob of a track for a cutoff: "
                      "{\"kind\":\"quick_control.point\",\"track\":\"t-3\",\"number\":3,\"plugin\":\"p-8\",\"parameter\":12}.", std::move(p), { "kind", "number" });
}

Json quickControlClear()
{
    Json p = Json::object();
    p.set("kind", kindProperty("quick_control.clear").set("description", "A Quick Control points to nothing any more."));
    p.set("track", text(kTrack));
    p.set("plugin", text("Instead of \"track\": the plug-in (p-...) whose own it is."));
    p.set("number", numberProperty());
    return stepObject("One of a track, or one of a plug-in.", std::move(p), { "kind", "number" });
}

Json quickControlSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("quick_control.set").set("description", "Sets the value a Quick Control points to."));
    p.set("track", text(kTrack));
    p.set("plugin", text("Instead of \"track\": the plug-in (p-...) whose own it is."));
    p.set("number", numberProperty());
    p.set("to", text("The new value as Cubase shows it, for example \"-6 dB\"."));
    p.set("to_value", Json::object().set("type", "number").set("description", "Instead of \"to\", for a parameter of a plug-in: 0 to 1."));
    return stepObject("The same as parameter.set, mix.set or send.set for that value: use it when the user speaks of a Quick Control by its number.", std::move(p), { "kind", "number" });
}

} // namespace cunductor::helper::steps
