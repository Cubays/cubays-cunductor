// notes.change and notes.delete: which notes of a part, and what happens to them.
#include "list.h"

namespace cunductor::helper::steps {
namespace {

Json number(const char* type, const char* description) { return Json::object().set("type", type).set("description", description); }

} // namespace

void setWhich(Json& p)
{
    p.set("part", partProperty());
    p.set("from_bar", number("integer", "Only notes from this bar on, as Cubase counts them."));
    p.set("to_bar", number("integer", "Only notes up to this bar, included."));
    p.set("lowest", number("integer", "Only notes of this pitch or higher, 0 to 127."));
    p.set("highest", number("integer", "Only notes of this pitch or lower."));
    p.set("channel", number("integer", "Only notes on this MIDI channel, 1 to 16."));
    p.set("selected", number("boolean", "true = only the notes the user has selected in Cubase."));
    p.set("notes", Json::object().set("type", "array").set("minItems", 1).set("maxItems", 2000)
          .set("items", Json::object().set("type", "array").set("minItems", 3).set("maxItems", 7))
          .set("description", "Only these notes, each as [pitch, bar, beat], copied from cunductor_notes. The length and velocity behind them may stay. At most 2000; the rest go on in a second task."));
}

Json notesChange()
{
    Json p = Json::object();
    p.set("kind", kindProperty("notes.change").set("description", "Changes notes that are in a part: one note, or one rule for many."));
    setWhich(p);
    p.set("transpose", number("integer", "So many semitones higher, below 0 lower. 12 is an octave."));
    p.set("pitch", number("integer", "Give them this pitch, 0 to 127, 60 is C3."));
    p.set("start", Json::object().set("type", "array").set("items", Json::object().set("type", "number")).set("minItems", 2).set("maxItems", 2)
          .set("description", "Move one note to [bar, beat]. For one note only."));
    p.set("later", number("number", "Move them by so many beats, below 0 earlier."));
    p.set("grid", number("string", "Move the starts onto this grid: \"1/16\", \"1/8T\" for triplets, \"1/8D\" for dotted notes."));
    p.set("length", number("number", "Give them this length in beats."));
    p.set("velocity", number("integer", "Give them this velocity, 1 to 127. A sound can ignore velocity, as many synth presets do. To find out, use cunductor_listen on the track before and after a clear change, the second time with \"against\": just as loud means ignored."));
    p.set("velocity_by", number("integer", "Add this to the velocity of each, below 0 softer."));
    p.set("to_channel", number("integer", "Put them on this MIDI channel, 1 to 16."));
    p.set("random_velocity", number("integer", "Afterwards change each velocity by chance, by at most this. 5 to 10 sounds played by hand."));
    p.set("random_start", number("number", "Afterwards move each start by chance, by at most this part of a beat. 0.02 sounds played by hand."));
    return stepObject("Changes the notes that fit everything given in \"from_bar\", \"to_bar\", \"lowest\", \"highest\", \"channel\", \"selected\" and \"notes\"; nothing given means every note of the part. "
                      "Notes outside the part's borders, which are not heard, are only meant when \"notes\" names them. The rest of the arguments say what happens to them, at least one.", std::move(p), { "kind", "part" });
}

Json notesDelete()
{
    Json p = Json::object();
    p.set("kind", kindProperty("notes.delete").set("description", "Deletes notes from a part."));
    setWhich(p);
    return stepObject("Deletes the notes that fit everything given; nothing given means every note of the part. Notes outside the part's borders, which are not heard, are only meant when \"notes\" names them.", std::move(p), { "kind", "part" });
}

} // namespace cunductor::helper::steps
