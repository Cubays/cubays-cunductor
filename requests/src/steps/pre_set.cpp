// {"kind":"pre.set","track":"t-..","low_cut":"100 Hz","low_cut_slope":"24 dB"}      also "high_cut", "gain":"-3 dB", "phase":true, "bypass":true
#include <cstdlib>

#include "cunductor/mixer.h"
#include "cunductor/strip.h"
#include "cunductor/texts.h"
#include "list.h"
#include "strip_values.h"

namespace cunductor::requests {

MadeStep preSet(const Json& args, TaskDraft& draft)
{
    const std::string &low = args["low_cut"].str(), &lowSlope = args["low_cut_slope"].str(), &high = args["high_cut"].str(), &highSlope = args["high_cut_slope"].str(), &gain = args["gain"].str();
    if (args["track"].str().empty() || (low.empty() && lowSlope.empty() && high.empty() && highSlope.empty() && gain.empty() && !args["phase"].isBool() && !args["bypass"].isBool()))
        return noStep("bad_step", "It needs \"track\" and at least one of \"low_cut\", \"low_cut_slope\", \"high_cut\", \"high_cut_slope\", \"gain\", \"phase\" and \"bypass\".");
    const SectionMeant pre = sectionMeant(args, host::kPreSlot, draft);
    if (!pre.track) return noStep(pre.reason, pre.why);

    std::vector<StripValue> values;
    if (!gain.empty())
        if (auto no = addValue(pre, "inputGain", "gain", gain, say("Gain"), values)) return std::move(*no);
    if (args["phase"].isBool()) addSwitch(pre, "inputPhase", args["phase"].boolOr(false), say("Phase"), values);
    const struct {
        const std::string &freq, &slope;
        const char *key, *on, *at, *steep;
        Words label;
    } cuts[] = { { low, lowSlope, "low_cut", "lowCutOn", "lowCutFreq", "lowCutSlope", say("Low Cut") }, { high, highSlope, "high_cut", "highCutOn", "highCutFreq", "highCutSlope", say("High Cut") } };
    for (const auto& c : cuts) {
        if (!c.freq.empty()) addSwitch(pre, c.on, c.freq != "off", c.label, values);
        if (!c.freq.empty() && c.freq != "off" && c.freq != "on")
            if (auto no = addValue(pre, c.at, c.key, c.freq, c.label, values)) return std::move(*no);
        if (c.slope.empty()) continue;
        const double db = std::strtod(c.slope.c_str(), nullptr);       // Cubase writes "24 dB/Oct"
        if (auto no = addValue(pre, c.steep, std::string(c.key) + "_slope", db > 0 ? std::to_string((int)db) : c.slope, c.label, values)) return std::move(*no);
    }
    if (args["bypass"].isBool()) addSwitch(pre, "bypass", args["bypass"].boolOr(false), say("Bypass"), values);
    if (auto no = settle(pre.track, host::kPreSlot, pre.device, pre.values, values, draft)) return std::move(*no);
    if (values.empty()) return noStep("no_change", "The Pre section is set like that already.");

    edit::Description d;
    d.replaces = pre.device != 0;
    d.noun = say("Pre section");
    d.target = { pre.track->label, say("Pre") };
    d.old.text = listed(values, pre.values, true);
    d.wanted.text = listed(values, pre.values, false);
    if (pre.track->made) d.needs = { pre.track->step };
    Json note;
    if (!args["bypass"].isBool() && pre.device && host::slotBypassed(host::channelOf(pre.track->handle), host::kPreSlot).value_or(false))
        note = Json::object().set("bypassed", "the Pre section of this track is bypassed: it is not heard until \"bypass\": false");
    draft.touches(pre.track);
    MadeStep made{ valuesStep({ pre.track, host::kPreSlot, {}, false, std::move(values) }, std::move(d)) };
    made.notes = std::move(note);
    return made;
}

} // namespace cunductor::requests
