// automation.copy: a stretch of an automation curve to other bars or to another value.
#include "curves.h"
#include "list.h"

namespace cunductor::helper::steps {

Json automationCopy()
{
    Json p = Json::object();
    p.set("kind", kindProperty("automation.copy").set("description", "Copies a stretch of an automation curve to other bars, of the same value or of another one."));
    setValue(p);
    p.set("from", placeProperty("[bar, beat] where the stretch starts, bars as Cubase counts them."));
    p.set("to", placeProperty("[bar, beat] where it ends: bars 9 to 12 are [9,1] to [13,1]."));
    p.set("at", placeProperty("[bar, beat] where the copy starts."));
    Json value = Json::object();
    setValue(value);
    p.set("onto", Json::object().set("type", "object").set("properties", std::move(value)).set("additionalProperties", false)
          .set("description", "The value that gets the copy, in the keys above: \"track\", \"value\", \"send\" or \"plugin\", \"parameter\". "
                              "What is left out is as above; all left out: the same curve. It must be of the same kind: a volume or send level, "
                              "a pan, a mute or send on/off, or a parameter."));
    return stepObject("Copies the curve of one value between \"from\" and \"to\" to \"at\", with its shapes. It replaces the curve there, as long as the stretch; outside stays. "
                      "Volume of bars 9 to 12 to bar 17 of the pad: {\"kind\":\"automation.copy\",\"track\":\"$bass\",\"value\":\"volume\",\"from\":[9,1],\"to\":[13,1],\"at\":[17,1],\"onto\":{\"track\":\"$pad\"}}",
                      std::move(p), { "kind", "from", "to", "at" });
}

} // namespace cunductor::helper::steps
