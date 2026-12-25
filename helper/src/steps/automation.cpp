// automation.write: the curve of one value of a track or of a plug-in parameter.
#include "curves.h"
#include "list.h"

namespace cunductor::helper::steps {

Json automationWrite()
{
    Json p = Json::object();
    p.set("kind", kindProperty("automation.write").set("description", "Writes the automation curve of one value: of a track, or one plug-in parameter."));
    setValue(p);
    setRange(p, "Values: volume and send in dB, a number or \"-oo\" (a MIDI track: volume 0 to 127, pan -63 to 63, or \"off\"); pan -100 to 100; mute and send_on true or false; "
                "a parameter the text the plug-in shows, or 0 to 1. One point without \"to\" holds up to the next point of the curve.");
    p.set("after", Json::object().set("type", "string").set("enum", Json::array().push("back").push("stay"))
          .set("description", "What is heard behind the range: \"back\" = the value from before is there again at once; \"stay\" = the last value stays, up to the next point of the curve. "
                              "Left out: \"back\", and \"stay\" for a fade down to \"-oo\" when the track has MIDI notes, all starting before its end, and the curve has no point behind it. Audio events are not seen: for a fade on an audio, group or FX track, say which."));
    return stepObject("Writes the curve of one value, one value per step. It replaces the curve in the range; outside stays, see \"after\". Up to the range a value without a curve stays where it stands now: for the whole song begin at bar 1. Read is switched on where needed. For one value for the whole "
                      "song use mix.set or parameter.set, and automation.change to make a curve that is there higher or lower."
                      " Its result keeps what was there as \"old_curve\" (\"from\", \"to\", \"points\"): send that back to restore it. When the last point goes, the value from before the curve is set again where it is known (\"value_back\"), else \"value_left_at\" says where it stayed. Volume down over bars 9 to 12: {\"kind\":\"automation.write\",\"track\":\"$bass\",\"value\":\"volume\",\"points\":[[9,1,-6],[13,1,-12]]}",
                      std::move(p), { "kind" });
}

} // namespace cunductor::helper::steps
