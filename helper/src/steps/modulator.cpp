// modulator.add, .set and .remove, modulation.set and .remove: Cubase's modulators and what they move.
#include "list.h"

namespace cunductor::helper::steps {
namespace {

Json text(const char* description) { return Json::object().set("type", "string").set("description", description); }
Json flag(const char* description) { return Json::object().set("type", "boolean").set("description", description); }
Json modulatorProperty() { return text("The modulator's plug-in id (p-...) from \"modulators\" in cunductor_channel, or from the answer of modulator.add."); }

Json valuesProperty()
{
    return Json::object().set("type", "array").set("items", Json::object().set("type", "array").set("items", Json::object().set("type", "string")).set("minItems", 2).set("maxItems", 2))
        .set("description", "Its own values, each [name, value] as Cubase shows it; cunductor_find with \"what\":\"modulators\" has them all. \"Note\" is how long one cycle is, in whole notes: \"2\" = two bars of 4/4, \"1/4\" = a beat, "
                            "while \"Sync Mode\" is \"Note\"; else \"Frequency\" counts, \"0.5 Hz\".");
}

// What is moved, and how.
void addTarget(Json& p)
{
    p.set("plugin", text("What is moved is a parameter of this plug-in on the same track: an instrument, an insert, or another modulator (p-...). Goes with \"parameter\"."));
    p.set("parameter", Json::object().set("type", "integer").set("description", "The parameter's id from cunductor_plugin."));
    p.set("value", Json::object().set("type", "string").set("enum", Json::array().push("volume").push("pan").push("send")).set("description", "Instead of a plug-in: this value of the track itself; \"send\" is the level of a send, goes with \"send\"."));
    p.set("send", Json::object().set("type", "integer").set("description", "The number of the send, from 1."));
}
void addHow(Json& p)
{
    p.set("depth", Json::object().set("type", "number").set("description", "How far, in percent of the whole range of the value, -100 to 100, and to each side when \"bipolar\": 25 moves a cutoff by a quarter of its knob, bipolar as far up as down, half the knob in all. "
          "A pan: 10 is 20 steps, so 20 bipolar on C goes from L40 to R40. A volume: 10 is about 5 dB, above -15 dB. It stops where the value ends. Below 0 it goes the other way: an Envelope Follower ducks with it."));
    p.set("polarity", Json::object().set("type", "string").set("enum", Json::array().push("bipolar").push("unipolar")).set("description", "\"bipolar\" (when new and left out): by the whole depth to each side of what is set. \"unipolar\": to one side only, up or right, with a depth below 0 down or left."));
    p.set("on", flag("false = the connection stays and moves nothing."));
}

} // namespace

Json modulatorAdd()
{
    Json moved = Json::object();
    addTarget(moved);
    addHow(moved);
    Json p = Json::object();
    p.set("kind", kindProperty("modulator.add").set("description", "Puts one of Cubase's modulators on a track and lets it move something there: a filter with an LFO, a volume with an Envelope Follower."));
    p.set("track", trackProperty());
    p.set("modulator", text("Its name: \"LFO\", \"Envelope Follower\", \"Step Modulator\", \"Shaper\", \"Macro Knob\", \"Random\" .."));
    p.set("values", valuesProperty());
    p.set("moves", Json::object().set("type", "array").set("items", Json::object().set("type", "object").set("properties", std::move(moved)).set("required", Json::array().push("depth")).set("additionalProperties", false))
          .set("description", "What it moves."));
    p.set("bypass", flag("true = it is there and moves nothing."));
    return stepObject("Everything about a new one goes into one step. A filter that opens and closes once in two bars: {\"kind\":\"modulator.add\",\"track\":\"t-3\",\"modulator\":\"LFO\",\"values\":[[\"Note\",\"2\"]],\"moves\":[{\"plugin\":\"p-8\",\"parameter\":12,\"depth\":25}]}. "
                      "To duck a bass with the kick, by its volume: modulator.add with \"Envelope Follower\", \"values\":[[\"Release\",\"30 %\"]] and \"moves\":[{\"value\":\"volume\",\"depth\":-40,\"polarity\":\"unipolar\"}] on the bass, "
                      "then in a second task side_chain.set with the id of that modulator and the kick in \"from\". A track has 8 at most.", std::move(p), { "kind", "track", "modulator" });
}

Json modulatorSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("modulator.set").set("description", "Changes the values of a modulator that is on a track, or bypasses it."));
    p.set("modulator", modulatorProperty());
    p.set("values", valuesProperty());
    p.set("bypass", flag("true = it moves nothing, and everything stays where it is set."));
    return stepObject("What is left out stays as it is. What it moves, and how far, is modulation.set.", std::move(p), { "kind", "modulator" });
}

Json modulatorRemove()
{
    Json p = Json::object();
    p.set("kind", kindProperty("modulator.remove").set("description", "Takes a modulator off its track, with everything it moves."));
    p.set("modulator", modulatorProperty());
    return stepObject("Removes one modulator. Put back brings it with its values and what it moves.", std::move(p), { "kind", "modulator" });
}

Json modulationSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("modulation.set").set("description", "Lets a modulator that is on the track move one more value, or changes how it moves one."));
    p.set("modulator", modulatorProperty());
    addTarget(p);
    addHow(p);
    return stepObject("One value: \"plugin\" with \"parameter\", or \"value\". New ones need \"depth\"; of one that is there, what is left out stays.", std::move(p), { "kind", "modulator" });
}

Json modulationRemove()
{
    Json p = Json::object();
    p.set("kind", kindProperty("modulation.remove").set("description", "A modulator does not move this value any more; it stays on the track."));
    p.set("modulator", modulatorProperty());
    addTarget(p);
    return stepObject("One value, as in modulation.set.", std::move(p), { "kind", "modulator" });
}

} // namespace cunductor::helper::steps
