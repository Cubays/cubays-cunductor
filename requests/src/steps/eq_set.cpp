// {"kind":"eq.set","track":"t-..","band":2,"freq":"250 Hz","gain":"-3 dB","q":2}      also "type":"High Shelf II", "on":false; "bypass":true
#include "cunductor/mixer.h"
#include "cunductor/strip.h"
#include "cunductor/texts.h"
#include "list.h"
#include "strip_values.h"

namespace cunductor::requests {
namespace {

constexpr int kBands = 4;

std::string asText(const Json& j)
{
    if (j.isString()) return j.str();
    char buf[32];
    snprintf(buf, sizeof buf, "%g", j.numberOr(0));
    return buf;
}

} // namespace

MadeStep eqSet(const Json& args, TaskDraft& draft)
{
    const Json &band = args["band"], &on = args["on"], &bypass = args["bypass"];
    const bool sets = !args["freq"].isNull() || !args["gain"].isNull() || !args["q"].isNull() || !args["type"].isNull();
    if (args["track"].str().empty() || (sets || on.isBool() ? !band.isInt() : !bypass.isBool()) || (band.isInt() && !sets && !on.isBool()))
        return noStep("bad_step", "It needs \"track\", \"band\" and at least one of \"freq\", \"gain\", \"q\", \"type\" and \"on\"; or \"track\" and \"bypass\".");
    const int64_t number = band.intOr(1);
    if (number < 1 || number > kBands) return noStep("no_such_band", "The EQ has the bands 1 to 4, from low to high.");
    const SectionMeant eq = sectionMeant(args, host::kEqSlot, draft);
    if (!eq.track) return noStep(eq.reason, eq.why);

    const std::string name = "band" + std::to_string(number) + ':';
    const uint32_t onParam = eq.param((name + "on").c_str());
    std::vector<StripValue> values;
    const bool isOn = eq.device && host::readParameter(eq.at(onParam)).value.value_or(0) > 0.5;
    if (on.isBool() || (sets && !isOn)) addSwitch(eq, (name + "on").c_str(), on.boolOr(true), {}, values);     // a band that is set is to be heard
    for (const char* key : { "type", "freq", "gain", "q" })
        if (!args[key].isNull())
            if (auto no = addValue(eq, (name + key).c_str(), key, asText(args[key]), std::string_view(key) == "q" ? Words("Q") : Words(), values)) return std::move(*no);
    if (bypass.isBool()) addSwitch(eq, "bypass", bypass.boolOr(false), say("Bypass"), values);
    if (auto no = settle(eq.track, host::kEqSlot, eq.device, eq.values, values, draft)) return std::move(*no);
    if (values.empty()) return noStep("no_change", "The EQ is set like that already.");

    edit::Description d;
    d.replaces = eq.device != 0;
    d.noun = band.isInt() ? say("EQ band") : say("EQ");
    d.target = { eq.track->label, say("EQ") };
    if (band.isInt()) d.target.push_back(say("Band {0}", number));
    d.old.text = listed(values, eq.values, true);
    d.wanted.text = listed(values, eq.values, false);
    if (eq.track->made) d.needs = { eq.track->step };
    Json note;
    if (sets && !bypass.isBool() && eq.device && host::slotBypassed(host::channelOf(eq.track->handle), host::kEqSlot).value_or(false))
        note = Json::object().set("bypassed", "the EQ of this track is bypassed as a whole: it is not heard until \"bypass\": false");
    draft.touches(eq.track);
    MadeStep made{ valuesStep({ eq.track, host::kEqSlot, {}, false, std::move(values) }, std::move(d)) };
    made.notes = std::move(note);
    return made;
}

} // namespace cunductor::requests
