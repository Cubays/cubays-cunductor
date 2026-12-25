// controllers.write: CC, pitch bend and aftertouch of a MIDI part.
#include "curves.h"
#include "list.h"

namespace cunductor::helper::steps {

Json controllersWrite()
{
    Json p = Json::object();
    p.set("kind", kindProperty("controllers.write").set("description", "Writes one controller of a MIDI part: CC, pitch bend or aftertouch."));
    p.set("part", partProperty());
    p.set("controller", Json::object().set("description", "A CC number 0 to 127 (1 modulation, 11 expression, 64 sustain), \"pitch_bend\" or \"aftertouch\"."));
    p.set("channel", Json::object().set("type", "integer").set("description", "MIDI channel 1 to 16. Left out: the channel of the part's notes."));
    setRange(p, "The value of a CC or aftertouch is 0 to 127; of pitch bend -100 to 100, percent of the bend range, 0 = no bend. Default shape: \"ramp\", of pedals and switches (CC 64 to 69) \"step\".");
    return stepObject("Writes one controller of one part, one controller per step. It replaces what the part has of it in the range; outside stays. The last value stays until the part has "
                      "a next one, so end a pitch bend and a pedal at 0."
                      " Its result keeps what was there as \"old_curve\" (\"from\", \"to\", \"points\"): send that back to restore it. A swell over bars 5 to 8: {\"kind\":\"controllers.write\",\"part\":\"$line\",\"controller\":1,\"points\":[[5,1,0],[9,1,90]]}",
                      std::move(p), { "kind", "part", "controller" });
}

} // namespace cunductor::helper::steps
