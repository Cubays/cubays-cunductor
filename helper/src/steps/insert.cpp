// insert.add, .replace, .remove, .switch, .bypass and .move: the effects in a track's insert slots.
#include "list.h"

namespace cunductor::helper::steps {
namespace {

Json effectProperty() { return Json::object().set("type", "string").set("description", "The effect's id from cunductor_find (i-...), or its whole name."); }
Json insertProperty() { return Json::object().set("type", "string").set("description", "The insert plug-in's id from cunductor_project or cunductor_context (p-...)."); }

} // namespace

Json insertAdd()
{
    Json p = Json::object();
    p.set("kind", kindProperty("insert.add").set("description", "Loads an effect into an empty insert slot of a track."));
    p.set("track", trackProperty());
    p.set("effect", effectProperty());
    p.set("slot", Json::object().set("type", "integer").set("description", "The slot, 1 = the top; the signal goes through them from top to bottom. Left out: the first empty one."));
    return stepObject("Loads one effect. The answer has its id for cunductor_plugin and parameter.set.", std::move(p), { "kind", "track", "effect" });
}

Json insertReplace()
{
    Json p = Json::object();
    p.set("kind", kindProperty("insert.replace").set("description", "Puts another effect in the place of one that is there."));
    p.set("plugin", insertProperty());
    p.set("effect", effectProperty());
    return stepObject("Replaces one effect. Put back brings the old one with its settings.", std::move(p), { "kind", "plugin", "effect" });
}

Json insertRemove()
{
    Json p = Json::object();
    p.set("kind", kindProperty("insert.remove").set("description", "Takes an effect out of its insert slot. The slot stays empty."));
    p.set("plugin", insertProperty());
    return stepObject("Removes one effect. Put back brings it with its settings. To only hear the track without it, use insert.bypass.", std::move(p), { "kind", "plugin" });
}

Json insertSwitch()
{
    Json p = Json::object();
    p.set("kind", kindProperty("insert.switch").set("description", "Switches an effect off, or on again, as the power button of its slot does."));
    p.set("plugin", insertProperty());
    p.set("on", Json::object().set("type", "boolean").set("description", "false = off: it stays in its slot with its settings and uses no processor."));
    return stepObject("Switches one effect off or on; several are several steps. To compare with and without it, use insert.bypass: that goes at once and the effect keeps running.", std::move(p), { "kind", "plugin", "on" });
}

Json insertBypass()
{
    Json p = Json::object();
    p.set("kind", kindProperty("insert.bypass").set("description", "Bypasses an effect, or ends that."));
    p.set("plugin", insertProperty());
    p.set("bypass", Json::object().set("type", "boolean").set("description", "true = the signal goes past it."));
    return stepObject("Switches the bypass of one effect. One that is switched off (\"active\": false) is not heard either way: see insert.switch.", std::move(p), { "kind", "plugin", "bypass" });
}

Json insertMove()
{
    Json p = Json::object();
    p.set("kind", kindProperty("insert.move").set("description", "Moves an effect to another insert slot of the same track: the order in which the effects work."));
    p.set("plugin", insertProperty());
    p.set("slot", Json::object().set("type", "integer").set("description", "Where it goes, 1 = the top; the signal runs from top to bottom. What stands there is pushed on."));
    return stepObject("Changes the order of effects, the plug-in stays as it is: never remove and add for this. insert.add, .replace and .remove on the same track "
                      "go before it in the task, or in a second task: a move changes the slot numbers. To put a compressor before an EQ that is in slot 1: "
                      "{\"kind\":\"insert.move\",\"plugin\":\"p-7\",\"slot\":1} with the compressor's id.", std::move(p), { "kind", "plugin", "slot" });
}

} // namespace cunductor::helper::steps
