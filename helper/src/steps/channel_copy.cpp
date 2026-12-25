// channel.copy: the set-up of one channel for others.
#include "list.h"

namespace cunductor::helper::steps {

Json channelCopy()
{
    Json parts = Json::array();
    for (const char* part : { "inserts", "eq", "strip", "pre", "sends", "output", "volume", "pan" }) parts.push(part);
    Json p = Json::object();
    p.set("kind", kindProperty("channel.copy").set("description", "Sets channels up like another one: its inserts with their settings, EQ, channel strip, Pre section and sends."));
    p.set("from", trackProperty().set("description", "The track to copy from: its id (t-...)."));
    p.set("to", Json::object().set("type", "array").set("items", trackProperty()).set("minItems", 1).set("description", "The tracks that become like it."));
    p.set("what", Json::object().set("type", "array").set("items", Json::object().set("type", "string").set("enum", std::move(parts)))
          .set("description", "Left out: \"inserts\", \"eq\", \"strip\", \"pre\" and \"sends\"; the volume, the pan and the output of each track stay its own."));
    return stepObject("Of what is copied everything becomes as on the other track: what a target has in those places is replaced, also by nothing. The answer has one entry for each change, with what was there in \"old\": tell the user what went. "
                      "Curves and side-chains are not copied. {\"kind\":\"channel.copy\",\"from\":\"t-4\",\"to\":[\"t-5\"]}", std::move(p), { "kind", "from", "to" });
}

} // namespace cunductor::helper::steps
