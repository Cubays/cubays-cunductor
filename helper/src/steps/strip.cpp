// eq.set, pre.set and strip.set: what every channel of Cubase has built in.
#include "list.h"

namespace cunductor::helper::steps {
namespace {

Json text(const char* description) { return Json::object().set("type", "string").set("description", description); }
Json flag(const char* description) { return Json::object().set("type", "boolean").set("description", description); }

} // namespace

Json eqSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("eq.set").set("description", "Sets one band of the EQ every track has in Cubase, or bypasses the whole EQ."));
    p.set("track", trackProperty());
    p.set("band", Json::object().set("type", "integer").set("description", "1 to 4. Each reaches all frequencies; only 1 and 4 can be a shelf or a pass filter: 1 for the low end, 4 for the high end."));
    p.set("freq", text("\"250 Hz\" or \"2.5 kHz\", 20 Hz to 20 kHz."));
    p.set("gain", text("\"-3 dB\", -24 to 24. A pass filter has none."));
    p.set("q", Json::object().set("type", "number").set("description", "0 to 12: 1 is wide, 6 is narrow."));
    p.set("type", text("Band 1: \"Parametric I\", \"Parametric II\", \"Low Shelf I\" to \"Low Shelf IV\", \"High Pass I\", \"High Pass II\". Band 4: \"Parametric I\", \"Parametric II\", \"High Shelf I\" to \"High Shelf IV\", \"Low Pass I\", \"Low Pass II\". Bands 2 and 3: \"Parametric I\", \"Parametric II\"."));
    p.set("on", flag("false = switch the band off. Left out: a band that is given a value is on afterwards."));
    p.set("bypass", flag("Of the whole EQ: true = it is not heard. Needs no \"band\"."));
    return stepObject("Sets one band; what is left out stays as it is. Read cunductor_channel first and take a band that is off, or the one that works there already. Mud in a bass: "
                      "{\"kind\":\"eq.set\",\"track\":\"t-3\",\"band\":2,\"freq\":\"250 Hz\",\"gain\":\"-3 dB\",\"q\":2}. To cut the low end away use \"low_cut\" of pre.set.", std::move(p), { "kind", "track" });
}

Json preSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("pre.set").set("description", "Sets the Pre section of a track: low-cut, high-cut, input gain, phase. It comes before the inserts."));
    p.set("track", trackProperty());
    p.set("low_cut", text("The frequency below which it cuts, \"100 Hz\"; this switches it on. \"on\" and \"off\" only switch it."));
    p.set("low_cut_slope", text("\"6 dB\", \"12 dB\", \"24 dB\", \"36 dB\" or \"48 dB\" (per octave)."));
    p.set("high_cut", text("The frequency above which it cuts, \"12 kHz\", \"on\" or \"off\"."));
    p.set("high_cut_slope", text("As \"low_cut_slope\"."));
    p.set("gain", text("The input gain, \"-3 dB\": how loud the signal comes to the inserts. For the balance of the mix use mix.set."));
    p.set("phase", flag("true = turned over."));
    p.set("bypass", flag("Of the whole Pre section."));
    return stepObject("Sets one or several of them; what is left out stays as it is.", std::move(p), { "kind", "track" });
}

Json stripSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("strip.set").set("description", "Loads, sets, bypasses or takes out a module of the channel strip: Cubase's own gate, compressors, de-esser, envelope shaper, saturation and limiters, beside the inserts."));
    p.set("track", trackProperty());
    p.set("place", Json::object().set("type", "string").set("enum", Json::array().push("gate").push("compressor").push("tools").push("saturation").push("limiter")).set("description", "Where in the strip. Can be left out with \"module\"."));
    p.set("module", text("The module's name, for example \"Tube Compressor\"; cunductor_find with \"what\":\"strip\" has all with their values. It replaces the one at that place. \"none\" takes it out. Left out: the one that is loaded."));
    p.set("values", Json::object().set("type", "array").set("items", Json::object().set("type", "array").set("items", Json::object().set("type", "string")).set("minItems", 2).set("maxItems", 2))
          .set("description", "What to set in it, each [name, value] as Cubase shows it: [[\"Threshold\", \"-24 dB\"], [\"Ratio\", \"3:1\"]]. Goes together with loading it."));
    p.set("bypass", flag("true = the signal goes past the module."));
    return stepObject("Everything for one place goes into one step: {\"kind\":\"strip.set\",\"track\":\"t-5\",\"module\":\"Tube Compressor\",\"values\":[[\"Drive\",\"2 dB\"],[\"Mix\",\"40 %\"]]}. A module that is loaded has a plug-in id of its own, "
                      "for automation.write.", std::move(p), { "kind", "track" });
}

} // namespace cunductor::helper::steps
