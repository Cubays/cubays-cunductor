// notes.write: new notes into a part.
#include "list.h"

namespace cunductor::helper::steps {

Json notesWrite()
{
    Json p = Json::object();
    p.set("kind", kindProperty("notes.write").set("description", "Adds notes to a MIDI part. What is in it stays."));
    p.set("part", partProperty());
    p.set("notes", Json::object().set("type", "array").set("minItems", 1).set("maxItems", 2000)
          .set("items", Json::object().set("type", "array").set("items", Json::object().set("type", "number")).set("minItems", 5).set("maxItems", 5))
          .set("description",
               "Each note is [pitch, bar, beat, length, velocity]. Pitch 0 to 127. Cubase calls 36 C1, 48 C2, 60 C3, 72 C4 and 84 C5: use these names in \"title\" and to the user. Bar as Cubase counts them, not from the start of the part. "
               "Beat: 1 is the first of the bar, 2.5 is halfway to the third; the length is in beats too, and a beat is what the lower number of the time signature says. "
               "Velocity 1 to 127. [36, 5, 1, 0.5, 100] is C1 on the first beat of bar 5, half a beat long. A sound can ignore velocity, as many synth presets do; notes.change says how to find out. A note outside the part's borders is kept but not heard. At most 2000 in one task; more go on in a second task."));
    p.set("channel", Json::object().set("type", "integer").set("description", "MIDI channel of these notes, 1 to 16. Default 1."));
    return stepObject("Writes notes into one part.", std::move(p), { "kind", "part", "notes" });
}

} // namespace cunductor::helper::steps
