#include "curves.h"

#include <string>

#include "list.h"

namespace cunductor::helper::steps {

Json placeProperty(const char* description)
{
    return Json::object().set("type", "array").set("items", Json::object().set("type", "number")).set("minItems", 2).set("maxItems", 2).set("description", description);
}

void setValue(Json& p)
{
    p.set("track", trackProperty());
    p.set("value", Json::object().set("type", "string").set("enum", Json::array().push("volume").push("pan").push("mute").push("send").push("send_on"))
          .set("description", "Which value of the track. \"send\" is the level of a send, \"send_on\" whether it is on."));
    p.set("send", Json::object().set("type", "integer").set("description", "With \"send\" and \"send_on\": the number of the send from cunductor_project, from 1. Default 1."));
    p.set("plugin", Json::object().set("type", "string").set("description", "Instead of \"track\" and \"value\": the plug-in's id (p-...), together with \"parameter\"."));
    p.set("parameter", Json::object().set("type", "integer").set("description", "The parameter's id from cunductor_plugin."));
}

void setRange(Json& p, const char* points)
{
    p.set("points", Json::object().set("type", "array").set("minItems", 1).set("maxItems", 500)
          .set("items", Json::object().set("type", "array").set("minItems", 3).set("maxItems", 4).set("items", Json::object()))
          .set("description", std::string("[bar, beat, value] or [bar, beat, value, shape], rising, bars as Cubase counts them. ") + points +
                              " The shape says how it goes on to the next point: \"ramp\", \"step\" (holds), \"slow_start\", \"fast_start\", or [x, y] of a bent segment: "
                              "where it is pulled to, 0 to 1 of the way in time and in value ([0.5, 0.5] straight, [0.8, 0.2] late). Read curves give such numbers: send them back as they are. A swell is two points: use few."));
    p.set("from", placeProperty("[bar, beat] where the replaced range starts. Left out: the first point. Before it: the first value holds from here."));
    p.set("to", placeProperty("[bar, beat] where the replaced range ends. Left out: the last point. After it: the last value holds up to here. \"from\" and \"to\" without \"points\" clear the range."));
}

} // namespace cunductor::helper::steps
