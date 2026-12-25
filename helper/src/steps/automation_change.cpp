// automation.change: a curve that is there, higher or lower.
#include "curves.h"
#include "list.h"

namespace cunductor::helper::steps {

Json automationChange()
{
    Json p = Json::object();
    p.set("kind", kindProperty("automation.change").set("description", "Makes the automation curve of one value higher or lower: a volume with a fade 2 dB louder."));
    setValue(p);
    p.set("value", Json::object().set("type", "string").set("enum", Json::array().push("volume").push("pan").push("send"))
          .set("description", "Which value of the track. \"send\" is the level of a send."));
    p.set("send", Json::object().set("type", "integer").set("description", "With \"send\": the number of the send from cunductor_project, from 1. Default 1."));
    p.set("by", Json::object().set("type", "number").set("description",
          "How much higher; negative = lower. Volume and send: in dB. Pan: of the 100 to each side, negative = to the left. "
          "A MIDI track: in the numbers of its volume or pan. A parameter: of its range from 0 to 1, 0.1 is a tenth of it."));
    p.set("from", placeProperty("[bar, beat] where the range starts, bars as Cubase counts them. Left out: the start of the project."));
    p.set("to", placeProperty("[bar, beat] where it ends. Left out: the end of the project."));
    return stepObject("Moves the curve that is there, all of it or between \"from\" and \"to\", with its points, bends and jumps. Outside the range it stays, so it jumps at the ends of the range. "
                      "Silence (\"-oo\", \"off\" of a MIDI track) stays silence: a fade out still ends in it, and on its way down moves by a little less. What would go past the end of the scale stays flat there, and \"limited\" in the result says so: "
                      "\"at\" what value, how many \"points\", the \"first\" and the \"last\". Of a value without a curve take mix.set, send.set or parameter.set. "
                      "The whole volume 2 dB up: {\"kind\":\"automation.change\",\"track\":\"$bass\",\"value\":\"volume\",\"by\":2}. "
                      "Send 2 in bars 9 to 12 down: {\"kind\":\"automation.change\",\"track\":\"$bass\",\"value\":\"send\",\"send\":2,\"by\":-3,\"from\":[9,1],\"to\":[13,1]}",
                      std::move(p), { "kind", "by" });
}

} // namespace cunductor::helper::steps
